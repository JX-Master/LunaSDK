namespace LunaBuild.Core.Targets;

public sealed class SDFTestTargetRules : TargetRules
{
    public SDFTestTargetRules()
        : base(name: "SDFTest", targetDirectory: "Tests/SDFTest", rulesPath: "Tests/SDFTest/SDFTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "gpu");
        Sources("Source/**.cpp");
        DependsOn("Runtime", "RHI", "SDF", "Test");
    }
}
