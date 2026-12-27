namespace LunaBuild.Core.Targets;

public sealed class SQLTestTargetRules : TargetRules
{
    public SQLTestTargetRules() : base("SQLTest", "Tests/SQLTest", "Tests/SQLTest/SQLTest.Target.cs")
    {
        Kind = BuildTargetKind.Executable;
        Category = BuildTargetCategory.Tests;
        Tags("unit");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Test", "SQL");
    }
}
