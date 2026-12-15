#include "VolumetricFogComposeCS.h"

IMPLEMENT_GLOBAL_SHADER(
	FVolumetricFogComposeCS,
	"/Plugin/VolumetricFogSVE/Private/VolumetricFogCompose.usf",
	"ComposeFogCS",
	SF_Compute);
