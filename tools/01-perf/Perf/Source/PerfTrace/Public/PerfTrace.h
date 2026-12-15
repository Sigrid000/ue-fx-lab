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

    /** Metadata and frames only. Timing scopes are reduced in AnalyzeTrace and are not copied into Session.events. */
    virtual bool ReadTrace(const FString& TracePath, zl::perf::Session& OutSession, FString& OutError) = 0;
    /** Blocks the caller until the report is ready. Must run on the game thread (TraceServices session startup). */
    virtual bool AnalyzeTrace(const FString& TracePath, FString& OutError) = 0;
    /**
     * Editor entry. Starts the trace session on the game thread, then reduces scopes on a background
     * task-graph thread. Completion runs on the game thread.
     */
    virtual void AnalyzeTraceAsync(const FString& TracePath, TFunction<void(bool, FString)> Completion) = 0;
    virtual bool StartCapture(const FString& FileName, const FString& Channels, FString& OutError) = 0;
    virtual void StopCapture() = 0;
};
