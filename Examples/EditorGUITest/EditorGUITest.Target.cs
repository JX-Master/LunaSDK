namespace LunaBuild.Core.Targets;

public sealed class EditorGUITestTargetRules : TargetRules
{
    public EditorGUITestTargetRules()
        : base(
            name: "EditorGUITest",
            targetDirectory: "Examples/EditorGUITest",
            rulesPath: "Examples/EditorGUITest/EditorGUITest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Examples;
        Kind = BuildTargetKind.Executable;
        Headers("Source/*.hpp");
        Sources("Source/**.cpp");
        RuntimeFiles("Assets/*.png");
        DependsOn("Runtime", "Window", "RHI", "RHIUtility", "Font", "Image", "VG", "GUI", "EditorGUI", "GUIWindow");
    }
}
