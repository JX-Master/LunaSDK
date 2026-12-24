namespace LunaBuild.Core.Targets;

public sealed class VGTestTargetRules : TargetRules
{
    public VGTestTargetRules()
        : base(
            name: "VGTest",
            targetDirectory: "Examples/VGTest",
            rulesPath: "Examples/VGTest/VGTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Window", "RHI", "Font", "VG", "HID");
    }
}
