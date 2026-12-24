namespace LunaBuild.Core.Targets;

public sealed class RHITest2TriangleTargetRules : TargetRules
{
    public RHITest2TriangleTargetRules()
        : base(
            name: "RHITest2_Triangle",
            targetDirectory: "Examples/RHITests/RHITest2_Triangle",
            rulesPath: "Examples/RHITests/RHITest2_Triangle/RHITest2_Triangle.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Sources("*.cpp");
        Shader("TestTriangleVS.cxx", "vertex", "vs_main");
        Shader("TestTrianglePS.cxx", "pixel", "ps_main");
        DependsOn("Runtime", "RHI", "RHITestBed");
    }
}
