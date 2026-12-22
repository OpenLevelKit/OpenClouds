using UnrealBuildTool;

public class OpenCloudsEditor : ModuleRules
{
    public OpenCloudsEditor(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "EditorSubsystem", "OpenClouds", "ProceduralMeshComponent",
            "ToolsetCore", "ToolsetRegistry", "ToolsetRegistryEditor"
        });
    }
}
