using UnrealBuildTool;

public class CloudLabTarget : TargetRules
{
    public CloudLabTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("CloudLab");
    }
}
