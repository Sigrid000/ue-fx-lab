#pragma once

#include "CoreMinimal.h"
#include "perf/analyzer.hpp"
#include "perf/budget.hpp"
#include "perf/json.hpp"
#include "perf/regression.hpp"

class PERFCORE_API FPerfService final
{
public:
    static FPerfService& Get();

    zl::perf::Report Analyze(const zl::perf::Session& Session) const;
    void SetLastReport(zl::perf::Report Report);
    bool GetLastReport(zl::perf::Report& OutReport) const;
    bool SetBaselineFromLast();
    bool GetBaseline(zl::perf::Report& OutReport) const;
    bool CompareLastToBaseline(zl::perf::RegressionReport& OutReport) const;
    bool ValidateLast(const zl::perf::BudgetProfile& Budget, zl::perf::BudgetResult& OutResult) const;
    bool ExportLastReport(const FString& Path, FString& OutError) const;
    void Reset();

private:
    mutable FCriticalSection Mutex;
    TUniquePtr<zl::perf::Report> LastReport;
    TUniquePtr<zl::perf::Report> Baseline;
};
