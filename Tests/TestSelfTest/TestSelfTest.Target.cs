namespace LunaBuild.Core.Targets;

public sealed class TestSelfTestTargetRules : TargetRules
{
    public TestSelfTestTargetRules()
        : base(
            name: "TestSelfTest",
            targetDirectory: "Tests/TestSelfTest",
            rulesPath: "Tests/TestSelfTest/TestSelfTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "test-framework");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Test");
    }
}
