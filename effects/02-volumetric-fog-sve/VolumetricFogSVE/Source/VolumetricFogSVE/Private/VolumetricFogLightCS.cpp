#include "VolumetricFogLightCS.h"

IMPLEMENT_GLOBAL_SHADER(
	FVolumetricFogLightCS,
	"/Plugin/VolumetricFogSVE/Private/VolumetricFogLight.usf",
	"LightScatteringCS",
	SF_Compute);
