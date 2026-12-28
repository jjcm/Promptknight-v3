using UnrealBuildTool;
public class PromptsNightTarget : TargetRules
{
    public PromptsNightTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("PromptsNight");
    }
}
