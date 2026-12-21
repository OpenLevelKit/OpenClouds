using UnrealBuildTool;

public class OpenClouds : ModuleRules
{
    public OpenClouds(ReadOnlyTargetRules target) : base(target)
    {
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.Add("ProceduralMeshComponent");
    }
}
