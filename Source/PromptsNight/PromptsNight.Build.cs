using UnrealBuildTool;
public class PromptsNight : ModuleRules
{
    public PromptsNight(ReadOnlyTargetRules target) : base(target)
    {
        // Independent translation units keep local type aliases and helpers
        // isolated even when a clean Git checkout has no adaptive working set.
        bUseUnity = false;
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] {"TextureUtilitiesCommon","TargetPlatform","StaticMeshDescription","MeshDescription","AssetRegistry"});
        if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("Advapi32.lib");
        if (Target.Platform == UnrealTargetPlatform.Mac) PublicFrameworks.Add("Security");
        if (Target.Platform == UnrealTargetPlatform.Linux)
        {
            AddEngineThirdPartyPrivateStaticDependencies(Target, "libcurl");
            PrivateDependencyModuleNames.Add("SSL");
        }
        else PrivateDependencyModuleNames.Add("WebSockets");
        if (Target.Platform == UnrealTargetPlatform.Linux && !Target.bBuildEditor)
            AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
        AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {"Core","CoreUObject","Engine","InputCore","ProceduralMeshComponent","NetCore"});
        PrivateDependencyModuleNames.AddRange(new[] {"Slate","SlateCore","EngineSettings","RenderCore","RHI","ApplicationCore","ImageWrapper","ImageCore","Json","JsonUtilities","HTTP","Sockets","Networking","AudioMixer"});
    }
}
