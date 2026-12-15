#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"

/** Step 4b: FinalColor = Fog.rgb + SceneColor * Fog.a (transmittance). */
class FVolumetricFogComposeCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FVolumetricFogComposeCS);
	SHADER_USE_PARAMETER_STRUCT(FVolumetricFogComposeCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D, SceneColorTexture)
		SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D, FogTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FogSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D, RWOutput)
		SHADER_PARAMETER(FIntPoint, TextureExtent)
		SHADER_PARAMETER(FIntPoint, ViewMin)
		SHADER_PARAMETER(FIntPoint, ViewSize)
	END_SHADER_PARAMETER_STRUCT()
};
