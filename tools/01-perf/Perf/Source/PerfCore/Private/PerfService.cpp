#include "PerfService.h"
#include "PerfSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

FPerfService& FPerfService::Get()
{
    static FPerfService Instance;
    return Instance;
}

zl::perf::Report FPerfService::Analyze(const zl::perf::Session& Session) const
{
    const UPerfSettings* Settings = GetDefault<UPerfSettings>();
    zl::perf::AnalyzerConfig Config;
    Config.target_frame_ms = Settings->TargetFrameMs;
    Config.hitch_warning_ms = Settings->HitchWarningMs;
    Config.hitch_high_ms = Settings->HitchHighMs;
    Config.hitch_critical_ms = Settings->HitchCriticalMs;
    Config.max_hotspots = static_cast<std::size_t>(FMath::Max(1, Settings->MaxHotspots));
    return zl::perf::Analyzer(Config).analyze(Session);
}

void FPerfService::SetLastReport(zl::perf::Report Report)
{
    FScopeLock Lock(&Mutex);
    LastReport = MakeUnique<zl::perf::Report>(MoveTemp(Report));
}

bool FPerfService::GetLastReport(zl::perf::Report& OutReport) const
{
    FScopeLock Lock(&Mutex);
    if (!LastReport) return false;
    OutReport = *LastReport;
    return true;
}

bool FPerfService::SetBaselineFromLast()
{
    FScopeLock Lock(&Mutex);
    if (!LastReport) return false;
    Baseline = MakeUnique<zl::perf::Report>(*LastReport);
    return true;
}

bool FPerfService::GetBaseline(zl::perf::Report& OutReport) const
{
    FScopeLock Lock(&Mutex);
    if (!Baseline) return false;
    OutReport = *Baseline;
    return true;
}

bool FPerfService::CompareLastToBaseline(zl::perf::RegressionReport& OutReport) const
{
    FScopeLock Lock(&Mutex);
    if (!LastReport || !Baseline) return false;
    OutReport = zl::perf::RegressionAnalyzer().compare(*Baseline, *LastReport);
    return true;
}

bool FPerfService::ValidateLast(const zl::perf::BudgetProfile& Budget, zl::perf::BudgetResult& OutResult) const
{
    FScopeLock Lock(&Mutex);
    if (!LastReport) return false;
    OutResult = zl::perf::validate_budget(*LastReport, Budget);
    return true;
}

bool FPerfService::ExportLastReport(const FString& Path, FString& OutError) const
{
    zl::perf::Report Copy;
    if (!GetLastReport(Copy)) {
        OutError = TEXT("No analysis report is available.");
        return false;
    }
    const std::string Json = zl::perf::report_to_json(Copy, true);
    const FString UEJson = UTF8_TO_TCHAR(Json.c_str());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    if (!FFileHelper::SaveStringToFile(UEJson, *Path)) {
        OutError = FString::Printf(TEXT("Failed to write report: %s"), *Path);
        return false;
    }
    return true;
}

void FPerfService::Reset()
{
    FScopeLock Lock(&Mutex);
    LastReport.Reset();
    Baseline.Reset();
}
