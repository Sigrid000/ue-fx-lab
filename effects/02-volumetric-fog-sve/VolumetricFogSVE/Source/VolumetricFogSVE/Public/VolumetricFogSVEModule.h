#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FVolumetricFogSceneViewExtension;

class FVolumetricFogSVEModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterViewExtension();

	TSharedPtr<FVolumetricFogSceneViewExtension, ESPMode::ThreadSafe> ViewExtension;
	FDelegateHandle PostEngineInitHandle;
};
