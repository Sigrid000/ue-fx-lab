#include "VolumetricFogSceneViewExtension.h"
#include "VolumetricFogFillCS.h"
#include "VolumetricFogLightCS.h"
#include "VolumetricFogIntegrateCS.h"
#include "VolumetricFogComposeCS.h"

#include "FXRenderingUtils.h"
#include "PostProcess/PostProcessInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "SceneView.h"

FVolumetricFogSceneViewExtension::FVolumetricFogSceneViewExtension(const FAutoRegister& AutoRegister)
	: FSceneViewExtensionBase(AutoRegister)
{
	UE_LOG(LogTemp, Warning, TEXT("[VolumetricFogSVE] SceneViewExtension constructed"));
}

void FVolumetricFogSceneViewExtension::PrePostProcessPass_RenderThread(
	FRDGBuilder& GraphBuilder,
	const FSceneView& InView,
	const FPostProcessingInputs& Inputs)
{
	if (!Inputs.SceneTextures)
	{
		return;
	}

	const FIntRect ViewRect = UE::FXRenderingUtils::GetRawViewRectUnsafe(InView);
	if (ViewRect.Width() <= 0 || ViewRect.Height() <= 0)
	{
		return;
	}

	FRDGTextureRef SceneColorTexture = (*Inputs.SceneTextures)->SceneColorTexture;
	if (!SceneColorTexture)
	{
		return;
	}

	// ----- Step 1: allocate froxel volumes + fog 2D -----
	const FIntVector GridSize(160, 90, 32);

	FRDGTextureDesc VolumeDesc = FRDGTextureDesc::Create3D(
		GridSize,
		PF_FloatRGBA,
		FClearValueBinding::Black,
		TexCreate_ShaderResource | TexCreate_UAV);

	FRDGTextureRef FroxelVolume = GraphBuilder.CreateTexture(
		VolumeDesc,
		TEXT("VolumetricFogSVE.FroxelVolume"));
	FRDGTextureRef LightVolume = GraphBuilder.CreateTexture(
		VolumeDesc,
		TEXT("VolumetricFogSVE.LightVolume"));

	FRDGTextureDesc FogDesc = FRDGTextureDesc::Create2D(
		FIntPoint(GridSize.X, GridSize.Y),
		PF_FloatRGBA,
		FClearValueBinding::Black,
		TexCreate_ShaderResource | TexCreate_UAV);
	FRDGTextureRef FogTexture = GraphBuilder.CreateTexture(
		FogDesc,
		TEXT("VolumetricFogSVE.FogTexture"));

	const float NearPlane = FMath::Max(InView.NearClippingDistance, 1.0f);
	// Shorter froxel depth keeps nearby fog readable and avoids milking the whole view.
	const float FarPlane = 4000.0f;
	const FVector3f CameraPos(InView.ViewMatrices.GetViewOrigin());
	const FVector3f CameraForward(InView.GetViewDirection());
	const FMatrix44f ClipToWorld(InView.ViewMatrices.GetClipToWorld());

	// ----- Step 2: fill medium -----
	{
		FVolumetricFogFillCS::FParameters* PassParameters =
			GraphBuilder.AllocParameters<FVolumetricFogFillCS::FParameters>();
		PassParameters->RWVBuffer = GraphBuilder.CreateUAV(FroxelVolume);
		PassParameters->GridSize = GridSize;
		// Optical depth ~ Density*Far ≈ 0.48 → far T≈0.62; scene remains visible.
		PassParameters->Density = 0.00012f;
		// Stronger height falloff → denser near ground, clearer above.
		PassParameters->HeightFalloff = 0.0035f;
		PassParameters->FogBaseZ = CameraPos.Z - 150.0f;
		PassParameters->Albedo = FVector3f(0.78f, 0.84f, 0.95f);
		PassParameters->NearPlane = NearPlane;
		PassParameters->FarPlane = FarPlane;
		PassParameters->CameraPos = CameraPos;
		PassParameters->CameraForward = CameraForward;
		PassParameters->ClipToWorld = ClipToWorld;

		TShaderMapRef<FVolumetricFogFillCS> ComputeShader(GetGlobalShaderMap(InView.GetFeatureLevel()));
		FComputeShaderUtils::AddPass(
			GraphBuilder,
			RDG_EVENT_NAME("VolumetricFogSVE.FillExtinction"),
			ComputeShader,
			PassParameters,
			FComputeShaderUtils::GetGroupCount(GridSize, FIntVector(4, 4, 4)));
	}

	// ----- Step 3: light × phase -----
	{
		FVolumetricFogLightCS::FParameters* PassParameters =
			GraphBuilder.AllocParameters<FVolumetricFogLightCS::FParameters>();
		PassParameters->VBuffer = GraphBuilder.CreateSRV(FroxelVolume);
		PassParameters->RWLightVolume = GraphBuilder.CreateUAV(LightVolume);
		PassParameters->GridSize = GridSize;
		PassParameters->NearPlane = NearPlane;
		PassParameters->FarPlane = FarPlane;
		PassParameters->CameraPos = CameraPos;
		PassParameters->CameraForward = CameraForward;
		PassParameters->ClipToWorld = ClipToWorld;
		PassParameters->LightDirection = FVector3f(0.35f, 0.15f, 0.9f).GetSafeNormal();
		// Was ~8 → blew out to flat gray milk. Soft daylight scale.
		PassParameters->LightColor = FVector3f(1.6f, 1.55f, 1.45f);
		PassParameters->PhaseG = 0.35f;

		TShaderMapRef<FVolumetricFogLightCS> ComputeShader(GetGlobalShaderMap(InView.GetFeatureLevel()));
		FComputeShaderUtils::AddPass(
			GraphBuilder,
			RDG_EVENT_NAME("VolumetricFogSVE.LightScattering"),
			ComputeShader,
			PassParameters,
			FComputeShaderUtils::GetGroupCount(GridSize, FIntVector(4, 4, 4)));
	}

	// ----- Step 4a: integrate columns → 2D fog -----
	{
		FVolumetricFogIntegrateCS::FParameters* PassParameters =
			GraphBuilder.AllocParameters<FVolumetricFogIntegrateCS::FParameters>();
		PassParameters->LightVolume = GraphBuilder.CreateSRV(LightVolume);
		PassParameters->RWFogTexture = GraphBuilder.CreateUAV(FogTexture);
		PassParameters->GridSize = GridSize;
		PassParameters->NearPlane = NearPlane;
		PassParameters->FarPlane = FarPlane;

		TShaderMapRef<FVolumetricFogIntegrateCS> ComputeShader(GetGlobalShaderMap(InView.GetFeatureLevel()));
		FComputeShaderUtils::AddPass(
			GraphBuilder,
			RDG_EVENT_NAME("VolumetricFogSVE.Integrate"),
			ComputeShader,
			PassParameters,
			FComputeShaderUtils::GetGroupCount(
				FIntVector(GridSize.X, GridSize.Y, 1),
				FIntVector(8, 8, 1)));
	}

	// ----- Step 4b: compose onto scene color -----
	FRDGTextureDesc OutputDesc = SceneColorTexture->Desc;
	OutputDesc.Flags = TexCreate_ShaderResource | TexCreate_UAV | TexCreate_RenderTargetable;
	FRDGTextureRef ComposedSceneColor = GraphBuilder.CreateTexture(
		OutputDesc,
		TEXT("VolumetricFogSVE.ComposedSceneColor"));

	{
		FVolumetricFogComposeCS::FParameters* PassParameters =
			GraphBuilder.AllocParameters<FVolumetricFogComposeCS::FParameters>();
		PassParameters->SceneColorTexture = GraphBuilder.CreateSRV(SceneColorTexture);
		PassParameters->FogTexture = GraphBuilder.CreateSRV(FogTexture);
		PassParameters->FogSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		PassParameters->RWOutput = GraphBuilder.CreateUAV(ComposedSceneColor);
		PassParameters->TextureExtent = SceneColorTexture->Desc.Extent;
		PassParameters->ViewMin = ViewRect.Min;
		PassParameters->ViewSize = FIntPoint(ViewRect.Width(), ViewRect.Height());

		TShaderMapRef<FVolumetricFogComposeCS> ComputeShader(GetGlobalShaderMap(InView.GetFeatureLevel()));
		FComputeShaderUtils::AddPass(
			GraphBuilder,
			RDG_EVENT_NAME("VolumetricFogSVE.Compose"),
			ComputeShader,
			PassParameters,
			FComputeShaderUtils::GetGroupCount(
				FIntVector(ViewRect.Width(), ViewRect.Height(), 1),
				FIntVector(8, 8, 1)));
	}

	// Copy composed result back into the engine SceneColor used by later post-process.
	AddCopyTexturePass(GraphBuilder, ComposedSceneColor, SceneColorTexture);

	static int32 FrameCounter = 0;
	if ((++FrameCounter % 120) == 0)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[VolumetricFogSVE] Step4 integrate+compose %dx%dx%d -> screen %dx%d"),
			GridSize.X, GridSize.Y, GridSize.Z,
			ViewRect.Width(), ViewRect.Height());
	}
}
