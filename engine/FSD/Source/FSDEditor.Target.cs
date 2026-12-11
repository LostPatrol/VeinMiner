// Build the authoring commandlet under the stock script package name.
using UnrealBuildTool;

public class FSDEditorTarget : TargetRules
{
    // Set up the editor target used to generate and cook the Blueprint probe.
    public FSDEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("FSD");
    }
}
