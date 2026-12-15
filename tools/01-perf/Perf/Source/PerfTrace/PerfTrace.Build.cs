using UnrealBuildTool;

public class PerfTrace : ModuleRules
{
    public PerfTrace(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "PerfCore" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "CoreUObject", "Engine", "TraceServices", "TraceAnalysis", "Projects"
        });
    }
}
