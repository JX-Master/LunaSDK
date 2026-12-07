namespace LunaBuild.Core.Targets;

public sealed class SDFTargetRules : TargetRules
{
    public SDFTargetRules()
        : base(name: "SDF", targetDirectory: "Modules/Luna/SDF", rulesPath: "Modules/Luna/SDF/SDF.Target.cs")
    {
        Headers("*.hpp", "Source/**.hpp");
        MetaHeaders("Renderer.hpp", "Source/Internal.hpp");
        Sources("Source/**.cpp");
        Shader("Source/SDFVS.cxx", "vertex", "vs_main");
        Shader("Source/SDFPS.cxx", "pixel", "ps_main");
        DependsOn("Runtime", "RHI");
    }
}
