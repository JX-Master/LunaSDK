namespace LunaBuild.Core.Targets;

public sealed class MakeSystemTestTargetRules : TargetRules
{
    public MakeSystemTestTargetRules()
        : base(
            name: "MakeSystemTest",
            targetDirectory: "Tests/MakeSystemTest",
            rulesPath: "Tests/MakeSystemTest/MakeSystemTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit");
        Headers("*.hpp");
        MetaHeaders("WriteFileCommand.hpp");
        Sources("Main.cpp");
        DependsOn("Runtime", "MakeSystem", "Test");
    }
}
