namespace LunaBuild.Core.Targets;

public sealed class HTTPSTestTargetRules : TargetRules
{
    public HTTPSTestTargetRules() : base("HTTPSTest", "Tests/HTTPSTest", "Tests/HTTPSTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "network");
        Headers("../Shared/HTTPChecks.hpp", "../Shared/TLSFixtures.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Network", "TLS", "HTTP", "HTTPS", "Test");
    }
}
