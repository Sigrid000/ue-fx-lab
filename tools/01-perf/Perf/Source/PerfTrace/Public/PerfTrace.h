#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "perf/model.hpp"

class PERFTRACE_API IPerfTraceModule : public IModuleInterface
{
public:
    static IPerfTraceModule& Get()
    {
        return FModuleManager::LoadModuleChecked<IPerfTraceModule>(TEXT("PerfTrace"));
    }

    virtual bool ReadTrace(const FString& TracePath, zl::perf::Session& OutSession, FString& OutError) = 0;
    virtual bool AnalyzeTrace(const FString& TracePath, FString& OutError) = 0;
    virtual void AnalyzeTraceAsync(const FString& TracePath, TFunction<void(bool, FString)> Completion) = 0;
    virtual bool StartCapture(const FString& FileName, const FString& Channels, FString& OutError) = 0;
    virtual void StopCapture() = 0;
};
