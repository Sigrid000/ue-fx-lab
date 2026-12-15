#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"

/** Step 2: compute shader that writes extinction into the froxel volume. */
class FVolumetricFogFillCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FVolumetricFogFillCS);
	SHADER_USE_PARAMETER_STRUCT(FVolumetricFogFillCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D, RWVBuffer)
		SHADER_PARAMETER(FIntVector, GridSize)
		SHADER_PARAMETER(float, Density)
		SHADER_PARAMETER(float, HeightFalloff)
		SHADER_PARAMETER(float, FogBaseZ)
		SHADER_PARAMETER(FVector3f, Albedo)
		SHADER_PARAMETER(float, NearPlane)
		SHADER_PARAMETER(float, FarPlane)
		SHADER_PARAMETER(FVector3f, CameraPos)
		SHADER_PARAMETER(FVector3f, CameraForward)
		SHADER_PARAMETER(FMatrix44f, ClipToWorld)
	END_SHADER_PARAMETER_STRUCT()
};
