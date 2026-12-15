#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"

/**
 * UE-style froxel fog via SVE:
 * Fill medium -> LightScattering -> Integrate -> Compose onto SceneColor.
 */
class FVolumetricFogSceneViewExtension : public FSceneViewExtensionBase
{
public:
	FVolumetricFogSceneViewExtension(const FAutoRegister& AutoRegister);

	virtual void PrePostProcessPass_RenderThread(
		FRDGBuilder& GraphBuilder,
		const FSceneView& InView,
		const FPostProcessingInputs& Inputs) override;
};
