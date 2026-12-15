#include "VolumetricFogIntegrateCS.h"

IMPLEMENT_GLOBAL_SHADER(
	FVolumetricFogIntegrateCS,
	"/Plugin/VolumetricFogSVE/Private/VolumetricFogIntegrate.usf",
	"IntegrateFogCS",
	SF_Compute);
