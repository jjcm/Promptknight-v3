using UnrealBuildTool;
public class PromptsNightEditorTarget : TargetRules
{
    public PromptsNightEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("PromptsNight");
    }
}
