namespace LunaBuild.Core.Targets;

public sealed class RHITest0EmptyTargetRules : TargetRules
{
    public RHITest0EmptyTargetRules()
        : base(
            name: "RHITest0_Empty",
            targetDirectory: "Examples/RHITests/RHITest0_Empty",
            rulesPath: "Examples/RHITests/RHITest0_Empty/RHITest0_Empty.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("*.cpp");
        DependsOn("Runtime", "RHI", "RHITestBed");
    }
}
