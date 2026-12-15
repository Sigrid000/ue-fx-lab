using System.IO;
using UnrealBuildTool;

public class VolumetricFogSVE : ModuleRules
{
	public VolumetricFogSVE(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"RenderCore",
			"RHI",
			"Renderer",
			"Projects" // IPluginManager: map /Plugin/VolumetricFogSVE -> Shaders folder
		});

		// FPostProcessingInputs / SceneColor live under Renderer/Internal
		PrivateIncludePaths.Add(Path.Combine(EngineDirectory, "Source/Runtime/Renderer/Internal"));
	}
}
