using UnrealBuildTool;

public class PaddleLeague : ModuleRules
{
    public PaddleLeague(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        // Compile each file on its own. Several files keep short file-local names (HalfWidth, CarStart, ...), and
        // unity builds paste files together in batches that shift whenever a file is added or edited, so the same
        // code built or failed depending on the batching. The module is small enough that this costs little.
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "EOSSDK", "EOSShared", "SocketSubsystemEOS", "NetCore", "Sockets", "ApplicationCore", "AudioMixer", "Chaos", "ProceduralMeshComponent", "RHI", "RenderCore", "Slate", "SlateCore" });
    }
}
