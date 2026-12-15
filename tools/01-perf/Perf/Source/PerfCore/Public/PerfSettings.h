#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PerfSettings.generated.h"

UCLASS(Config=Perf, DefaultConfig, meta=(DisplayName="Perf"))
class PERFCORE_API UPerfSettings final : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category="Analysis", meta=(ClampMin="1.0"))
    double TargetFrameMs = 16.667;

    UPROPERTY(Config, EditAnywhere, Category="Analysis", meta=(ClampMin="1.0"))
    double HitchWarningMs = 25.0;

    UPROPERTY(Config, EditAnywhere, Category="Analysis", meta=(ClampMin="1.0"))
    double HitchHighMs = 33.333;

    UPROPERTY(Config, EditAnywhere, Category="Analysis", meta=(ClampMin="1.0"))
    double HitchCriticalMs = 50.0;

    UPROPERTY(Config, EditAnywhere, Category="Analysis", meta=(ClampMin="1", ClampMax="100"))
    int32 MaxHotspots = 30;

    UPROPERTY(Config, EditAnywhere, Category="Capture")
    FString DefaultTraceChannels = TEXT("cpu,gpu,frame,task,loadtime,file,bookmark");

    /** Capture file name prefix. Each Start Capture appends _yyyyMMdd_HHmmss so Trace.File won't fail on an existing .utrace. */
    UPROPERTY(Config, EditAnywhere, Category="Capture", meta=(DisplayName="Capture File Prefix"))
    FString DefaultCaptureFile = TEXT("PerfCapture");
};
