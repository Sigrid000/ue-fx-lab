using UnrealBuildTool;

public class PerfCommandlet : ModuleRules
{
    public PerfCommandlet(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "Json", "JsonUtilities", "PerfCore", "PerfTrace"
        });
    }
}
