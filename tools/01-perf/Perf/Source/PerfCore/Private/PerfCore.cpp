#include "PerfCore.h"

DEFINE_LOG_CATEGORY(LogPerf);

void FPerfCoreModule::StartupModule()
{
    UE_LOG(LogPerf, Log, TEXT("Perf core initialized."));
}

void FPerfCoreModule::ShutdownModule() {}

IMPLEMENT_MODULE(FPerfCoreModule, PerfCore)
