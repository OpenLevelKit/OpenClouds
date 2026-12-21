using UnrealBuildTool;

public class CloudLab : ModuleRules
{
    public CloudLab(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "SlateCore", "ProceduralMeshComponent", "OpenClouds" });
    }
}
