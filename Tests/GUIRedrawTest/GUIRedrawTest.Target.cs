namespace LunaBuild.Core.Targets;

public sealed class GUIRedrawTestTargetRules : TargetRules
{
    public GUIRedrawTestTargetRules()
        : base("GUIRedrawTest", "Tests/GUIRedrawTest", "Tests/GUIRedrawTest/GUIRedrawTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "gui", "gpu");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "GUI", "Test");
    }
}
