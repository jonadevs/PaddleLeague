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
        RuntimeDependencies.Add("$(ProjectDir)/Fonts/*.ttf", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/Fonts/*.txt", StagedFileType.NonUFS);
        // The court mixer reads these PCM recordings through Unreal's virtual file system.
        RuntimeDependencies.Add("$(ProjectDir)/Audio/*.wav", StagedFileType.UFS);
        RuntimeDependencies.Add("$(ProjectDir)/Audio/Sources.txt", StagedFileType.UFS);
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            // Use the engine's SDL3 headers and stage the Windows controller runtime.
            AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
            RuntimeDependencies.Add("$(ProjectDir)/ThirdParty/SDL3/SDL3.dll");
            RuntimeDependencies.Add("$(ProjectDir)/ThirdParty/SDL3/LICENSE.txt");
        }
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "EOSSDK", "EOSShared", "SocketSubsystemEOS", "NetCore", "Sockets", "ApplicationCore", "AudioMixer", "Chaos", "ChaosCore", "ProceduralMeshComponent", "RHI", "RenderCore", "Slate", "SlateCore" });
    }
}
