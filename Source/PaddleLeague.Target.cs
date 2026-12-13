using UnrealBuildTool;

public class PaddleLeagueTarget : TargetRules
{
    public PaddleLeagueTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("PaddleLeague");
    }
}
