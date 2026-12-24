namespace LunaBuild.Core.Targets;

public sealed class ImGuiTestTargetRules : TargetRules
{
    public ImGuiTestTargetRules()
        : base(
            name: "ImGuiTest",
            targetDirectory: "Examples/ImGuiTest",
            rulesPath: "Examples/ImGuiTest/ImGuiTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("Source/**.cpp");
        DependsOn("Runtime", "Window", "RHI", "ImGui");
    }
}
