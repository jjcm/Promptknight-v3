using UnrealBuildTool;
public class PromptsNight : ModuleRules
{
    public PromptsNight(ReadOnlyTargetRules target) : base(target)
    {
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] {"TextureUtilitiesCommon","TargetPlatform","StaticMeshDescription","MeshDescription","AssetRegistry"});
        if (Target.Platform == UnrealTargetPlatform.Mac) PublicFrameworks.Add("Security");
        AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {"Core","CoreUObject","Engine","InputCore","ProceduralMeshComponent","NetCore"});
        PrivateDependencyModuleNames.AddRange(new[] {"Slate","SlateCore","RenderCore","RHI","ApplicationCore","ImageWrapper","ImageCore","Json","JsonUtilities","HTTP","WebSockets","Sockets","Networking","AudioMixer"});
    }
}
