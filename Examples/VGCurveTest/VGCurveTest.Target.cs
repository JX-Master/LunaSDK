namespace LunaBuild.Core.Targets;

public sealed class VGCurveTestTargetRules : TargetRules
{
    public VGCurveTestTargetRules()
        : base(
            name: "VGCurveTest",
            targetDirectory: "Examples/VGCurveTest",
            rulesPath: "Examples/VGCurveTest/VGCurveTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Window", "RHI", "Font", "VG", "EditorGUI", "GUIWindow");
    }
}
