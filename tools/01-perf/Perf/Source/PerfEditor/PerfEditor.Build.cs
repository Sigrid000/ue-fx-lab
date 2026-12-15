using UnrealBuildTool;

public class PerfEditor : ModuleRules
{
    public PerfEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "UnrealEd",
            "ToolMenus", "DesktopPlatform", "Projects", "Json", "PerfCore", "PerfTrace"
        });
    }
}
