namespace LunaBuild.Core.Targets;

public sealed class WindowAppDirTestTargetRules : TargetRules
{
    public WindowAppDirTestTargetRules()
        : base(
            name: "WindowAppDirTest",
            targetDirectory: "Tests/WindowAppDirTest",
            rulesPath: "Tests/WindowAppDirTest/WindowAppDirTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "window");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Window", "VFS", "Test");
    }
}
