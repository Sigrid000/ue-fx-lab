using UnrealBuildTool;
using System.IO;

public class PerfCore : ModuleRules
{
    public PerfCore(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;

        PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Portable", "include"));

        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "DeveloperSettings"
        });
        PrivateDependencyModuleNames.AddRange(new[] {
            "Projects"
        });
    }
}
