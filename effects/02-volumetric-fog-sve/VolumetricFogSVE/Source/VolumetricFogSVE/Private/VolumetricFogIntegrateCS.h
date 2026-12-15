#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"

/** Step 4a: integrate LightVolume along Z → 2D fog (rgb=fog, a=transmittance). */
class FVolumetricFogIntegrateCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FVolumetricFogIntegrateCS);
	SHADER_USE_PARAMETER_STRUCT(FVolumetricFogIntegrateCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture3D, LightVolume)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D, RWFogTexture)
		SHADER_PARAMETER(FIntVector, GridSize)
		SHADER_PARAMETER(float, NearPlane)
		SHADER_PARAMETER(float, FarPlane)
	END_SHADER_PARAMETER_STRUCT()
};
