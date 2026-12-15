using UnrealBuildTool;

public class PaddleLeague : ModuleRules
{
    public PaddleLeague(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "AudioMixer", "Chaos", "ProceduralMeshComponent", "RHI", "RenderCore", "Slate", "SlateCore" });
    }
}
