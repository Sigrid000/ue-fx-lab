#pragma once

#include "Modules/ModuleManager.h"

PERFCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogPerf, Log, All);

class FPerfCoreModule final : public IModuleInterface
{
public:
    void StartupModule() override;
    void ShutdownModule() override;
};
