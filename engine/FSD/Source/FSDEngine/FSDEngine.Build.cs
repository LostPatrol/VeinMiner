// Compile editor-only declarations for stock FSDEngine CSG assets.
using UnrealBuildTool;

public class FSDEngine : ModuleRules
{
    // Keep the stock FSDEngine script package name for serialized references.
    public FSDEngine(ReadOnlyTargetRules target) : base(target)
    {
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
    }
}
