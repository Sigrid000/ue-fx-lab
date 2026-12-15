#include "VolumetricFogSVEModule.h"
#include "VolumetricFogSceneViewExtension.h"
#include "SceneViewExtension.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

#define LOCTEXT_NAMESPACE "FVolumetricFogSVEModule"

void FVolumetricFogSVEModule::StartupModule()
{
	// Shader path must be ready at PostConfigInit (global shaders compile early).
	const FString PluginShaderDir = FPaths::Combine(
		IPluginManager::Get().FindPlugin(TEXT("VolumetricFogSVE"))->GetBaseDir(),
		TEXT("Shaders"));
	AddShaderSourceDirectoryMapping(TEXT("/Plugin/VolumetricFogSVE"), PluginShaderDir);

	// SVE needs GEngine. PostConfigInit is too early — RegisterExtension would no-op.
	if (GEngine)
	{
		RegisterViewExtension();
	}
	else
	{
		PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddRaw(
			this,
			&FVolumetricFogSVEModule::RegisterViewExtension);
	}
}

void FVolumetricFogSVEModule::RegisterViewExtension()
{
	if (ViewExtension.IsValid())
	{
		return;
	}

	ViewExtension = FSceneViewExtensions::NewExtension<FVolumetricFogSceneViewExtension>();
	UE_LOG(LogTemp, Warning, TEXT("[VolumetricFogSVE] Module started, SVE registered (GEngine ready)"));
}

void FVolumetricFogSVEModule::ShutdownModule()
{
	if (PostEngineInitHandle.IsValid())
	{
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
		PostEngineInitHandle.Reset();
	}

	ViewExtension.Reset();
	UE_LOG(LogTemp, Warning, TEXT("[VolumetricFogSVE] Module shut down"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FVolumetricFogSVEModule, VolumetricFogSVE)
