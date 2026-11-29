using UnrealBuildTool;

public class MultiplayerSessions : ModuleRules
{
    public MultiplayerSessions(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "OnlineSubsystem", "UMG" });
        PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystemSteam", "OnlineSubsystemUtils", "EngineSettings", "Slate", "SlateCore" });
    }
}
