using System.Diagnostics;
using LunaBuild.Core;
using LunaBuild.Core.MakeSystem;

namespace LunaBuild.Core.Tests;

internal static class Program
{
    private static int _passed;

    private static int Main()
    {
        var tests = new (string Name, Action Body)[]
        {
            ("target discovery does not scan subdirectories by default", RootOnlyTargetDiscovery),
            ("explicit target directories preserve project boundaries", ExplicitTargetDirectories),
            ("target directory edits invalidate the compiled rules cache", TargetDirectoryCacheInvalidation),
            ("target directories must exist inside their project", TargetDirectoryValidation),
            ("imports isolate configuration and qualify dependencies", ImportIsolation),
            ("duplicate imports are rejected with chains", DuplicateImport),
            ("project configuration freezes before ConfigureProject", FrozenConfiguration),
            ("import cycles are rejected", ImportCycle),
            ("sibling project targets are not visible", SiblingVisibility),
            ("native link configurations must be compatible", LinkCompatibility),
            ("static archives contain only their own objects", StaticArchivesContainOnlyOwnObjects),
            ("explicit static targets remain static in shared builds", ExplicitStaticTargetsInSharedBuilds),
            ("shared dependencies already beside consumers are not copied onto themselves", SameDirectoryRuntimeStaging),
            ("symlink imports use canonical project identity", CanonicalSymlinkIdentity),
            ("rule edits invalidate the compiled rules cache", RulesCacheInvalidation),
            ("custom imported build roots own the final rules assembly", CustomImportedBuildRoot),
            ("projects cannot share one build root", DuplicateBuildRoot),
            ("dotnet builds honor the requested configuration", DotNetBuildConfiguration),
            ("dotnet builds clear inherited MSBuild environment variables", DotNetBuildClearsInheritedMsBuildEnvironment),
            ("cpp actions describe their input and output files", CppActionDescriptions),
            ("make system reports indexed task progress", IndexedTaskProgress),
            ("make system initializes each action executor once", ActionExecutorInitialization),
            ("make system releases dependents without batch barriers", AsyncDagScheduling),
            ("aggregate actions execute without task progress", AggregateActionsDoNotReportProgress),
            ("application targets produce native executable graphs", ApplicationTargetGraph),
            ("MSVC UTF-8 compilation is enabled by default and configurable", MsvcUtf8CompilationOption),
            ("MSVC environment capture normalizes duplicate path keys", MsvcEnvironmentCapture),
            ("apple deployment settings affect layout and commands", AppleDeploymentSettings),
            ("metadata headers parse independently before a single merge", HeaderMetadataGraph),
            ("file snapshots reuse normalized paths and cache missing files", FileSnapshotAliases),
            ("file snapshots refresh between build invocations", FileSnapshotBuildLifetime),
            ("execution observes files created after dependency analysis", FileSnapshotGeneratedOutputs),
            ("deleted implicit dependencies invalidate cached actions", DeletedImplicitDependency),
            ("examples category is excluded by default and filterable", ExamplesCategoryExcludedByDefaultAndFilterable),
            ("target tags normalize and reset across evaluations", TargetTagsNormalizeAndResetAcrossEvaluations),
            ("GenerateTargets builds selected subset in single graph", GenerateTargetsBuildsSelectedSubsetInSingleGraph),
            ("TestTargetSelector filters by category, kind, and tags", TestTargetSelectorFiltersByCategoryKindAndTags),
            ("JUnitReportMerger merges XML and synthesizes crash/timeout", JUnitReportMergerMergesXmlAndSynthesizesCrashAndTimeout),
        };

        foreach(var test in tests)
        {
            try
            {
                test.Body();
                ++_passed;
                Console.WriteLine($"PASS {test.Name}");
            }
            catch(Exception exception)
            {
                Console.Error.WriteLine($"FAIL {test.Name}{Environment.NewLine}{exception}");
                return 1;
            }
        }

        Console.WriteLine($"Passed {_passed} LunaBuild Core tests.");
        return 0;
    }

    private static void FileSnapshotAliases()
    {
        using var scope = new TestScope();
        var root = scope.Project("FileSnapshotAliases");
        Write(root, "input/Header.hpp", "// input\n");
        var workspace = new BuildWorkspace(root);
        var path = workspace.ResolveRepositoryPath("input/Header.hpp");
        var originalTime = DateTime.UtcNow.AddMinutes(-5);
        File.SetLastWriteTimeUtc(path, originalTime);
        var snapshot = new FileStateSnapshot(workspace);
        var first = snapshot.Get("input/Header.hpp");
        True(first.Exists, "existing snapshot input");
        Equal(first, snapshot.Get(path), "absolute and relative aliases share state");
        Equal(first, snapshot.Get("input/../input/Header.hpp"), "normalized relative alias");
        if(OperatingSystem.IsWindows())
        {
            Equal(first, snapshot.Get(path.ToUpperInvariant()), "Windows case aliases share state");
        }
        Equal(1, snapshot.FilesReadCount, "aliases cause one metadata read");
        File.SetLastWriteTimeUtc(path, originalTime.AddMinutes(1));
        Equal(first, snapshot.Get(path), "a snapshot remains stable within its analysis pass");
        True(new FileStateSnapshot(workspace).Get(path).Timestamp > first.Timestamp, "a new pass observes edits");

        var missingPath = workspace.ResolveRepositoryPath("input/Missing.hpp");
        True(!snapshot.Get(missingPath).Exists, "missing files have an explicit state");
        File.WriteAllText(missingPath, "// generated later\n");
        True(!snapshot.Get(missingPath).Exists, "missing state is also cached for this pass");
        True(new FileStateSnapshot(workspace).Get(missingPath).Exists, "a new pass observes created files");
        File.Delete(path);
        True(snapshot.Get(path).Exists, "previous snapshot is immutable after deletion");
        True(!new FileStateSnapshot(workspace).Get(path).Exists, "a new pass observes deletion");
        Equal(2, snapshot.FilesReadCount, "two unique paths were read");
    }

    private static void FileSnapshotBuildLifetime()
    {
        using var scope = new TestScope();
        var root = scope.Project("FileSnapshotBuildLifetime");
        var workspace = new BuildWorkspace(root);
        Write(root, "Header.hpp", "// shared input\n");
        var input = new BuildGraphNode(BuildGraphIds.File("Header.hpp"), BuildGraphNodeKind.File, "Header.hpp", null,
            Array.Empty<string>(), Array.Empty<string>(), Array.Empty<string>(), Array.Empty<string>());
        var first = TestFileActionNode("out/first.txt", "first", 0) with { Dependencies = new[] { input.Id } };
        var second = TestFileActionNode("out/second.txt", "second", 0) with { Dependencies = new[] { input.Id } };
        var graph = new BuildGraph(2, BuildOptions.HostDefault(), new[] { input, first, second }, new[] { first.Id, second.Id });
        var backend = new MakeSystemBackend(new[] { new TestFileActionExecutor() });
        File.SetLastWriteTimeUtc(workspace.ResolveRepositoryPath(input.Path!), DateTime.UtcNow.AddMinutes(-5));
        Equal(2, backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().ActionsExecuted, "initial shared-input actions");
        True(backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().UpToDate, "new outputs are recorded from live state");
        foreach(var node in new[] { first, second })
        {
            File.SetLastWriteTimeUtc(workspace.ResolveRepositoryPath(node.Path!), DateTime.UtcNow.AddMinutes(-2));
        }
        File.SetLastWriteTimeUtc(workspace.ResolveRepositoryPath(input.Path!), DateTime.UtcNow.AddMinutes(-1));
        Equal(2, backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().ActionsExecuted, "both consumers observe the changed input");
        True(backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().UpToDate, "rebuild output timestamps are current");
        File.Delete(workspace.ResolveRepositoryPath(second.Path!));
        Equal(1, backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().ActionsExecuted, "deleted output is detected on a later invocation");
        True(backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().UpToDate, "recreated output is current");
    }

    private static void FileSnapshotGeneratedOutputs()
    {
        using var scope = new TestScope();
        var workspace = new BuildWorkspace(scope.Project("FileSnapshotGeneratedOutputs"));
        const string headerPath = "out/Generated.hpp";
        var header = new BuildGraphNode(BuildGraphIds.File(headerPath), BuildGraphNodeKind.File, headerPath, null,
            Array.Empty<string>(), Array.Empty<string>(), Array.Empty<string>(), Array.Empty<string>());
        var producer = TestFileActionNode("out/producer.stamp", "producer", 0) with { Outputs = new[] { header.Id } };
        var consumer = TestFileActionNode("out/consumer.txt", "consumer", 0) with { Dependencies = new[] { producer.Id, header.Id } };
        var graph = new BuildGraph(2, BuildOptions.HostDefault(), new[] { header, producer, consumer }, new[] { consumer.Id });
        var executor = new TestFileActionExecutor(
            onStarted: description =>
            {
                if(description == "consumer")
                {
                    True(File.Exists(workspace.ResolveRepositoryPath(headerPath)), "consumer sees a header created after preflight");
                }
            },
            onFinished: description =>
            {
                if(description == "producer")
                {
                    File.WriteAllText(workspace.ResolveRepositoryPath(headerPath), "// generated header\n");
                }
            });
        var backend = new MakeSystemBackend(new[] { executor });
        Equal(2, backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().ActionsExecuted, "missing generated inputs are produced normally");
        True(backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().UpToDate, "live side-output timestamps are persisted");
    }

    private static void DeletedImplicitDependency()
    {
        using var scope = new TestScope();
        var root = scope.Project("DeletedImplicitDependency");
        var workspace = new BuildWorkspace(root);
        Write(root, "Hidden.hpp", "// compiler-discovered dependency\n");
        var node = TestFileActionNode("out/result.txt", "implicit", 0);
        Write(root, node.Path!, "cached output");
        File.SetLastWriteTimeUtc(workspace.ResolveRepositoryPath("Hidden.hpp"), DateTime.UtcNow.AddMinutes(-2));
        using(var cache = MakeSystemCache.Load(workspace))
        {
            cache.Set(node.Id, new MakeSystemCacheRecord(node.Command!, DateTime.UtcNow.Ticks,
                new[] { node.Path! }, Array.Empty<string>(), new[] { "Hidden.hpp" }));
            cache.Save();
        }
        var graph = new BuildGraph(2, BuildOptions.HostDefault(), new[] { node }, new[] { node.Id });
        var backend = new MakeSystemBackend(new[] { new TestFileActionExecutor(onStarted: _ =>
        {
            if(!File.Exists(workspace.ResolveRepositoryPath("Hidden.hpp")))
            {
                throw new InvalidOperationException("Missing implicit header reached the action.");
            }
        }) });
        True(backend.BuildAsync(workspace, graph).GetAwaiter().GetResult().UpToDate, "unchanged implicit dependency is current");
        File.Delete(workspace.ResolveRepositoryPath("Hidden.hpp"));
        Throws<MakeSystemException>(() => backend.BuildAsync(workspace, graph).GetAwaiter().GetResult(),
            "Missing implicit header reached the action", "a deleted implicit dependency cannot be silently up to date");
    }

    private static void HeaderMetadataGraph()
    {
        using var scope = new TestScope();
        var host = scope.Project("Meta");
        Write(host, "Meta.Project.cs", """
            using LunaBuild.Core;
            public sealed class MetaProjectRules : ProjectRules
            {
                public MetaProjectRules() : base("Meta") {}
                protected override void Configure(BuildWorkspace workspace, BuildOptions options)
                {
                    ActionConfiguration("luna.meta", targets: new Dictionary<string, string> { ["tool"] = "MetaTool" });
                }
            }
            """);
        Write(host, "MetaTool.Target.cs", """
            using LunaBuild.Core;
            public sealed class ToolRules : TargetRules
            {
                public ToolRules() : base("MetaTool", ".", "MetaTool.Target.cs")
                {
                    Kind = BuildTargetKind.Executable;
                    Sources("Tool.cpp");
                }
            }
            """);
        Write(host, "Dependency.Target.cs", """
            using LunaBuild.Core;
            public sealed class DependencyRules : TargetRules
            {
                public DependencyRules() : base("Dependency", ".", "Dependency.Target.cs")
                {
                    Sources("Dependency.cpp");
                    MetaHeaders("Dependency.hpp");
                }
            }
            """);
        Write(host, "Sample.Target.cs", """
            using LunaBuild.Core;
            public sealed class SampleRules : TargetRules
            {
                public SampleRules() : base("Sample", ".", "Sample.Target.cs")
                {
                    DependsOn("Dependency");
                    Sources("Sample.cpp");
                    MetaHeaders("A.hpp", "B.mm.hpp", "Empty.hpp");
                }
            }
            """);
        foreach(var file in new[] { "Tool.cpp", "Dependency.cpp", "Sample.cpp", "Dependency.hpp", "A.hpp", "B.mm.hpp", "Empty.hpp" })
        {
            Write(host, file, "// graph fixture\n");
        }
        Write(host, "Dependency.hpp", "//! @interface IDependency\nstruct IDependency {};\n");
        Write(host, "B.mm.hpp", "// Native type\n    @interface NativeObject\n@end\n");
        var session = CreateSession(host);
        var graph = new CppTargetGraphGenerator().Generate(session.HostWorkspace, session.HostProject.PrimaryOptions, session.Targets, "Sample");
        var parses = graph.Nodes.Where(node => node.Command?.StartsWith("kind=luna.meta.parse\n", StringComparison.Ordinal) == true &&
            node.Command.Contains("target=Meta.Sample\n", StringComparison.Ordinal)).ToArray();
        var merge = graph.Nodes.Single(node => node.Command?.StartsWith("kind=luna.meta.merge\n", StringComparison.Ordinal) == true &&
            node.Command.Contains("target=Meta.Sample\n", StringComparison.Ordinal));
        var upstreamMerge = graph.Nodes.Single(node => node.Command?.StartsWith("kind=luna.meta.merge\n", StringComparison.Ordinal) == true &&
            node.Command.Contains("target=Meta.Dependency\n", StringComparison.Ordinal));
        Equal(3, parses.Length, "one parse per reflected header");
        Equal(3, parses.Select(node => node.Path).Distinct(StringComparer.OrdinalIgnoreCase).Count(), "isolated parse outputs");
        foreach(var parse in parses)
        {
            Equal(1, parse.Command!.Split('\n').Count(line => line.StartsWith("header=", StringComparison.Ordinal)), "one header per parse invocation");
            Equal(3, parse.Command.Split('\n').Count(line => line.StartsWith("placeholder_header=", StringComparison.Ordinal)), "all local generated headers are virtual placeholders");
            Equal(0, parse.Outputs.Count, "parse must not publish shared generated headers");
            Equal(1, parse.Depfiles.Count, "per-header include dependencies");
            True(parse.Dependencies.Contains(upstreamMerge.Id), "upstream metadata is ready before parsing");
            True(!parse.Dependencies.Contains(merge.Id), "merge must not block its own parses");
            True(!parses.Any(other => parse.Dependencies.Contains(other.Id)), "sibling parses must be independent");
            True(merge.Dependencies.Contains(parse.Id), "merge waits for every parse");
        }
        Equal(3, merge.Command!.Split('\n').Count(line => line.StartsWith("input=", StringComparison.Ordinal)), "all intermediates are passed to merge");
        Equal(5, merge.Outputs.Count, "merge owns three headers and two registration files");
        True(upstreamMerge.Outputs.Any(id => id.EndsWith("Dependency.meta.generated.cpp", StringComparison.Ordinal)), "Doxygen interface comments preserve C++ registration");
        True(merge.Outputs.Any(id => id.EndsWith("Sample.meta.generated.mm", StringComparison.Ordinal)), "Objective-C++ registration language is preserved");
        var compiles = graph.Nodes.Where(node => node.Command?.StartsWith("kind=cpp.compile\n", StringComparison.Ordinal) == true &&
            node.Command.Contains("target=Meta.Sample\n", StringComparison.Ordinal)).ToArray();
        True(compiles.Length > 0 && compiles.All(node => node.Dependencies.Contains(merge.Id)), "C++ compilation waits for merged metadata");
        var generatedFileNodes = merge.Outputs.Select(id => graph.Nodes.Single(node => node.Id == id));
        True(generatedFileNodes.All(node => node.Command is null), "shared outputs have a single merge owner");
    }

    private static void RootOnlyTargetDiscovery()
    {
        using var scope = new TestScope();
        var root = SimpleProject(scope, "RootOnly", "RootOnly", "App");
        Write(root, "Modules/Unused.Target.cs", "This file must not be compiled.");
        Write(root, "Docs/Example.Target.cs", "This documentation sample must not be compiled.");
        Write(root, "Tools/Templates/Example.Project.cs", "This project sample must not be compiled.");

        var session = CreateSession(root);
        SequenceEqual(new[] { "RootOnly.App" }, session.Targets.Select(target => target.QualifiedName),
            "only root-level targets are discovered without explicit directories");
    }

    private static void ExplicitTargetDirectories()
    {
        using var scope = new TestScope();
        var root = scope.Project("Host");
        Write(root, "Host.Project.cs", """
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host")
                {
                    TargetDirectories("Source", "Source/Nested", "Source", "Tools/Compiler", "Source/Imported/Hidden");
                }
                protected override void ConfigureProject(Project project)
                {
                    project.ImportProject("Source/Imported");
                }
            }
            """);
        Write(root, "App.Target.cs", HeaderOnlyTarget("App", "Core", "Compiler", "Imported.Foreign"));
        Write(root, "Source/Nested/Core.Target.cs", HeaderOnlyTarget("Core"));
        Write(root, "Tools/Compiler/Compiler.Target.cs", HeaderOnlyTarget("Compiler"));
        Write(root, "Docs/Example.Target.cs", "This documentation sample must not be compiled.");
        Write(root, "Tools/Templates/Example.Target.cs", "This template must not be compiled.");
        Write(root, "Source/Imported/Imported.Project.cs", """
            using LunaBuild.Core;
            public sealed class ImportedRules : ProjectRules
            {
                public ImportedRules() : base("Imported")
                {
                    TargetDirectories("Hidden");
                }
            }
            """);
        Write(root, "Source/Imported/Hidden/Foreign.Target.cs", HeaderOnlyTarget("Foreign"));

        var session = CreateSession(root);
        SequenceEqual(new[] { "Host.App", "Host.Compiler", "Host.Core", "Imported.Foreign" },
            session.Targets.Select(target => target.QualifiedName),
            "listed directories recurse once and imported targets retain their owner");
    }

    private static void TargetDirectoryCacheInvalidation()
    {
        using var scope = new TestScope();
        var root = scope.Project("Host");
        Write(root, "Before/Rule.Target.cs", HeaderOnlyTarget("Before"));
        Write(root, "After/Rule.Target.cs", HeaderOnlyTarget("After"));
        foreach(var directory in new[] { "Before", "After" })
        {
            Write(root, "Host.Project.cs", $$"""
                using LunaBuild.Core;
                public sealed class HostRules : ProjectRules
                {
                    public HostRules() : base("Host")
                    {
                        TargetDirectories("{{directory}}");
                    }
                }
                """);
            var session = CreateSession(root);
            SequenceEqual(new[] { "Host." + directory }, session.Targets.Select(target => target.QualifiedName),
                "editing the directory list replaces discovered targets");
        }
    }

    private static void TargetDirectoryValidation()
    {
        using var scope = new TestScope();
        var root = scope.Project("Host");
        scope.Project("Outside");
        foreach(var directory in new[] { "Missing", "../Outside" })
        {
            Write(root, "Host.Project.cs", $$"""
                using LunaBuild.Core;
                public sealed class HostRules : ProjectRules
                {
                    public HostRules() : base("Host")
                    {
                        TargetDirectories("{{directory}}");
                    }
                }
                """);
            if(directory == "Missing")
            {
                Throws<DirectoryNotFoundException>(() => CreateSession(root), "Missing", "missing target directory");
            }
            else
            {
                Throws<InvalidOperationException>(() => CreateSession(root), "inside the project root", "outside target directory");
            }
        }
    }

    private static void ImportIsolation()
    {
        using var scope = new TestScope();
        var host = scope.Project("Host");
        var imported = scope.Project("Host/Imported");
        Write(imported, "Imported.Project.cs", """
            using LunaBuild.Core;
            public sealed class CommonProjectRules : ProjectRules
            {
                public CommonProjectRules() : base("Imported") {}
                protected override void ConfigureProperties(BuildWorkspace workspace)
                {
                    BooleanProperty("feature", false);
                }
                protected override void Configure(BuildWorkspace workspace, BuildOptions options)
                {
                    ActionConfiguration(
                        "test.action",
                        values: new Dictionary<string, string> { ["value"] = "imported" });
                }
            }
            """);
        Write(imported, "Core.Target.cs", HeaderOnlyTarget("Core"));

        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class CommonProjectRules : ProjectRules
            {
                public CommonProjectRules() : base("Host") {}
                protected override void ConfigureProperties(BuildWorkspace workspace)
                {
                    StringProperty("host_value", "host");
                }
                protected override void ConfigureProject(Project project)
                {
                    var imported = project.ImportProject("Imported");
                    imported.PrimaryOptions = imported.DefaultBuildOptions with
                    {
                        Mode = BuildMode.Release,
                        Platform = project.PrimaryOptions.Platform,
                        Architecture = project.PrimaryOptions.Architecture,
                        Shared = project.PrimaryOptions.Shared,
                        RhiApi = project.PrimaryOptions.RhiApi,
                        Properties = imported.ResolveProperties(
                            new Dictionary<string, string?> { ["feature"] = "true" }),
                    };
                    project.UseActionConfiguration(imported, "test.action");
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App", "Imported.Core"));
        Write(host, "Core.Target.cs", HeaderOnlyTarget("Core"));

        var session = CreateSession(host);
        Equal(2, session.Projects.Count, "project count");
        Equal("Host", session.HostProject.Name, "host name");
        var importedProject = session.Projects.Single(project => project.Name == "Imported");
        True(importedProject.PrimaryOptions.Properties.GetBoolean("feature"), "imported property mapping");
        Equal(BuildMode.Release, importedProject.PrimaryOptions.Mode, "imported mode isolation");
        Equal(BuildMode.Debug, session.HostProject.PrimaryOptions.Mode, "host mode isolation");
        True(!session.HostProject.PrimaryOptions.Properties.TryGetBoolean("feature", out _), "host property isolation");
        True(importedProject.BuildDirectory.StartsWith(session.HostWorkspace.BuildDirectory, StringComparison.OrdinalIgnoreCase), "imported build root");

        var app = session.Targets.Single(target => target.QualifiedName == "Host.App");
        Equal("Imported.Core", app.Dependencies.Single(), "qualified dependency");
        Equal("Host.Core", session.ResolveTargetName("Core"), "bare target selects host project");
        Equal("Imported.Core", session.ResolveTargetName("Imported.Core"), "qualified imported target selection");
        Equal("Imported", app.Options.FindActionConfiguration("test.action")?.ProviderProjectName, "adopted action provider");
        var graph = new CppTargetGraphGenerator().Generate(
            session.HostWorkspace,
            session.HostProject.PrimaryOptions,
            session.Targets,
            "App");
        Equal(2, graph.Version, "graph version");
        True(graph.Projects.Any(project => project.Name == "Imported" && !project.IsHost), "graph project table");
        True(graph.Nodes.Any(node => node.Id == "target://Host.App" && node.ProjectName == "Host"), "node project identity");

        var ideDirectory = Path.Combine(host, "ide");
        VSCodeWorkspaceWriter.Write(
            session.HostWorkspace,
            session.HostProject.PrimaryOptions,
            graph,
            session.Targets,
            ideDirectory);
        var tasks = File.ReadAllText(Path.Combine(ideDirectory, "tasks.json"));
        True(!tasks.Contains("Release", StringComparison.Ordinal), "IDE tasks must replay host options, not imported options");
    }

    private static void DuplicateImport()
    {
        using var scope = new TestScope();
        var imported = SimpleProject(scope, "Imported", "Imported", "Core");
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    project.ImportProject("{{CSharp(imported)}}");
                    project.ImportProject("{{CSharp(imported)}}");
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App"));
        Throws<InvalidOperationException>(() => CreateSession(host), "imported more than once", "duplicate import");
    }

    private static void FrozenConfiguration()
    {
        using var scope = new TestScope();
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", """
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    project.PrimaryOptions = project.DefaultBuildOptions;
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App"));
        Throws<InvalidOperationException>(() => CreateSession(host), "configuration is frozen", "frozen host configuration");
    }

    private static void ImportCycle()
    {
        using var scope = new TestScope();
        var host = scope.Project("Host");
        var child = scope.Project("Child");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project) => project.ImportProject("{{CSharp(child)}}");
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App"));
        Write(child, "Child.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class ChildRules : ProjectRules
            {
                public ChildRules() : base("Child") {}
                protected override void ConfigureProject(Project project) => project.ImportProject("{{CSharp(host)}}");
            }
            """);
        Write(child, "Core.Target.cs", HeaderOnlyTarget("Core"));
        Throws<InvalidOperationException>(() => CreateSession(host), "imported more than once", "cycle import");
    }

    private static void SiblingVisibility()
    {
        using var scope = new TestScope();
        var left = SimpleProject(scope, "Left", "Left", "Core", "Right.Core");
        var right = SimpleProject(scope, "Right", "Right", "Core");
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    project.ImportProject("{{CSharp(left)}}");
                    project.ImportProject("{{CSharp(right)}}");
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App", "Left.Core"));
        Throws<InvalidOperationException>(() => CreateSession(host), "not in `Left`'s import subtree", "sibling visibility");
    }

    private static void LinkCompatibility()
    {
        using var scope = new TestScope();
        var imported = scope.Project("Imported");
        Write(imported, "Imported.Project.cs", BasicProjectRules("Imported", "ImportedRules"));
        Write(imported, "Core.Target.cs", NativeTarget("Core", BuildTargetKind.SharedLibrary));
        Write(imported, "core.cpp", "int imported_core() { return 0; }");

        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    var imported = project.ImportProject("{{CSharp(imported)}}");
                    imported.PrimaryOptions = imported.DefaultBuildOptions with
                    {
                        Mode = BuildMode.Release,
                        Platform = project.PrimaryOptions.Platform,
                        Architecture = project.PrimaryOptions.Architecture,
                        Shared = project.PrimaryOptions.Shared,
                        RhiApi = project.PrimaryOptions.RhiApi,
                        Properties = imported.ResolveProperties(new Dictionary<string, string?>()),
                    };
                }
            }
            """);
        Write(host, "App.Target.cs", NativeTarget("App", BuildTargetKind.Executable, "Imported.Core"));
        Write(host, "app.cpp", "int main() { return 0; }");
        var session = CreateSession(host);
        Throws<InvalidOperationException>(
            () => new CppTargetGraphGenerator().Generate(
                session.HostWorkspace,
                session.HostProject.PrimaryOptions,
                session.Targets,
                "App"),
            "mode: consumer=Debug, dependency=Release",
            "link compatibility");
    }

    private static void SameDirectoryRuntimeStaging()
    {
        using var scope = new TestScope();
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", BasicProjectRules("Host", "HostRules"));
        Write(host, "Core.Target.cs", NativeTarget("Core", BuildTargetKind.SharedLibrary));
        Write(host, "core.cpp", "int host_core() { return 0; }");
        Write(host, "App.Target.cs", NativeTarget("App", BuildTargetKind.Executable, "Core"));
        Write(host, "app.cpp", "int main() { return 0; }");

        var session = CreateSession(host);
        var graph = new CppTargetGraphGenerator().Generate(
            session.HostWorkspace,
            session.HostProject.PrimaryOptions,
            session.Targets,
            "App");
        True(
            !graph.Nodes.Any(node => node.Command is not null &&
                node.Command.StartsWith("kind=file.copy", StringComparison.Ordinal) &&
                CopySourceEqualsOutput(node.Command)),
            "runtime staging must not emit a self-copy action");
    }

    private static bool CopySourceEqualsOutput(string command)
    {
        var values = command.Split('\n')
            .Select(line => line.Split('=', 2))
            .Where(parts => parts.Length == 2)
            .ToDictionary(parts => parts[0], parts => parts[1], StringComparer.Ordinal);
        return values.TryGetValue("source", out var source) &&
            values.TryGetValue("output", out var output) &&
            source.Equals(output, StringComparison.OrdinalIgnoreCase);
    }

    private static void CanonicalSymlinkIdentity()
    {
        if(OperatingSystem.IsWindows())
        {
            return;
        }

        using var scope = new TestScope();
        var imported = SimpleProject(scope, "RealParent/Imported", "Imported", "Core");
        var scopeRoot = Path.GetDirectoryName(Path.GetDirectoryName(imported)!)!;
        var link = Path.Combine(scopeRoot, "ParentLink");
        Directory.CreateSymbolicLink(link, Path.GetDirectoryName(imported)!);
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", """
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    project.ImportProject("../RealParent/Imported");
                    project.ImportProject("../ParentLink/Imported");
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App"));
        Throws<InvalidOperationException>(() => CreateSession(host), "imported more than once", "canonical symlink identity");
    }

    private static void RulesCacheInvalidation()
    {
        using var scope = new TestScope();
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", BasicProjectRules("Host", "HostRules"));
        Write(host, "Rule.Target.cs", HeaderOnlyTarget("Before"));
        var before = CreateSession(host);
        True(before.Targets.Any(target => target.QualifiedName == "Host.Before"), "initial rule assembly");

        Write(host, "Rule.Target.cs", HeaderOnlyTarget("After"));
        var after = CreateSession(host);
        True(after.Targets.Any(target => target.QualifiedName == "Host.After"), "recompiled rule assembly");
        True(after.Targets.All(target => target.QualifiedName != "Host.Before"), "stale rule type must not survive");
    }

    private static void CustomImportedBuildRoot()
    {
        using var scope = new TestScope();
        SimpleProject(scope, "Imported", "Imported", "Core");
        var customBuildRoot = scope.Project("CustomBuild");
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    var imported = project.ImportProject("../Imported");
                    imported.BuildDirectory = "{{CSharp(customBuildRoot)}}";
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App", "Imported.Core"));

        var session = CreateSession(host);
        var importedProject = session.Projects.Single(project => project.Name == "Imported");
        var expectedBuildRoot = new BuildWorkspace(importedProject.RootDirectory, customBuildRoot).BuildDirectory;
        Equal(expectedBuildRoot, importedProject.BuildDirectory, "custom build directory");
        True(
            Directory.EnumerateFiles(Path.Combine(customBuildRoot, "Rules"), "LunaBuild.ProjectRules.*.dll", SearchOption.AllDirectories).Any(),
            "rules assembly under custom build root");
    }

    private static void DuplicateBuildRoot()
    {
        using var scope = new TestScope();
        SimpleProject(scope, "Left", "Left", "Core");
        SimpleProject(scope, "Right", "Right", "Core");
        var sharedBuildRoot = scope.Project("SharedBuild");
        var host = scope.Project("Host");
        Write(host, "Host.Project.cs", $$"""
            using LunaBuild.Core;
            public sealed class HostRules : ProjectRules
            {
                public HostRules() : base("Host") {}
                protected override void ConfigureProject(Project project)
                {
                    var left = project.ImportProject("../Left");
                    var right = project.ImportProject("../Right");
                    left.BuildDirectory = "{{CSharp(sharedBuildRoot)}}";
                    right.BuildDirectory = "{{CSharp(sharedBuildRoot)}}";
                }
            }
            """);
        Write(host, "App.Target.cs", HeaderOnlyTarget("App", "Left.Core", "Right.Core"));
        Throws<InvalidOperationException>(() => CreateSession(host), "same build directory", "duplicate build root");
    }

    private static void DotNetBuildConfiguration()
    {
        using var scope = new TestScope();
        var root = scope.Project("DotNetRelease");
        Write(root, "global.json", """
            {
              "sdk": {
                "version": "9.0.100",
                "rollForward": "major"
              }
            }
            """);
        Write(root, "Probe.csproj", """
            <Project Sdk="Microsoft.NET.Sdk">
              <PropertyGroup>
                <OutputType>Exe</OutputType>
                <TargetFramework>net9.0</TargetFramework>
                <AssemblyName>releaseprobe</AssemblyName>
                <ImplicitUsings>enable</ImplicitUsings>
                <NuGetAudit>false</NuGetAudit>
              </PropertyGroup>
            </Project>
            """);
        Write(root, "Program.cs", "Console.WriteLine(\"release probe\");");

        var executable = OperatingSystem.IsWindows() ? "releaseprobe.exe" : "releaseprobe";
        var expectedOutput = Path.Combine("artifacts", "bin", "Probe", "release", executable);
        var options = BuildOptions.HostDefault() with { Mode = BuildMode.Release };
        var payload = string.Join('\n',
            "kind=dotnet.build",
            "name=Probe",
            "project=Probe.csproj",
            $"output={expectedOutput.Replace('\\', '/')}",
            "artifacts_dir=artifacts",
            "mode=Release");
        var node = new BuildGraphNode(
            Id: "file://" + expectedOutput.Replace('\\', '/'),
            Kind: BuildGraphNodeKind.File,
            Path: expectedOutput,
            Command: payload,
            Dependencies: Array.Empty<string>(),
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
        var graph = new BuildGraph(2, options, new[] { node }, new[] { node.Id });
        var context = new MakeActionContext(
            new BuildWorkspace(root),
            graph,
            node,
            "dotnet.build",
            payload,
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>());

        new DotNetBuildActionExecutor(TimeSpan.FromMinutes(1))
            .ExecuteAsync(context, CancellationToken.None)
            .GetAwaiter()
            .GetResult();
        True(File.Exists(Path.Combine(root, expectedOutput)), "release .NET output exists");
    }

    private static void DotNetBuildClearsInheritedMsBuildEnvironment()
    {
        var startInfo = new ProcessStartInfo();
        startInfo.Environment.Clear();
        startInfo.Environment["msbuildsdkspath"] = @"C:\poisoned\Sdks";
        startInfo.Environment["MSBUILD_EXE_PATH"] = @"C:\poisoned\MSBuild.dll";
        startInfo.Environment["MSBuildExtensionsPath"] = @"C:\poisoned\Extensions";
        startInfo.Environment["DOTNET_MSBUILD_SDK_RESOLVER_SDKS_DIR"] = @"C:\poisoned\ResolverSdks";
        startInfo.Environment["DOTNET_HOST_PATH"] = @"C:\poisoned\dotnet.exe";
        startInfo.Environment["DOTNET_ROOT"] = @"C:\dotnet";
        startInfo.Environment["PATH"] = @"C:\dotnet;C:\Windows";

        ProcessRunner.RemoveEnvironmentVariables(startInfo, ProcessRunner.NestedDotNetEnvironmentVariablesToRemove);

        True(!startInfo.Environment.Keys.Any(key => key.Equals("MSBuildSDKsPath", StringComparison.OrdinalIgnoreCase)), "MSBuildSDKsPath removed");
        True(!startInfo.Environment.Keys.Any(key => key.Equals("MSBUILD_EXE_PATH", StringComparison.OrdinalIgnoreCase)), "MSBUILD_EXE_PATH removed");
        True(!startInfo.Environment.Keys.Any(key => key.Equals("MSBuildExtensionsPath", StringComparison.OrdinalIgnoreCase)), "MSBuildExtensionsPath removed");
        True(!startInfo.Environment.Keys.Any(key => key.Equals("DOTNET_MSBUILD_SDK_RESOLVER_SDKS_DIR", StringComparison.OrdinalIgnoreCase)), "resolver SDK dir removed");
        True(!startInfo.Environment.Keys.Any(key => key.Equals("DOTNET_HOST_PATH", StringComparison.OrdinalIgnoreCase)), "DOTNET_HOST_PATH removed");
        Equal(@"C:\dotnet", startInfo.Environment["DOTNET_ROOT"], "DOTNET_ROOT preserved");
        Equal(@"C:\dotnet;C:\Windows", startInfo.Environment["PATH"], "PATH preserved");

        using var scope = new TestScope();
        var root = scope.Project("DotNetIsolatedEnv");
        Write(root, "global.json", """
            {
              "sdk": {
                "version": "9.0.100",
                "rollForward": "major"
              }
            }
            """);
        Write(root, "Probe.csproj", """
            <Project Sdk="Microsoft.NET.Sdk">
              <PropertyGroup>
                <OutputType>Exe</OutputType>
                <TargetFramework>net9.0</TargetFramework>
                <AssemblyName>envprobe</AssemblyName>
                <ImplicitUsings>enable</ImplicitUsings>
                <NuGetAudit>false</NuGetAudit>
              </PropertyGroup>
            </Project>
            """);
        Write(root, "Program.cs", "Console.WriteLine(\"env probe\");");

        var executable = OperatingSystem.IsWindows() ? "envprobe.exe" : "envprobe";
        var expectedOutput = Path.Combine("artifacts", "bin", "Probe", "release", executable);
        var options = BuildOptions.HostDefault() with { Mode = BuildMode.Release };
        var payload = string.Join('\n',
            "kind=dotnet.build",
            "name=Probe",
            "project=Probe.csproj",
            $"output={expectedOutput.Replace('\\', '/')}",
            "artifacts_dir=artifacts",
            "mode=Release");
        var node = new BuildGraphNode(
            Id: "file://" + expectedOutput.Replace('\\', '/'),
            Kind: BuildGraphNodeKind.File,
            Path: expectedOutput,
            Command: payload,
            Dependencies: Array.Empty<string>(),
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
        var graph = new BuildGraph(2, options, new[] { node }, new[] { node.Id });
        var context = new MakeActionContext(
            new BuildWorkspace(root),
            graph,
            node,
            "dotnet.build",
            payload,
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>());

        var previousSdksPath = Environment.GetEnvironmentVariable("MSBuildSDKsPath");
        var previousExePath = Environment.GetEnvironmentVariable("MSBUILD_EXE_PATH");
        try
        {
            Environment.SetEnvironmentVariable("MSBuildSDKsPath", Path.Combine(root, "poisoned-sdks"));
            Environment.SetEnvironmentVariable("MSBUILD_EXE_PATH", Path.Combine(root, "poisoned-msbuild.dll"));
            new DotNetBuildActionExecutor(TimeSpan.FromMinutes(1))
                .ExecuteAsync(context, CancellationToken.None)
                .GetAwaiter()
                .GetResult();
        }
        finally
        {
            Environment.SetEnvironmentVariable("MSBuildSDKsPath", previousSdksPath);
            Environment.SetEnvironmentVariable("MSBUILD_EXE_PATH", previousExePath);
        }

        True(File.Exists(Path.Combine(root, expectedOutput)), "isolated .NET output exists");
    }

    private static void CppActionDescriptions()
    {
        using var scope = new TestScope();
        var root = scope.Project("CppActionDescriptions");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault();
        var executor = new CppActionExecutor();

        var compilePayload = string.Join('\n',
            "kind=cpp.compile",
            "source=Source/Nested/alpha.cpp");
        var compileContext = ActionContext(workspace, options, "cpp.compile", compilePayload, "obj/alpha.o");
        Equal("compiling alpha.cpp", executor.GetDescription(compileContext), "compile action description");

        var linkPayload = string.Join('\n',
            "kind=cpp.link.shared",
            "output=bin/alpha.dll");
        var linkContext = ActionContext(workspace, options, "cpp.link.shared", linkPayload, "bin/alpha.dll");
        Equal("linking alpha.dll", executor.GetDescription(linkContext), "link action description");
    }

    private static void IndexedTaskProgress()
    {
        using var scope = new TestScope();
        var root = scope.Project("IndexedTaskProgress");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault();
        var firstPath = "out/first.txt";
        var secondPath = "out/second.txt";
        var first = TestFileActionNode(firstPath, "compiling alpha.cpp", delayMilliseconds: 40);
        var second = TestFileActionNode(secondPath, "linking alpha.dll", delayMilliseconds: 1);
        var target = new BuildGraphNode(
            Id: "target://Test",
            Kind: BuildGraphNodeKind.Virtual,
            Path: null,
            Command: "kind=target.inspect\nname=Test",
            Dependencies: new[] { first.Id, second.Id },
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
        var graph = new BuildGraph(2, options, new[] { first, second, target }, new[] { target.Id });
        var progress = new List<string>();
        var makeSystem = new MakeSystemBackend(
            new IMakeActionExecutor[] { new TestFileActionExecutor(), new AggregateActionExecutor() },
            maxParallelism: 2);
        var buildOptions = new MakeSystemBuildOptions
        {
            Progress = progress.Add,
        };

        var result = makeSystem.BuildAsync(
                workspace,
                graph,
                options: buildOptions)
            .GetAwaiter()
            .GetResult();

        Equal(3, result.ActionsExecuted, "executed command count includes the aggregate action");
        Equal(2, progress.Count, "progress line count");
        Equal("[1/2]compiling alpha.cpp", progress[0], "first progress line");
        Equal("[2/2]linking alpha.dll", progress[1], "second progress line");
        True(File.Exists(workspace.ResolveRepositoryPath(firstPath)), "first test action output");
        True(File.Exists(workspace.ResolveRepositoryPath(secondPath)), "second test action output");

        progress.Clear();
        var upToDate = makeSystem.BuildAsync(workspace, graph, options: buildOptions).GetAwaiter().GetResult();
        True(upToDate.UpToDate, "second test action build is up to date");
        Equal(0, upToDate.ActionsExecuted, "up-to-date action count");
        Equal(0, progress.Count, "up-to-date progress line count");
    }

    private static void AggregateActionsDoNotReportProgress()
    {
        using var scope = new TestScope();
        var root = scope.Project("AggregateActions");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault();
        var target = new BuildGraphNode(
            Id: "target://AggregateOnly",
            Kind: BuildGraphNodeKind.Virtual,
            Path: null,
            Command: "kind=target.inspect\nname=AggregateOnly",
            Dependencies: Array.Empty<string>(),
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
        var graph = new BuildGraph(2, options, new[] { target }, new[] { target.Id });
        var progress = new List<string>();
        var makeSystem = new MakeSystemBackend(new[] { new AggregateActionExecutor() });
        var buildOptions = new MakeSystemBuildOptions
        {
            Progress = progress.Add,
        };

        var first = makeSystem.BuildAsync(workspace, graph, options: buildOptions).GetAwaiter().GetResult();
        True(!first.UpToDate, "aggregate-only first build updates the cache");
        Equal(1, first.ActionsExecuted, "aggregate-only executed command count");
        Equal(0, progress.Count, "aggregate-only progress line count");

        var second = makeSystem.BuildAsync(workspace, graph, options: buildOptions).GetAwaiter().GetResult();
        True(second.UpToDate, "aggregate-only second build is up to date");
        Equal(0, progress.Count, "up-to-date aggregate progress line count");
    }

    private static MakeActionContext ActionContext(
        BuildWorkspace workspace,
        BuildOptions options,
        string actionKind,
        string payload,
        string path)
    {
        var node = new BuildGraphNode(
            Id: BuildGraphIds.File(path),
            Kind: BuildGraphNodeKind.File,
            Path: path,
            Command: payload,
            Dependencies: Array.Empty<string>(),
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
        var graph = new BuildGraph(2, options, new[] { node }, new[] { node.Id });
        return new MakeActionContext(
            workspace,
            graph,
            node,
            actionKind,
            payload,
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>(),
            Array.Empty<BuildGraphNode>());
    }

    private static BuildGraphNode TestFileActionNode(string path, string description, int delayMilliseconds)
    {
        return new BuildGraphNode(
            Id: BuildGraphIds.File(path),
            Kind: BuildGraphNodeKind.File,
            Path: path,
            Command: string.Join('\n',
                "kind=test.file",
                $"output={path}",
                $"description={description}",
                $"delay={delayMilliseconds}"),
            Dependencies: Array.Empty<string>(),
            OrderOnlyDependencies: Array.Empty<string>(),
            Outputs: Array.Empty<string>(),
            Depfiles: Array.Empty<string>());
    }

    private static BuildSession CreateSession(string root)
    {
        return BuildSession.Create(new BuildWorkspace(root), definition =>
        {
            var defaults = BuildOptions.HostDefault();
            return defaults with
            {
                Properties = definition.ResolveProperties(new Dictionary<string, string?>()),
            };
        });
    }

    private static void ApplicationTargetGraph()
    {
        using var scope = new TestScope();
        var root = scope.Project("ApplicationGraph");
        Write(root, "app.cpp", "int main() { return 0; }");
        Write(root, "App.Target.cs", string.Empty);
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with
        {
            Platform = BuildPlatform.MacOS,
            Architecture = "arm64",
            RhiApi = RhiApi.Metal,
            Apple = BuildOptions.HostDefault().Apple with { MacOSDeploymentTarget = "12.0" },
        };
        var target = new ApplicationTargetRules().ToDefinition(workspace, options, "Host", "host", isHostProject: true);
        var graph = new CppTargetGraphGenerator().Generate(workspace, options, new[] { target }, target.QualifiedName);
        var link = graph.Nodes.Single(node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.link.executable");
        True(link.Command!.Contains("application=true", StringComparison.Ordinal), "application link marker");
        True(link.Command.Contains("target=Host.App", StringComparison.Ordinal), "qualified application target name");
        True(target.Kind.ProducesNativeExecutable(), "application is a native executable producer");

        var windowsOptions = options with
        {
            Platform = BuildPlatform.Windows,
            Architecture = "x64",
            RhiApi = RhiApi.D3D12,
        };
        var windowsTarget = new ApplicationTargetRules().ToDefinition(workspace, windowsOptions, "Host", "windows", isHostProject: true);
        var windowsGraph = new CppTargetGraphGenerator().Generate(workspace, windowsOptions, new[] { windowsTarget }, windowsTarget.QualifiedName);
        var windowsLink = windowsGraph.Nodes.Single(node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.link.executable");
        True(windowsLink.Path!.EndsWith("App.exe", StringComparison.OrdinalIgnoreCase), "Windows application executable extension");
        True(windowsLink.Command!.Contains("application=true", StringComparison.Ordinal), "Windows application link marker");
    }

    private static void AsyncDagScheduling()
    {
        using var scope = new TestScope();
        var root = scope.Project("AsyncDagScheduling");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault();
        var slow = TestFileActionNode("out/slow.txt", "slow", delayMilliseconds: 300);
        var fast = TestFileActionNode("out/fast.txt", "fast", delayMilliseconds: 30);
        var dependent = TestFileActionNode("out/dependent.txt", "dependent", delayMilliseconds: 10) with
        {
            Dependencies = new[] { fast.Id },
        };
        var graph = new BuildGraph(2, options, new[] { slow, fast, dependent }, new[] { slow.Id, dependent.Id });

        var events = new List<string>();
        var eventsLock = new object();
        void Record(string value)
        {
            lock(eventsLock)
            {
                events.Add(value);
            }
        }

        var executor = new TestFileActionExecutor(
            onStarted: description => Record("start:" + description),
            onFinished: description => Record("finish:" + description));
        var makeSystem = new MakeSystemBackend(new[] { executor }, maxParallelism: 2);
        makeSystem.BuildAsync(workspace, graph).GetAwaiter().GetResult();

        int EventIndex(string value)
        {
            lock(eventsLock)
            {
                return events.IndexOf(value);
            }
        }

        True(EventIndex("finish:fast") < EventIndex("start:dependent"), "dependent waits for its own prerequisite");
        True(EventIndex("start:dependent") < EventIndex("finish:slow"), "dependent starts before an unrelated slow task finishes");
    }

    private static void StaticArchivesContainOnlyOwnObjects()
    {
        using var scope = new TestScope();
        var root = scope.Project("StaticArchivesContainOnlyOwnObjects");
        Write(root, "leaf.cpp", "int leaf() { return 1; }");
        Write(root, "middle.cpp", "int middle() { return leaf(); }");
        Write(root, "app.cpp", "int main() { return middle(); }");

        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with { Shared = false };
        var leaf = new NativeGraphTargetRules(
            "Leaf",
            "leaf.cpp",
            BuildTargetKind.StaticLibrary)
            .ToDefinition(workspace, options, "Host", "static", isHostProject: true);
        var middle = new NativeGraphTargetRules(
            "Middle",
            "middle.cpp",
            BuildTargetKind.StaticLibrary,
            dependencies: new[] { leaf.QualifiedName })
            .ToDefinition(workspace, options, "Host", "static", isHostProject: true);
        var app = new NativeGraphTargetRules(
            "App",
            "app.cpp",
            BuildTargetKind.Executable,
            dependencies: new[] { middle.QualifiedName })
            .ToDefinition(workspace, options, "Host", "static", isHostProject: true);

        var graph = new CppTargetGraphGenerator().Generate(
            workspace,
            options,
            new[] { leaf, middle, app },
            app.QualifiedName);
        var leafArchive = LinkNode(graph, "cpp.link.static", leaf.QualifiedName);
        var middleArchive = LinkNode(graph, "cpp.link.static", middle.QualifiedName);
        var executable = LinkNode(graph, "cpp.link.executable", app.QualifiedName);
        var leafObject = CompileNode(graph, leaf.QualifiedName);
        var middleObject = CompileNode(graph, middle.QualifiedName);
        var appObject = CompileNode(graph, app.QualifiedName);

        SequenceEqual(new[] { leafObject.Id }, LinkInputs(leafArchive), "leaf archive inputs");
        SequenceEqual(new[] { middleObject.Id }, LinkInputs(middleArchive), "middle archive inputs");
        SequenceEqual(new[] { leafObject.Id }, leafArchive.Dependencies, "leaf archive dependencies");
        SequenceEqual(new[] { middleObject.Id }, middleArchive.Dependencies, "middle archive dependencies");

        var middleTarget = graph.Nodes.Single(node => node.Id == BuildGraphIds.Target(middle.QualifiedName));
        True(middleTarget.Dependencies.Contains(BuildGraphIds.Target(leaf.QualifiedName), StringComparer.Ordinal),
            "middle target waits for its dependency target without adding it to the archive");

        var expectedExecutableInputs = new[] { appObject.Id, middleArchive.Id, leafArchive.Id };
        SequenceEqual(
            expectedExecutableInputs.Order(StringComparer.OrdinalIgnoreCase),
            LinkInputs(executable).Order(StringComparer.OrdinalIgnoreCase),
            "final executable receives dependent archives rather than dependent objects");
        SequenceEqual(
            expectedExecutableInputs,
            executable.Dependencies.Where(id => id != BuildGraphIds.Target(middle.QualifiedName)),
            "final executable dependency order");
    }

    private static void ExplicitStaticTargetsInSharedBuilds()
    {
        using var scope = new TestScope();
        var root = scope.Project("ExplicitStaticTargetsInSharedBuilds");
        Write(root, "dependency.c", "int dependency(void) { return 1; }");
        Write(root, "module.cpp", "int module() { return 1; }");
        var workspace = new BuildWorkspace(root);
        foreach(var platform in new[] { BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux })
        {
            var options = BuildOptions.HostDefault() with { Shared = true, Platform = platform };
            var dependency = new NativeGraphTargetRules("Dependency", "dependency.c", BuildTargetKind.StaticLibrary)
                .ToDefinition(workspace, options, "Host", "shared", isHostProject: true);
            var module = new NativeGraphTargetRules("Module", "module.cpp", BuildTargetKind.SharedLibrary,
                dependencies: new[] { dependency.QualifiedName })
                .ToDefinition(workspace, options, "Host", "shared", isHostProject: true);
            var graph = new CppTargetGraphGenerator().Generate(workspace, options, new[] { dependency, module }, module.QualifiedName);
            var archive = LinkNode(graph, "cpp.link.static", dependency.QualifiedName);
            var library = LinkNode(graph, "cpp.link.shared", module.QualifiedName);
            True(archive.Path!.EndsWith(platform == BuildPlatform.Windows ? ".lib" : ".a", StringComparison.Ordinal),
                "explicit static target has an archive extension");
            True(archive.Outputs.Count == 0, "static archive has no import-library side output");
            True(LinkInputs(library).Contains(archive.Id, StringComparer.Ordinal), "shared module links its static dependency");
            True(library.Outputs.Count == (platform == BuildPlatform.Windows ? 1 : 0), "shared module keeps platform side outputs");
        }
    }

    private static BuildGraphNode LinkNode(BuildGraph graph, string kind, string targetName)
    {
        return graph.Nodes.Single(node => node.Command is not null &&
            BuildActionKind.Extract(node.Command) == kind &&
            node.Command.Split('\n').Contains("target=" + targetName, StringComparer.Ordinal));
    }

    private static BuildGraphNode CompileNode(BuildGraph graph, string targetName)
    {
        return graph.Nodes.Single(node => node.Command is not null &&
            BuildActionKind.Extract(node.Command) == "cpp.compile" &&
            node.Command.Split('\n').Contains("target=" + targetName, StringComparer.Ordinal));
    }

    private static IReadOnlyList<string> LinkInputs(BuildGraphNode node)
    {
        return node.Command!.Split('\n')
            .Where(line => line.StartsWith("input=", StringComparison.Ordinal))
            .Select(line => line["input=".Length..])
            .ToArray();
    }

    private static void ActionExecutorInitialization()
    {
        using var scope = new TestScope();
        var root = scope.Project("ActionExecutorInitialization");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault();
        var first = TestFileActionNode("out/first.txt", "first", delayMilliseconds: 5);
        var second = TestFileActionNode("out/second.txt", "second", delayMilliseconds: 5);
        var graph = new BuildGraph(2, options, new[] { first, second }, new[] { first.Id, second.Id });
        var initializeCount = 0;
        var initialized = false;
        var executor = new TestFileActionExecutor(
            onStarted: _ => True(initialized, "action starts after executor initialization"),
            onInitialize: actions =>
            {
                ++initializeCount;
                Equal(2, actions.Count, "initialized action count");
                initialized = true;
            });
        var makeSystem = new MakeSystemBackend(new[] { executor }, maxParallelism: 2);

        makeSystem.BuildAsync(workspace, graph).GetAwaiter().GetResult();
        Equal(1, initializeCount, "single initialization for multiple actions");

        makeSystem.BuildAsync(workspace, graph).GetAwaiter().GetResult();
        Equal(1, initializeCount, "up-to-date build skips initialization");
    }

    private static void MsvcEnvironmentCapture()
    {
        var environment = MsvcToolchainLocator.ParseEnvironmentOutput("""
            ignored setup output
            __LUNABUILD_MSVC_ENVIRONMENT__
            PATH=C:\MSVC\bin;C:\Windows
            Path=C:\stale
            INCLUDE=C:\SDK\include=value
            """);
        Equal("C:\\MSVC\\bin;C:\\Windows", environment["PATH"], "uppercase vcvars PATH wins");
        Equal("C:\\SDK\\include=value", environment["INCLUDE"], "environment value preserves equals signs");

        var reversed = MsvcToolchainLocator.ParseEnvironmentOutput("""
            __LUNABUILD_MSVC_ENVIRONMENT__
            Path=C:\stale
            PATH=C:\MSVC\bin
            """);
        Equal("C:\\MSVC\\bin", reversed["PATH"], "uppercase PATH wins regardless of output order");

        var startInfo = new ProcessStartInfo();
        ProcessRunner.ApplyEnvironmentVariables(startInfo, environment);
        var pathKeys = startInfo.Environment.Keys
            .Where(key => key.Equals("PATH", StringComparison.OrdinalIgnoreCase))
            .ToArray();
        Equal(1, pathKeys.Length, "child process receives one normalized PATH entry");
        Equal("C:\\MSVC\\bin;C:\\Windows", startInfo.Environment[pathKeys[0]], "child process receives captured PATH");
    }

    private static void MsvcUtf8CompilationOption()
    {
        using var scope = new TestScope();
        var root = scope.Project("MsvcUtf8");
        Write(root, "app.cpp", "const char* text = \"中文\"; int main() { return text[0] == 0; }");
        Write(root, "App.Target.cs", string.Empty);
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with
        {
            Platform = BuildPlatform.Windows,
            Architecture = "x64",
            RhiApi = RhiApi.D3D12,
        };

        var defaultTarget = new ApplicationTargetRules().ToDefinition(
            workspace, options, "Host", "utf8-default", isHostProject: true);
        True(defaultTarget.EnableMsvcUtf8, "MSVC UTF-8 default");
        var defaultGraph = new CppTargetGraphGenerator().Generate(
            workspace, options, new[] { defaultTarget }, defaultTarget.QualifiedName);
        var defaultCompile = defaultGraph.Nodes.Single(
            node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.compile");
        True(defaultCompile.Command!.Contains("msvc_utf8=True", StringComparison.Ordinal),
            "enabled MSVC UTF-8 action identity");
        var defaultCommandsPath = Path.Combine(root, "compile_commands.default.json");
        CompileCommandsWriter.Write(workspace, defaultGraph, defaultCommandsPath);
        True(File.ReadAllText(defaultCommandsPath).Contains("/utf-8", StringComparison.Ordinal),
            "default MSVC UTF-8 compiler argument");

        var disabledTarget = new ApplicationTargetRules(enableMsvcUtf8: false).ToDefinition(
            workspace, options, "Host", "utf8-disabled", isHostProject: true);
        True(!disabledTarget.EnableMsvcUtf8, "disabled MSVC UTF-8 target option");
        var disabledGraph = new CppTargetGraphGenerator().Generate(
            workspace, options, new[] { disabledTarget }, disabledTarget.QualifiedName);
        var disabledCompile = disabledGraph.Nodes.Single(
            node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.compile");
        True(disabledCompile.Command!.Contains("msvc_utf8=False", StringComparison.Ordinal),
            "disabled MSVC UTF-8 action identity");
        var disabledCommandsPath = Path.Combine(root, "compile_commands.disabled.json");
        CompileCommandsWriter.Write(workspace, disabledGraph, disabledCommandsPath);
        True(!File.ReadAllText(disabledCommandsPath).Contains("/utf-8", StringComparison.Ordinal),
            "disabled MSVC UTF-8 compiler argument");
    }

    private static void AppleDeploymentSettings()
    {
        using var scope = new TestScope();
        var root = scope.Project("AppleOptions");
        Write(root, "app.cpp", "int main() { return 0; }");
        Write(root, "App.Target.cs", string.Empty);
        var workspace = new BuildWorkspace(root);
        var macOptions = BuildOptions.HostDefault() with
        {
            Platform = BuildPlatform.MacOS,
            Architecture = "arm64",
            RhiApi = RhiApi.Metal,
            Apple = BuildOptions.HostDefault().Apple with { MacOSDeploymentTarget = "12.0" },
        };
        var macTarget = new ApplicationTargetRules().ToDefinition(workspace, macOptions, "Host", "mac", isHostProject: true);
        var macGraph = new CppTargetGraphGenerator().Generate(workspace, macOptions, new[] { macTarget }, macTarget.QualifiedName);
        var macCompile = macGraph.Nodes.Single(node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.compile");
        True(macCompile.Command!.Contains("macos_deployment_target=12.0", StringComparison.Ordinal), "macOS deployment target in action identity");

        var iosOptions = macOptions with
        {
            Platform = BuildPlatform.IOS,
            Apple = macOptions.Apple with { SdkName = "iphonesimulator", IOSDeploymentTarget = "14.0" },
        };
        var segments = BuildOutputLayout.ConfigurationSegments(iosOptions);
        True(segments.Contains("iphonesimulator"), "iOS SDK isolates output directory");
        var iosTarget = new ApplicationTargetRules().ToDefinition(workspace, iosOptions, "Host", "ios", isHostProject: true);
        var iosGraph = new CppTargetGraphGenerator().Generate(workspace, iosOptions, new[] { iosTarget }, iosTarget.QualifiedName);
        var iosCompile = iosGraph.Nodes.Single(node => node.Command is not null && BuildActionKind.Extract(node.Command) == "cpp.compile");
        True(iosCompile.Path!.Replace('\\', '/').Contains("/IOS/iphonesimulator/arm64/Debug/", StringComparison.Ordinal), "iOS simulator object layout");
        True(iosCompile.Command!.Contains("ios_deployment_target=14.0", StringComparison.Ordinal), "iOS deployment target in action identity");
    }

    private static string SimpleProject(
        TestScope scope,
        string directory,
        string projectName,
        string targetName,
        params string[] dependencies)
    {
        var root = scope.Project(directory);
        Write(root, projectName + ".Project.cs", BasicProjectRules(projectName, projectName + "Rules"));
        Write(root, targetName + ".Target.cs", HeaderOnlyTarget(targetName, dependencies));
        return root;
    }

    private static string BasicProjectRules(string projectName, string typeName)
    {
        return $$"""
            using LunaBuild.Core;
            public sealed class {{typeName}} : ProjectRules
            {
                public {{typeName}}() : base("{{projectName}}") {}
            }
            """;
    }

    private static string HeaderOnlyTarget(string name, params string[] dependencies)
    {
        var dependencyLine = dependencies.Length == 0
            ? string.Empty
            : $"DependsOn({string.Join(", ", dependencies.Select(dependency => "\"" + dependency + "\""))});";
        return $$"""
            using LunaBuild.Core;
            public sealed class {{name}}Rules : TargetRules
            {
                public {{name}}Rules() : base("{{name}}", ".", "{{name}}.Target.cs")
                {
                    Kind = BuildTargetKind.HeaderOnly;
                    {{dependencyLine}}
                }
            }
            """;
    }

    private static string NativeTarget(string name, BuildTargetKind kind, params string[] dependencies)
    {
        var dependencyLine = dependencies.Length == 0
            ? string.Empty
            : $"DependsOn({string.Join(", ", dependencies.Select(dependency => "\"" + dependency + "\""))});";
        var source = name == "App" ? "app.cpp" : "core.cpp";
        return $$"""
            using LunaBuild.Core;
            public sealed class {{name}}Rules : TargetRules
            {
                public {{name}}Rules() : base("{{name}}", ".", "{{name}}.Target.cs")
                {
                    Kind = BuildTargetKind.{{kind}};
                    Sources("{{source}}");
                    {{dependencyLine}}
                }
            }
            """;
    }

    private static void Write(string root, string relativePath, string contents)
    {
        var path = Path.Combine(root, relativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, contents);
    }

    private static string CSharp(string value)
    {
        return value.Replace("\\", "\\\\", StringComparison.Ordinal).Replace("\"", "\\\"", StringComparison.Ordinal);
    }

    private static void True(bool condition, string message)
    {
        if(!condition)
        {
            throw new InvalidOperationException("Assertion failed: " + message);
        }
    }

    private static void Equal<T>(T expected, T actual, string message)
    {
        if(!EqualityComparer<T>.Default.Equals(expected, actual))
        {
            throw new InvalidOperationException($"Assertion failed: {message}. Expected `{expected}`, got `{actual}`.");
        }
    }

    private static void SequenceEqual<T>(IEnumerable<T> expected, IEnumerable<T> actual, string message)
    {
        var expectedArray = expected.ToArray();
        var actualArray = actual.ToArray();
        if(!expectedArray.SequenceEqual(actualArray))
        {
            throw new InvalidOperationException(
                $"Assertion failed: {message}. Expected `[{string.Join(", ", expectedArray)}]`, got `[{string.Join(", ", actualArray)}]`.");
        }
    }

    private static void Throws<T>(Action action, string messageFragment, string message)
        where T : Exception
    {
        try
        {
            action();
        }
        catch(T exception)
        {
            True(exception.Message.Contains(messageFragment, StringComparison.OrdinalIgnoreCase),
                $"{message}: exception did not contain `{messageFragment}`: {exception.Message}");
            return;
        }
        throw new InvalidOperationException($"Assertion failed: {message}. Expected {typeof(T).Name}.");
    }

    private sealed class TestScope : IDisposable
    {
        private readonly string _root = Path.Combine(Path.GetTempPath(), "LunaBuild.Core.Tests", Guid.NewGuid().ToString("N"));

        public string Project(string name)
        {
            var path = Path.Combine(_root, name);
            Directory.CreateDirectory(path);
            return path;
        }

        public void Dispose()
        {
            try
            {
                if(Directory.Exists(_root))
                {
                    Directory.Delete(_root, recursive: true);
                }
            }
            catch(IOException)
            {
                // Rules assemblies may remain mapped until process exit on some platforms.
            }
            catch(UnauthorizedAccessException)
            {
                // Best-effort cleanup of temporary test fixtures.
            }
        }
    }

    private static void ExamplesCategoryExcludedByDefaultAndFilterable()
    {
        using var scope = new TestScope();
        var root = scope.Project("ExamplesCategory");
        Write(root, "engine.cpp", "int engine() { return 0; }\n");
        Write(root, "demo.cpp", "int main() { return 0; }\n");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with { Mode = BuildMode.Debug, Platform = BuildPlatform.Windows, Architecture = "x64" };
        var engine = new CategorizedTargetRules("EngineLib", "engine.cpp", BuildTargetCategory.Engine).ToDefinition(workspace, options);
        var example = new CategorizedTargetRules("DemoApp", "demo.cpp", BuildTargetCategory.Examples).ToDefinition(workspace, options);
        var targets = new[] { engine, example };

        var defaultGraph = new CppTargetGraphGenerator().GenerateAll(workspace, options, targets);
        True(defaultGraph.Nodes.Any(node => node.Id == BuildGraphIds.Target("EngineLib")), "engine included by default");
        True(defaultGraph.Nodes.All(node => node.Id != BuildGraphIds.Target("DemoApp")), "example excluded by default");

        var examplesOnly = new HashSet<BuildTargetCategory> { BuildTargetCategory.Examples };
        var examplesGraph = new CppTargetGraphGenerator().GenerateAll(workspace, options, targets, examplesOnly);
        True(examplesGraph.Nodes.Any(node => node.Id == BuildGraphIds.Target("DemoApp")), "example included with category filter");
        True(examplesGraph.Nodes.All(node => node.Id != BuildGraphIds.Target("EngineLib")), "engine excluded with Examples filter");
    }

    private static void TargetTagsNormalizeAndResetAcrossEvaluations()
    {
        using var scope = new TestScope();
        var root = scope.Project("TargetTags");
        Write(root, "test.cpp", "int main() { return 0; }\n");
        var workspace = new BuildWorkspace(root);
        var rule = new TaggedTestTargetRules();
        var debug = rule.ToDefinition(workspace, BuildOptions.HostDefault() with { Mode = BuildMode.Debug, Platform = BuildPlatform.Windows, Architecture = "x64" });
        var release = rule.ToDefinition(workspace, BuildOptions.HostDefault() with { Mode = BuildMode.Release, Platform = BuildPlatform.Windows, Architecture = "x64" });
        Equal(string.Join(",", debug.Tags), "debug-only,GPU,window", "debug tags normalized and deduplicated");
        Equal(string.Join(",", release.Tags), "GPU,window", "configured tags reset between evaluations");

        var inspectGraph = new BuildGraphGenerator().GenerateTargetInspectionGraph(workspace, debug.Options, new[] { debug });
        var node = inspectGraph.Nodes.Single(n => n.Id == BuildGraphIds.Target(debug.QualifiedName));
        var command = node.Command ?? string.Empty;
        True(command.Contains("tag=GPU", StringComparison.Ordinal), "inspect emits GPU tag");
        True(command.Contains("tag=window", StringComparison.Ordinal), "inspect emits window tag");
    }

    private static void GenerateTargetsBuildsSelectedSubsetInSingleGraph()
    {
        using var scope = new TestScope();
        var root = scope.Project("GenerateTargetsSubset");
        Write(root, "a.cpp", "int main() { return 0; }\n");
        Write(root, "b.cpp", "int main() { return 0; }\n");
        Write(root, "c.cpp", "int main() { return 0; }\n");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with { Mode = BuildMode.Debug, Platform = BuildPlatform.Windows, Architecture = "x64" };
        var a = new TestExeTargetRules("TestA", "a.cpp", "unit").ToDefinition(workspace, options);
        var b = new TestExeTargetRules("TestB", "b.cpp", "integration").ToDefinition(workspace, options);
        var c = new TestExeTargetRules("TestC", "c.cpp", "unit").ToDefinition(workspace, options);

        var graph = new CppTargetGraphGenerator().GenerateTargets(workspace, options, new[] { a, b, c }, new[] { "TestA", "TestC", "TestA" });
        var allNode = graph.Nodes.Single(node => node.Id == BuildGraphIds.AllTargets);
        Equal(allNode.Dependencies.Count, 2, "duplicate target names deduplicated");
        True(graph.Nodes.Any(node => node.Id == BuildGraphIds.Target("TestA")), "TestA included");
        True(graph.Nodes.Any(node => node.Id == BuildGraphIds.Target("TestC")), "TestC included");
        True(graph.Nodes.All(node => node.Id != BuildGraphIds.Target("TestB")), "TestB excluded");
    }

    private static void TestTargetSelectorFiltersByCategoryKindAndTags()
    {
        using var scope = new TestScope();
        var root = scope.Project("TestSelector");
        Write(root, "engine.cpp", "int engine() { return 0; }\n");
        Write(root, "helper.cpp", "int helper() { return 0; }\n");
        Write(root, "unit.cpp", "int main() { return 0; }\n");
        Write(root, "gpu.cpp", "int main() { return 0; }\n");
        Write(root, "demo.cpp", "int main() { return 0; }\n");
        var workspace = new BuildWorkspace(root);
        var options = BuildOptions.HostDefault() with { Mode = BuildMode.Debug, Platform = BuildPlatform.Windows, Architecture = "x64" };
        var engine = new CategorizedTargetRules("EngineLib", "engine.cpp", BuildTargetCategory.Engine).ToDefinition(workspace, options);
        var helper = new CategorizedTargetRules("TestHelperLib", "helper.cpp", BuildTargetCategory.Tests).ToDefinition(workspace, options);
        var unit = new TestExeTargetRules("UnitTest", "unit.cpp", "unit").ToDefinition(workspace, options);
        var gpu = new TestExeTargetRules("GpuTest", "gpu.cpp", "unit", "gpu").ToDefinition(workspace, options);
        var demo = new CategorizedTargetRules("DemoApp", "demo.cpp", BuildTargetCategory.Examples).ToDefinition(workspace, options);
        var all = new[] { engine, helper, unit, gpu, demo };

        var defaultSelected = TestTargetSelector.Select(all, Array.Empty<string>(), Array.Empty<string>(), Array.Empty<string>());
        Equal(string.Join(",", defaultSelected.Select(t => t.Name)), "GpuTest,UnitTest", "default selects only Tests executables");

        var filtered = TestTargetSelector.Select(all, Array.Empty<string>(), new[] { "unit" }, new[] { "GPU" });
        Equal(string.Join(",", filtered.Select(t => t.Name)), "UnitTest", "include and exclude tags applied case-insensitively");

        var explicitTargets = TestTargetSelector.Select(all, new[] { "UnitTest", "GpuTest" }, Array.Empty<string>(), Array.Empty<string>());
        Equal(string.Join(",", explicitTargets.Select(t => t.Name)), "GpuTest,UnitTest", "explicit targets sorted deterministically");
    }

    private static void JUnitReportMergerMergesXmlAndSynthesizesCrashAndTimeout()
    {
        using var scope = new TestScope();
        var root = scope.Project("JUnitMerge");
        var xmlPath = Path.Combine(root, "self.xml");
        File.WriteAllText(xmlPath, """
            <?xml version="1.0" encoding="UTF-8"?>
            <testsuites name="Self" tests="2" failures="0" errors="0" skipped="1" time="0.250000">
              <testsuite name="Self" tests="2" failures="0" errors="0" skipped="1" time="0.250000">
                <testcase classname="Math" name="Add" time="0.100000" />
                <testcase classname="Math" name="SkipMe" time="0.150000"><skipped message="n/a" /></testcase>
              </testsuite>
            </testsuites>
            """);

        var crashedXmlPath = Path.Combine(root, "crashed.xml");
        File.WriteAllText(crashedXmlPath, """
            <?xml version="1.0" encoding="UTF-8"?>
            <testsuites name="Partial" tests="1" failures="0" errors="0" skipped="0" time="0.050000">
              <testsuite name="Partial" tests="1" failures="0" errors="0" skipped="0" time="0.050000">
                <testcase classname="Part" name="Ok" time="0.050000" />
              </testsuite>
            </testsuites>
            """);

        var results = new[]
        {
            new TargetTestExecutionResult("Self", "self.exe", true, false, 0, TimeSpan.FromMilliseconds(250), "", "", xmlPath),
            new TargetTestExecutionResult("LegacyPass", "legacy.exe", true, false, 0, TimeSpan.FromMilliseconds(100), "ok", "", null),
            new TargetTestExecutionResult("TimedOut", "hang.exe", false, true, -1, TimeSpan.FromSeconds(5), "", "stuck", null),
            new TargetTestExecutionResult("Crashed", "crash.exe", false, false, unchecked((int)0xC0000005), TimeSpan.FromMilliseconds(50), "", "boom", crashedXmlPath),
        };

        var merged = JUnitReportMerger.Merge(results);
        var mergedRoot = merged.Root ?? throw new InvalidOperationException("Missing root element.");
        Equal(mergedRoot.Attribute("tests")?.Value, "6", "total testcases across imported and synthetic suites");
        Equal(mergedRoot.Attribute("skipped")?.Value, "1", "skipped preserved");
        Equal(mergedRoot.Attribute("errors")?.Value, "2", "timeout and post-xml crash recorded as errors");
        Equal(mergedRoot.Attribute("failures")?.Value, "0", "failures count matches");
    }

    private sealed class TestExeTargetRules : TargetRules
    {
        public TestExeTargetRules(string name, string source, params string[] tags)
            : base(name, ".", name + ".Target.cs")
        {
            Category = BuildTargetCategory.Tests;
            Kind = BuildTargetKind.Executable;
            Sources(source);
            if(tags.Length > 0)
            {
                Tags(tags);
            }
        }
    }

    private sealed class CategorizedTargetRules : TargetRules
    {
        public CategorizedTargetRules(string name, string source, BuildTargetCategory category)
            : base(name, ".", name + ".Target.cs")
        {
            Category = category;
            Kind = category == BuildTargetCategory.Examples ? BuildTargetKind.Executable : BuildTargetKind.StaticLibrary;
            Sources(source);
        }
    }

    private sealed class TaggedTestTargetRules : TargetRules
    {
        public TaggedTestTargetRules()
            : base("TaggedTest", ".", "TaggedTest.Target.cs")
        {
            Category = BuildTargetCategory.Tests;
            Kind = BuildTargetKind.Executable;
            Sources("test.cpp");
            Tags("GPU", " window ", "gpu");
        }

        protected override void Configure(BuildWorkspace workspace, BuildOptions options)
        {
            if(options.Mode == BuildMode.Debug)
            {
                Tags("debug-only");
            }
        }
    }

    private sealed class ApplicationTargetRules : TargetRules
    {
        public ApplicationTargetRules(bool? enableMsvcUtf8 = null)
            : base("App", ".", "App.Target.cs")
        {
            Kind = BuildTargetKind.Application;
            Sources("app.cpp");
            if(enableMsvcUtf8.HasValue)
            {
                MsvcUtf8(enableMsvcUtf8.Value);
            }
        }
    }

    private sealed class NativeGraphTargetRules : TargetRules
    {
        public NativeGraphTargetRules(
            string name,
            string source,
            BuildTargetKind kind,
            IReadOnlyList<string>? dependencies = null)
            : base(name, ".", name + ".Target.cs")
        {
            Kind = kind;
            Sources(source);
            if(dependencies is not null)
            {
                DependsOn(dependencies.ToArray());
            }
        }
    }

    private sealed class TestFileActionExecutor : KnownActionExecutor
    {
        private readonly Action<string>? _onStarted;
        private readonly Action<string>? _onFinished;
        private readonly Action<IReadOnlyList<MakeActionContext>>? _onInitialize;

        public TestFileActionExecutor(
            Action<string>? onStarted = null,
            Action<string>? onFinished = null,
            Action<IReadOnlyList<MakeActionContext>>? onInitialize = null)
            : base("test.file")
        {
            _onStarted = onStarted;
            _onFinished = onFinished;
            _onInitialize = onInitialize;
        }

        public override Task InitializeAsync(IReadOnlyList<MakeActionContext> actions, CancellationToken cancellationToken)
        {
            _onInitialize?.Invoke(actions);
            return Task.CompletedTask;
        }

        public override string GetDescription(MakeActionContext context)
        {
            return RequiredPayloadValue(context.ActionPayload, "description");
        }

        public override async Task ExecuteAsync(MakeActionContext context, CancellationToken cancellationToken)
        {
            var description = RequiredPayloadValue(context.ActionPayload, "description");
            var delay = int.Parse(RequiredPayloadValue(context.ActionPayload, "delay"));
            var output = context.Workspace.ResolveRepositoryPath(RequiredPayloadValue(context.ActionPayload, "output"));
            _onStarted?.Invoke(description);
            await Task.Delay(delay, cancellationToken);
            Directory.CreateDirectory(Path.GetDirectoryName(output)!);
            await File.WriteAllTextAsync(output, "generated", cancellationToken);
            _onFinished?.Invoke(description);
        }

        private static string RequiredPayloadValue(string payload, string name)
        {
            var prefix = name + "=";
            foreach(var line in payload.Split('\n'))
            {
                if(line.StartsWith(prefix, StringComparison.Ordinal))
                {
                    return line[prefix.Length..];
                }
            }
            throw new InvalidOperationException($"Missing test action payload value: {name}");
        }
    }
}
