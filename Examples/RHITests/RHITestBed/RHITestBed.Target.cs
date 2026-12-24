namespace LunaBuild.Core.Targets;

public sealed class RHITestBedTargetRules : TargetRules
{
    public RHITestBedTargetRules()
        : base(
            name: "RHITestBed",
            targetDirectory: "Examples/RHITests/RHITestBed",
            rulesPath: "Examples/RHITests/RHITestBed/RHITestBed.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Headers("*.hpp");
        Sources("*.cpp");
        DependsOn("Runtime", "RHI", "RHIUtility", "Window");
    }
}
