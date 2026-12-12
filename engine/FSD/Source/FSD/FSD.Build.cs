// Link the graph and registry tools used to author the pure Pak probe.
using UnrealBuildTool;

public class FSD : ModuleRules
{
    // Link only the engine modules needed by the editor commandlet.
    public FSD(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "UnrealEd", "BlueprintGraph",
            "KismetCompiler", "AssetRegistry", "FSDEngine", "UMG", "UMGEditor", "Slate", "SlateCore"
        });
    }
}
