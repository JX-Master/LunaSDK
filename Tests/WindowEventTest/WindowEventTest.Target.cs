namespace LunaBuild.Core.Targets;

public sealed class WindowEventTestTargetRules : TargetRules
{
    public WindowEventTestTargetRules() : base("WindowEventTest", "Tests/WindowEventTest", "Tests/WindowEventTest/WindowEventTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit", "window");
        Headers("Source/*.hpp");
        MetaHeaders("Source/TestEvent.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Window", "Test");
    }
}
