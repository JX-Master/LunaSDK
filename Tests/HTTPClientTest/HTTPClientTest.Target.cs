namespace LunaBuild.Core.Targets;

public sealed class HTTPClientTestTargetRules : TargetRules
{
    public HTTPClientTestTargetRules() : base("HTTPClientTest", "Tests/HTTPClientTest", "Tests/HTTPClientTest/HTTPClientTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "network");
        Headers("../Shared/HTTPChecks.hpp", "Source/TestTransport.hpp");
        MetaHeaders("Source/TestTransport.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Network", "HTTP", "Test");
    }
}
