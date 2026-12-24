namespace LunaBuild.Core.Targets;

public sealed class TLSTestTargetRules : TargetRules
{
    public TLSTestTargetRules() : base("TLSTest", "Tests/TLSTest", "Tests/TLSTest/TLSTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "network");
        Headers("../Shared/TLSFixtures.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "TLS", "Test");
    }
}
