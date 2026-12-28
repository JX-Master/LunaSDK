namespace LunaBuild.Core.Targets;

public sealed class EditorGUIRedrawTestTargetRules : TargetRules
{
    public EditorGUIRedrawTestTargetRules()
        : base("EditorGUIRedrawTest", "Tests/EditorGUIRedrawTest", "Tests/EditorGUIRedrawTest/EditorGUIRedrawTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "gui", "gpu");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "GUI", "EditorGUI", "Test");
    }
}
