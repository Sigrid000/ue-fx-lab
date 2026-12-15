#include "SPerfDashboard.h"

#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "IDesktopPlatform.h"
#include "Misc/Paths.h"
#include "PerfService.h"
#include "PerfSettings.h"
#include "Styling/CoreStyle.h"
#include "PerfTrace.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace {

FString SeverityGlyph(const zl::perf::Severity Severity)
{
    switch (Severity) {
    case zl::perf::Severity::Critical: return TEXT("[CRITICAL]");
    case zl::perf::Severity::High: return TEXT("[HIGH]");
    case zl::perf::Severity::Warning: return TEXT("[WARN]");
    default: return TEXT("[INFO]");
    }
}

} // namespace

void SPerfDashboard::Construct(const FArguments& Args)
{
    (void)Args;
    Status = TEXT("Ready. Load an Unreal Insights .utrace file or capture a new session.");

    ChildSlot
    [
        SNew(SBorder)
        .Padding(12.0f)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [
                SNew(STextBlock)
                .Text(FText::FromString(TEXT("Perf — Performance Intelligence")))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
                [ SNew(SButton).Text(FText::FromString(TEXT("Analyze .utrace"))).OnClicked(this, &SPerfDashboard::OnAnalyzeTrace) ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
                [ SNew(SButton).Text(FText::FromString(TEXT("Start Capture"))).OnClicked(this, &SPerfDashboard::OnStartCapture) ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
                [ SNew(SButton).Text(FText::FromString(TEXT("Stop Capture"))).OnClicked(this, &SPerfDashboard::OnStopCapture) ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
                [ SNew(SButton).Text(FText::FromString(TEXT("Set Baseline"))).OnClicked(this, &SPerfDashboard::OnSetBaseline) ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
                [ SNew(SButton).Text(FText::FromString(TEXT("Compare"))).OnClicked(this, &SPerfDashboard::OnCompareBaseline) ]
                + SHorizontalBox::Slot().AutoWidth()
                [ SNew(SButton).Text(FText::FromString(TEXT("Export JSON"))).OnClicked(this, &SPerfDashboard::OnExportReport) ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [ SAssignNew(StatusText, STextBlock).Text(FText::FromString(Status)) ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [ SNew(SSeparator) ]
            + SVerticalBox::Slot().FillHeight(1.0f)
            [
                SNew(SScrollBox)
                + SScrollBox::Slot()
                [
                    SAssignNew(SummaryText, SMultiLineEditableTextBox)
                    .IsReadOnly(true)
                    .Text(FText::FromString(BuildSummaryText()))
                ]
            ]
        ]
    ];
}

FReply SPerfDashboard::OnAnalyzeTrace()
{
    IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
    if (!Desktop) return FReply::Handled();

    TArray<FString> Files;
    // FindBestParentWindowHandleForDialogs now returns const void*
    const void* Parent = FSlateApplication::IsInitialized() ? FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr) : nullptr;
    if (!Desktop->OpenFileDialog(Parent, TEXT("Analyze Unreal Insights Trace"), FPaths::ProjectSavedDir(), TEXT(""),
                                 TEXT("Unreal Trace (*.utrace)|*.utrace"), EFileDialogFlags::None, Files) || Files.IsEmpty()) {
        return FReply::Handled();
    }

    Status = FString::Printf(TEXT("Analyzing %s ..."), *FPaths::GetCleanFilename(Files[0]));
    RefreshSummary(Status);
    IPerfTraceModule::Get().AnalyzeTraceAsync(Files[0], [WeakThis = TWeakPtr<SPerfDashboard>(SharedThis(this))](bool bSuccess, FString Error) {
        if (const TSharedPtr<SPerfDashboard> Pinned = WeakThis.Pin()) {
            Pinned->RefreshSummary(bSuccess ? TEXT("Analysis complete.") : FString::Printf(TEXT("Analysis failed: %s"), *Error));
        }
    });
    return FReply::Handled();
}

FReply SPerfDashboard::OnStartCapture()
{
    const UPerfSettings* Settings = GetDefault<UPerfSettings>();
    const FString Prefix = Settings->DefaultCaptureFile.IsEmpty() ? TEXT("PerfCapture") : Settings->DefaultCaptureFile;
    // Unique name: UE Trace.File refuses to overwrite an existing .utrace.
    const FString FileName = FString::Printf(
        TEXT("%s_%s_%03d"),
        *Prefix,
        *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")),
        FDateTime::Now().GetMillisecond());
    FString Error;
    const bool bOk = IPerfTraceModule::Get().StartCapture(FileName, Settings->DefaultTraceChannels, Error);
    RefreshSummary(
        bOk
            ? FString::Printf(
                  TEXT("Trace capture started: %s.utrace (Saved/Profiling). Use Stop Capture when the scenario is complete."),
                  *FileName)
            : FString::Printf(TEXT("Could not start capture: %s"), *Error));
    return FReply::Handled();
}

FReply SPerfDashboard::OnStopCapture()
{
    IPerfTraceModule::Get().StopCapture();
    RefreshSummary(TEXT("Trace capture stopped. Find the .utrace under Saved/Profiling (name shown when capture started)."));
    return FReply::Handled();
}

FReply SPerfDashboard::OnSetBaseline()
{
    RefreshSummary(FPerfService::Get().SetBaselineFromLast() ? TEXT("Current report set as baseline.") : TEXT("No report available to use as a baseline."));
    return FReply::Handled();
}

FReply SPerfDashboard::OnCompareBaseline()
{
    zl::perf::RegressionReport Regression;
    if (!FPerfService::Get().CompareLastToBaseline(Regression)) {
        RefreshSummary(TEXT("Comparison requires both a baseline and a current report."));
        return FReply::Handled();
    }
    FString Message = FString::Printf(TEXT("Regression comparison: %s (%s)"), Regression.regressed ? TEXT("REGRESSED") : TEXT("PASS"),
                                      UTF8_TO_TCHAR(zl::perf::to_string(Regression.severity)));
    for (const auto& Metric : Regression.metrics) {
        if (Metric.severity == zl::perf::Severity::Info) continue;
        Message += FString::Printf(TEXT("\n  %s: %.2f -> %.2f (%.1f%%)"), UTF8_TO_TCHAR(Metric.name.c_str()), Metric.baseline, Metric.current, Metric.delta_percent);
    }
    RefreshSummary(Message);
    return FReply::Handled();
}

FReply SPerfDashboard::OnExportReport()
{
    IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
    if (!Desktop) return FReply::Handled();
    TArray<FString> Files;
    const void* Parent = FSlateApplication::IsInitialized() ? FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr) : nullptr;
    if (!Desktop->SaveFileDialog(Parent, TEXT("Export Perf Report"), FPaths::ProjectSavedDir(), TEXT("perf-report.json"),
                                 TEXT("JSON (*.json)|*.json"), EFileDialogFlags::None, Files) || Files.IsEmpty()) {
        return FReply::Handled();
    }
    FString Error;
    const bool bOk = FPerfService::Get().ExportLastReport(Files[0], Error);
    RefreshSummary(bOk ? FString::Printf(TEXT("Report exported to %s"), *Files[0]) : Error);
    return FReply::Handled();
}

void SPerfDashboard::RefreshSummary(const FString& OverrideStatus)
{
    if (!OverrideStatus.IsEmpty()) Status = OverrideStatus;
    if (StatusText) StatusText->SetText(FText::FromString(Status));
    if (SummaryText) SummaryText->SetText(FText::FromString(BuildSummaryText()));
}

FString SPerfDashboard::BuildSummaryText() const
{
    zl::perf::Report Report;
    if (!FPerfService::Get().GetLastReport(Report)) return TEXT("No analyzed session yet.");

    FString Out;
    Out += FString::Printf(TEXT("Session: %s\nScenario: %s\nPlatform: %s\n\n"), UTF8_TO_TCHAR(Report.session_name.c_str()),
                           UTF8_TO_TCHAR(Report.scenario.c_str()), UTF8_TO_TCHAR(Report.platform.c_str()));
    Out += FString::Printf(
        TEXT("FRAME BUSY (hitch uses this; idle/MaxFPS sleep removed)\n  Average  %.2f ms\n  P50      %.2f ms\n  P95      %.2f ms\n  P99      %.2f ms\n  Max      %.2f ms\n\n"),
        Report.frame_time.average, Report.frame_time.p50, Report.frame_time.p95, Report.frame_time.p99, Report.frame_time.maximum);
    Out += FString::Printf(
        TEXT("FRAME INTERVAL (wall clock; includes tick-rate sleep)\n  Average  %.2f ms\n  P50      %.2f ms\n  P95      %.2f ms\n  P99      %.2f ms\n  Max      %.2f ms\n\n"),
        Report.frame_interval.average, Report.frame_interval.p50, Report.frame_interval.p95, Report.frame_interval.p99,
        Report.frame_interval.maximum);
    Out += FString::Printf(TEXT("HITCHES (busy time)\n  >25 ms   %llu\n  >33 ms   %llu\n  >50 ms   %llu\n  >100 ms  %llu\n\n"),
                           static_cast<uint64>(Report.hitch_25_count), static_cast<uint64>(Report.hitch_33_count),
                           static_cast<uint64>(Report.hitch_50_count), static_cast<uint64>(Report.hitch_100_count));

    Out += TEXT("FINDINGS\n");
    for (const auto& Finding : Report.findings) {
        Out += FString::Printf(TEXT("%s %s (confidence %.0f%%)\n  %s\n"), *SeverityGlyph(Finding.severity), UTF8_TO_TCHAR(Finding.title.c_str()),
                               Finding.confidence * 100.0, UTF8_TO_TCHAR(Finding.explanation.c_str()));
        for (const auto& Recommendation : Finding.recommendations) {
            Out += FString::Printf(TEXT("  - %s\n"), UTF8_TO_TCHAR(Recommendation.c_str()));
        }
        Out += TEXT("\n");
    }

    Out += TEXT("TOP HOTSPOTS (exclusive time)\n");
    const int32 Count = FMath::Min<int32>(10, static_cast<int32>(Report.hotspots.size()));
    for (int32 Index = 0; Index < Count; ++Index) {
        const auto& H = Report.hotspots[static_cast<std::size_t>(Index)];
        Out += FString::Printf(TEXT("%2d. %-42s %9.2f ms exclusive | %llu calls | P95 %.2f ms\n"), Index + 1,
                               UTF8_TO_TCHAR(H.name.c_str()), H.exclusive_ms, static_cast<uint64>(H.occurrences), H.p95_ms);
    }
    return Out;
}
