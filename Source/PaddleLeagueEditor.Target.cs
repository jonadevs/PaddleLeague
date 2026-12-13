using UnrealBuildTool;

public class PaddleLeagueEditorTarget : TargetRules
{
    public PaddleLeagueEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("PaddleLeague");
    }
}
