#include "PerfAnalyzeCommandlet.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PerfService.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "PerfTrace.h"

UPerfAnalyzeCommandlet::UPerfAnalyzeCommandlet()
{
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
    ShowErrorCount = true;
}

namespace {

bool LoadBudget(const FString& Path, zl::perf::BudgetProfile& Out, FString& Error)
{
    FString JsonText;
    if (!FFileHelper::LoadFileToString(JsonText, *Path)) {
        Error = FString::Printf(TEXT("Could not read budget file: %s"), *Path);
        return false;
    }
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) {
        Error = TEXT("Budget JSON is invalid.");
        return false;
    }

    FString Name;
    if (Root->TryGetStringField(TEXT("name"), Name)) Out.name = TCHAR_TO_UTF8(*Name);
    Root->TryGetNumberField(TEXT("frame_p95_ms"), Out.frame_p95_ms);
    Root->TryGetNumberField(TEXT("frame_p99_ms"), Out.frame_p99_ms);
    Root->TryGetNumberField(TEXT("frame_max_ms"), Out.frame_max_ms);

    double Count = 0.0;
    if (Root->TryGetNumberField(TEXT("hitches_over_33_max"), Count)) Out.hitches_over_33_max = static_cast<std::size_t>(FMath::Max(0.0, Count));
    if (Root->TryGetNumberField(TEXT("hitches_over_50_max"), Count)) Out.hitches_over_50_max = static_cast<std::size_t>(FMath::Max(0.0, Count));
    if (Root->TryGetNumberField(TEXT("hitches_over_100_max"), Count)) Out.hitches_over_100_max = static_cast<std::size_t>(FMath::Max(0.0, Count));
    return true;
}

} // namespace

int32 UPerfAnalyzeCommandlet::Main(const FString& Params)
{
    FString TracePath;
    FString OutPath;
    FString BudgetPath;
    if (!FParse::Value(*Params, TEXT("Trace="), TracePath) || TracePath.IsEmpty()) {
        UE_LOG(LogTemp, Error, TEXT("Usage: -run=PerfAnalyze -Trace=<file.utrace> [-Out=<report.json>] [-Budget=<budget.json>]"));
        return 1;
    }
    FParse::Value(*Params, TEXT("Out="), OutPath);
    FParse::Value(*Params, TEXT("Budget="), BudgetPath);

    FString Error;
    if (!IPerfTraceModule::Get().AnalyzeTrace(TracePath, Error)) {
        UE_LOG(LogTemp, Error, TEXT("Perf analysis failed: %s"), *Error);
        return 2;
    }

    if (OutPath.IsEmpty()) {
        OutPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Perf"), TEXT("report.json"));
    }
    if (!FPerfService::Get().ExportLastReport(OutPath, Error)) {
        UE_LOG(LogTemp, Error, TEXT("Could not export report: %s"), *Error);
        return 3;
    }

    UE_LOG(LogTemp, Display, TEXT("Perf report: %s"), *OutPath);

    if (!BudgetPath.IsEmpty()) {
        zl::perf::BudgetProfile Budget;
        if (!LoadBudget(BudgetPath, Budget, Error)) {
            UE_LOG(LogTemp, Error, TEXT("Budget error: %s"), *Error);
            return 4;
        }
        zl::perf::BudgetResult Result;
        if (!FPerfService::Get().ValidateLast(Budget, Result)) return 5;
        if (!Result.passed) {
            UE_LOG(LogTemp, Error, TEXT("Performance budget '%s' FAILED with %d violation(s)."), UTF8_TO_TCHAR(Result.profile.c_str()), static_cast<int32>(Result.violations.size()));
            for (const auto& Violation : Result.violations) {
                UE_LOG(LogTemp, Error, TEXT("  %s: actual %.3f > budget %.3f"), UTF8_TO_TCHAR(Violation.metric.c_str()), Violation.actual, Violation.budget);
            }
            return 10;
        }
        UE_LOG(LogTemp, Display, TEXT("Performance budget '%s' PASSED."), UTF8_TO_TCHAR(Result.profile.c_str()));
    }

    return 0;
}
