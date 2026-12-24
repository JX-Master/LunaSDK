namespace LunaBuild.Core.Targets;

public sealed class AHITestTargetRules : TargetRules
{
    public AHITestTargetRules()
        : base(
            name: "AHITest",
            targetDirectory: "Examples/AHITest",
            rulesPath: "Examples/AHITest/AHITest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("*.cpp");
        DependsOn("Runtime", "AHI", "RHI", "Window", "Font", "VG", "EditorGUI", "GUIWindow");
    }
}
