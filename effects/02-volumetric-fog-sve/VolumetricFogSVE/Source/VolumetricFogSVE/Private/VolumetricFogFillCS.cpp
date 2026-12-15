#include "VolumetricFogFillCS.h"

IMPLEMENT_GLOBAL_SHADER(
	FVolumetricFogFillCS,
	"/Plugin/VolumetricFogSVE/Private/VolumetricFogFill.usf",
	"FillExtinctionCS",
	SF_Compute);
