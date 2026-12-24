namespace LunaBuild.Core.Targets;

public sealed class FontArrangeTestTargetRules : TargetRules
{
    public FontArrangeTestTargetRules()
        : base(
            name: "FontArrangeTest",
            targetDirectory: "Examples/FontArrangeTest",
            rulesPath: "Examples/FontArrangeTest/FontArrangeTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Window", "RHI", "Font", "VG");
    }
}
