namespace LunaBuild.Core.Targets;

public sealed class MCPTestServerTargetRules : TargetRules
{
    public MCPTestServerTargetRules()
        : base(
            name: "MCPTestServer",
            targetDirectory: "Examples/MCPTestServer",
            rulesPath: "Examples/MCPTestServer/MCPTestServer.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Frontend", "Network", "HTTP", "MCP");
    }
}
