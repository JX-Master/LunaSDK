namespace LunaBuild.Core.Targets;

public sealed class SQLTestTargetRules : TargetRules
{
    public SQLTestTargetRules() : base("SQLTest", "Tests/SQLTest", "Tests/SQLTest/SQLTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "SQL", "Test");
    }
}
