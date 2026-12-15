#include "Modules/ModuleManager.h"

class FPerfCommandletModule final : public IModuleInterface {};
IMPLEMENT_MODULE(FPerfCommandletModule, PerfCommandlet)
