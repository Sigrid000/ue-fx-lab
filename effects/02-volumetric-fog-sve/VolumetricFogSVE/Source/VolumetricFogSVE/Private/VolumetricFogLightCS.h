#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"

/** Step 3: LightScattering — multiply medium scattering by light × HG phase. */
class FVolumetricFogLightCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FVolumetricFogLightCS);
	SHADER_USE_PARAMETER_STRUCT(FVolumetricFogLightCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture3D, VBuffer)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, RWLightVolume)
		SHADER_PARAMETER(FIntVector, GridSize)
		SHADER_PARAMETER(float, NearPlane)
		SHADER_PARAMETER(float, FarPlane)
		SHADER_PARAMETER(FVector3f, CameraPos)
		SHADER_PARAMETER(FVector3f, CameraForward)
		SHADER_PARAMETER(FMatrix44f, ClipToWorld)
		SHADER_PARAMETER(FVector3f, LightDirection)
		SHADER_PARAMETER(FVector3f, LightColor)
		SHADER_PARAMETER(float, PhaseG)
	END_SHADER_PARAMETER_STRUCT()
};
