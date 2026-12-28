namespace LunaBuild.Core.Targets;

public sealed class TLSNetworkTestTargetRules : TargetRules
{
    public TLSNetworkTestTargetRules() : base("TLSNetworkTest", "Tests/TLSNetworkTest", "Tests/TLSNetworkTest/TLSNetworkTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "network");
        Headers("../Shared/TLSFixtures.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Network", "TLS", "TLSNetwork", "Test");
    }
}
