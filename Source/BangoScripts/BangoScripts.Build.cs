using UnrealBuildTool;

public class BangoScripts : ModuleRules
{
	public BangoScripts(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Public: game modules include Bango headers that use these (subsystems, settings, commands).
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"DeveloperSettings",
			}
		);

		// For the editor's search of the project's entry IDs (Bango::CollectProjectEntryIds).
		PrivateDependencyModuleNames.Add("AssetRegistry");

		// For showing errors in a Test build's viewport (Bango::ReportError), where Unreal's on-screen messages are compiled out.
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
	}
}
