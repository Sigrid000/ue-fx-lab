#pragma once

#include "Commandlets/Commandlet.h"
#include "PerfAnalyzeCommandlet.generated.h"

UCLASS()
class PERFCOMMANDLET_API UPerfAnalyzeCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UPerfAnalyzeCommandlet();
    int32 Main(const FString& Params) override;
};
