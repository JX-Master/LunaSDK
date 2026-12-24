namespace LunaBuild.Core.Targets;

public sealed class TestTargetRules : TargetRules
{
    public TestTargetRules()
        : base(
            name: "Test",
            targetDirectory: "Modules/Luna/Test",
            rulesPath: "Modules/Luna/Test/Test.Target.cs")
    {
        Category = BuildTargetCategory.Tests;
        Headers("*.hpp", "Source/*.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime");
    }
}
