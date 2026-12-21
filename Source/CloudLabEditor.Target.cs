using UnrealBuildTool;

public class CloudLabEditorTarget : TargetRules
{
    public CloudLabEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("CloudLab");
    }
}
