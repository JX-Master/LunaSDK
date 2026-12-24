namespace LunaBuild.Core.Targets;

public sealed class GUITestTargetRules : TargetRules
{
    public GUITestTargetRules()
        : base(
            name: "GUITest",
            targetDirectory: "Examples/GUITest",
            rulesPath: "Examples/GUITest/GUITest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Window", "RHI", "RHIUtility", "Font", "VG", "GUI", "GUIWindow");
    }
}
