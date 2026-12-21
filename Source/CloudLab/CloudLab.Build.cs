using UnrealBuildTool;

public class CloudLab : ModuleRules
{
    public CloudLab(ReadOnlyTargetRules target) : base(target)
    {
        if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI" });
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "SlateCore", "ProceduralMeshComponent", "OpenClouds" });
    }
}
