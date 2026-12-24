using System.Diagnostics;
using System.IO.Compression;
using System.Text;
using System.Xml.Linq;
using LunaBuild.Core;
using LunaBuild.Core.MakeSystem;

namespace LunaBuild.Cli;

public static class LunaBuildCli
{
    public static int Run(string[] args)
    {
        try
        {
            if(args.Length == 0 || IsHelp(args[0]))
            {
                PrintUsage();
                return 0;
            }

            var command = args[0];
            var commandArguments = args.Skip(1).ToArray();
            var runArguments = Array.Empty<string>();
            if(string.Equals(command, "run", StringComparison.OrdinalIgnoreCase))
            {
                (commandArguments, runArguments) = SplitRunArguments(commandArguments);
                commandArguments = NormalizeRunTargetArgument(commandArguments);
            }
            else if(string.Equals(command, "test", StringComparison.OrdinalIgnoreCase))
            {
                (commandArguments, runArguments) = SplitRunArguments(commandArguments);
                commandArguments = NormalizeTestTargetArguments(commandArguments);
            }
            else if(string.Equals(command, "package", StringComparison.OrdinalIgnoreCase))
            {
                commandArguments = NormalizeRunTargetArgument(commandArguments);
            }
            var options = CommandLineOptions.Parse(commandArguments);
            if(!string.Equals(command, "test", StringComparison.OrdinalIgnoreCase))
            {
                options.ValidateNonTestCommand(command);
            }
            return command switch
            {
                "inspect" => Inspect(options),
                "generate" => Generate(options),
                "build" => Build(options),
                "clean" => Clean(options),
                "install" => Install(options),
                "run" => RunTarget(options, runArguments),
                "test" => Test(options, runArguments),
                "package" => Package(options),
                _ => UnknownCommand(command),
            };
        }
        catch(Exception ex)
        {
            Console.Error.WriteLine($"lunabuild: {ex.Message}");
            return 1;
        }
    }

    private static int Inspect(CommandLineOptions options)
    {
        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var buildOptions = context.BuildOptions;
        var targets = context.Targets;

        Console.WriteLine($"Workspace: {workspace.RootDirectory}");
        Console.WriteLine($"Mode: {buildOptions.Mode}, Platform: {buildOptions.Platform}, Arch: {buildOptions.Architecture}, RHI: {buildOptions.RhiApi}");
        Console.WriteLine($"Options: shared={buildOptions.Shared}");
        if(buildOptions.Properties.Values.Count > 0)
        {
            Console.WriteLine("Project properties:");
            foreach(var property in buildOptions.Properties.Values)
            {
                Console.WriteLine($"  {property.Name}={DisplayBuildPropertyValue(property)}");
            }
        }
        Console.WriteLine("Projects:");
        foreach(var project in context.Session.Projects)
        {
            Console.WriteLine($"  {project.Name}: source={project.RootDirectory}, build={project.BuildDirectory}, configuration={project.ConfigurationId}");
        }
        Console.WriteLine($"Targets: {targets.Count}");

        foreach(var target in targets)
        {
            var deps = target.Dependencies.Count == 0
                ? "-"
                : string.Join(", ", target.Dependencies);
            var tags = target.Tags.Count == 0
                ? string.Empty
                : $" ({string.Join(", ", target.Tags)})";
            Console.WriteLine($"  {target.QualifiedName} [{target.Category}]{tags} -> {deps}");
        }
        return 0;
    }

    private static int Generate(CommandLineOptions options)
    {
        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var buildOptions = context.BuildOptions;
        var targets = context.Targets;
        var format = ResolveOutputFormat(options);
        var categoryFilter = TargetCategoryFilter(options);
        var graphCategoryFilter = categoryFilter ??
            (IsIdeOutputFormat(format) && string.IsNullOrWhiteSpace(options.TargetName)
                ? AllTargetCategories()
                : null);
        var effectiveAllTargets = options.AllTargets || categoryFilter is not null || (IsIdeOutputFormat(format) && string.IsNullOrWhiteSpace(options.TargetName));
        var graph = GenerateGraph(
            workspace,
            buildOptions,
            targets,
            options.TargetName,
            effectiveAllTargets,
            graphCategoryFilter);
        var outputTargets = SelectTargetsForOutput(
            targets,
            buildOptions,
            options.TargetName,
            effectiveAllTargets,
            categoryFilter,
            includeAllDiscoveredWhenUnfiltered: IsIdeOutputFormat(format) && categoryFilter is null && string.IsNullOrWhiteSpace(options.TargetName));
        var outputPath = ResolveOutputPath(workspace, options, format);

        WriteOutput(workspace, buildOptions, graph, outputTargets, outputPath, format, options);
        Console.WriteLine($"Generated {FormatName(format)}: {Path.GetFullPath(outputPath)}");
        Console.WriteLine($"Nodes: {graph.Nodes.Count}, Targets: {graph.Targets.Count}");
        return 0;
    }

    private static int Build(CommandLineOptions options)
    {
        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var buildOptions = context.BuildOptions;
        var targets = context.Targets;
        var categoryFilter = TargetCategoryFilter(options);
        var graph = GenerateGraph(workspace, buildOptions, targets, options.TargetName, options.AllTargets || categoryFilter is not null, categoryFilter);

        if(options.OutputPath is not null)
        {
            var format = ResolveOutputFormat(options);
            var outputPath = ResolveOutputPath(workspace, options, format);
            var outputTargets = SelectTargetsForOutput(targets, buildOptions, options.TargetName, options.AllTargets || categoryFilter is not null, categoryFilter);
            WriteOutput(workspace, buildOptions, graph, outputTargets, outputPath, format, options);
            Console.WriteLine($"Dumped build graph ({format.ToString().ToLowerInvariant()}): {Path.GetFullPath(outputPath)}");
        }

        try
        {
            var result = ExecuteBuild(workspace, graph, options.ForceRebuild);
            Console.WriteLine(result.UpToDate
                ? $"Up to date. Nodes: {result.NodesVisited}"
                : $"Build finished. Nodes: {result.NodesVisited}, Actions: {result.ActionsExecuted}");
            return 0;
        }
        catch(MissingMakeActionExecutorException ex)
        {
            Console.Error.WriteLine(ex.Message);
            Console.Error.WriteLine("C# MakeSystem backend is wired, but the C++ action executors are not implemented yet.");
            return 2;
        }
    }

    private static int RunTarget(CommandLineOptions options, IReadOnlyList<string> arguments)
    {
        if(string.IsNullOrWhiteSpace(options.TargetName))
        {
            throw new ArgumentException("run requires --target <name> or a target name.");
        }
        if(options.AllTargets)
        {
            throw new ArgumentException("run cannot be combined with --all.");
        }
        if(options.TargetCategories.Count > 0)
        {
            throw new ArgumentException("run cannot be combined with --category.");
        }

        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var target = ResolveSelectedTarget(context.Targets, options.TargetName)
            ?? throw new ArgumentException($"Unknown target: {options.TargetName}");
        if(!(target.Kind.ProducesNativeExecutable() || target.Kind == BuildTargetKind.DotNetProject))
        {
            throw new ArgumentException($"Target `{target.Name}` is {target.Kind} and cannot be run.");
        }

        var graph = GenerateGraph(workspace, target.Options, context.Targets, target.QualifiedName, allTargets: false);
        var result = ExecuteBuild(workspace, graph, options.ForceRebuild);
        Console.WriteLine(result.UpToDate
            ? $"Up to date. Nodes: {result.NodesVisited}"
            : $"Build finished. Nodes: {result.NodesVisited}, Actions: {result.ActionsExecuted}");

        if(target.Kind == BuildTargetKind.Application)
        {
            if(target.Options.Platform == BuildPlatform.MacOS)
            {
                var package = PackageMacOS(workspace, target.Options, graph, target, outputPath: null);
                Console.WriteLine($"Running {target.QualifiedName}: {package.AppPath}");
                return RunMacOSApplication(package.AppPath, arguments);
            }
            if(target.Options.Platform == BuildPlatform.IOS)
            {
                if(BuildOutputLayout.AppleSdkName(target.Options) != "iphonesimulator")
                {
                    throw new InvalidOperationException(
                        "Running an iOS Application target requires --apple-sdk iphonesimulator and a booted Simulator. " +
                        "Use `package` for device builds.");
                }
                var package = PackageIOS(workspace, target.Options, graph, target, outputPath: null);
                Console.WriteLine($"Running {target.QualifiedName}: {package.AppPath}");
                return RunIOSSimulatorApplication(package.AppPath, arguments);
            }
            if(target.Options.Platform == BuildPlatform.Android)
            {
                throw new InvalidOperationException(
                    "Running Android Application targets is not implemented yet. Use `package` and install the generated APK with adb.");
            }
        }

        var executable = BuildGraphQueries.FindRunnableOutput(workspace, graph, target.QualifiedName)
            ?? throw new InvalidOperationException($"Target `{target.QualifiedName}` did not produce a runnable output.");
        if(!File.Exists(executable))
        {
            throw new FileNotFoundException($"Runnable output is missing after build: {executable}", executable);
        }

        Console.WriteLine($"Running {target.Name}: {executable}");
        return RunProcess(executable, arguments);
    }

    private static int Test(CommandLineOptions options, IReadOnlyList<string> extraArguments)
    {
        if(options.AllTargets)
        {
            throw new ArgumentException("test cannot be combined with --all.");
        }
        if(options.TargetCategories.Count > 0)
        {
            throw new ArgumentException("test cannot be combined with --category.");
        }

        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var selectedTargets = TestTargetSelector.Select(
            context.Targets,
            options.TargetNames,
            options.IncludeTags,
            options.ExcludeTags);

        if(selectedTargets.Count == 0)
        {
            Console.WriteLine("No matching test targets found.");
            return 0;
        }

        if(options.ListOnly)
        {
            foreach(var target in selectedTargets)
            {
                var tags = target.Tags.Count == 0
                    ? string.Empty
                    : $" ({string.Join(", ", target.Tags)})";
                Console.WriteLine($"{target.QualifiedName}{tags}");
            }
            return 0;
        }

        var targetNames = selectedTargets.Select(target => target.QualifiedName).ToArray();
        var graph = new CppTargetGraphGenerator().GenerateTargets(workspace, context.BuildOptions, context.Targets, targetNames);
        if(!options.NoBuild)
        {
            var buildResult = ExecuteBuild(workspace, graph, options.ForceRebuild);
            Console.WriteLine(buildResult.UpToDate
                ? $"Build up to date. Nodes: {buildResult.NodesVisited}"
                : $"Build finished. Nodes: {buildResult.NodesVisited}, Actions: {buildResult.ActionsExecuted}");
        }

        var junitOutputPath = options.JUnitOutputPath ?? options.OutputPath;
        var tempJUnitDirectory = junitOutputPath is null
            ? null
            : Path.Combine(Path.GetTempPath(), "LunaBuildTestReports_" + Guid.NewGuid().ToString("N"));
        if(tempJUnitDirectory is not null)
        {
            Directory.CreateDirectory(tempJUnitDirectory);
        }

        var results = new TargetTestExecutionResult[selectedTargets.Count];
        var executed = new bool[selectedTargets.Count];
        var hasCustomReporter = extraArguments.Any(arg =>
            string.Equals(arg, "--reporter", StringComparison.OrdinalIgnoreCase) ||
            arg.StartsWith("--reporter=", StringComparison.OrdinalIgnoreCase));
        var outputLock = new object();
        var failedFlag = 0;

        try
        {
            using var semaphore = new SemaphoreSlim(options.Jobs, options.Jobs);
            var tasks = new List<Task>(selectedTargets.Count);
            var totalStopwatch = Stopwatch.StartNew();

            for(var i = 0; i < selectedTargets.Count; ++i)
            {
                var index = i;
                var target = selectedTargets[i];
                tasks.Add(Task.Run(async () =>
                {
                    await semaphore.WaitAsync().ConfigureAwait(false);
                    try
                    {
                        if(options.FailFast && Volatile.Read(ref failedFlag) != 0)
                        {
                            return;
                        }

                        var executable = BuildGraphQueries.FindRunnableOutput(workspace, graph, target.QualifiedName)
                            ?? throw new InvalidOperationException($"Target `{target.QualifiedName}` did not produce a runnable output.");
                        if(!File.Exists(executable))
                        {
                            throw new FileNotFoundException($"Runnable output is missing for test target `{target.QualifiedName}`: {executable}", executable);
                        }

                        var args = new List<string>();
                        if(!string.IsNullOrWhiteSpace(options.TestFilter))
                        {
                            args.Add("--filter");
                            args.Add(options.TestFilter);
                        }
                        string? tempXmlPath = null;
                        if(tempJUnitDirectory is not null && !hasCustomReporter)
                        {
                            var safeName = string.Concat(target.QualifiedName.Select(ch => Path.GetInvalidFileNameChars().Contains(ch) ? '_' : ch));
                            tempXmlPath = Path.Combine(tempJUnitDirectory, $"{safeName}.xml");
                            args.Add("--reporter");
                            args.Add("junit");
                            args.Add("--report-file");
                            args.Add(tempXmlPath);
                        }
                        args.AddRange(extraArguments);

                        var result = await RunTestProcessAsync(target.QualifiedName, executable, args, options.TimeoutSeconds, tempXmlPath).ConfigureAwait(false);
                        results[index] = result;
                        executed[index] = true;
                        if(!result.Passed || result.TimedOut)
                        {
                            Interlocked.Exchange(ref failedFlag, 1);
                        }

                        lock(outputLock)
                        {
                            var status = TestExitClassifier.DescribeStatus(result.ExitCode, result.TimedOut);
                            Console.WriteLine($"[{status}] {result.TargetName} ({result.Duration.TotalSeconds:F2}s)");
                            if(!result.Passed || result.TimedOut || options.Verbose)
                            {
                                if(!string.IsNullOrWhiteSpace(result.Stdout))
                                {
                                    Console.WriteLine(result.Stdout.TrimEnd());
                                }
                                if(!string.IsNullOrWhiteSpace(result.Stderr))
                                {
                                    Console.Error.WriteLine(result.Stderr.TrimEnd());
                                }
                            }
                        }
                    }
                    finally
                    {
                        semaphore.Release();
                    }
                }));
            }

            Task.WhenAll(tasks).GetAwaiter().GetResult();
            totalStopwatch.Stop();

            var completedResults = new List<TargetTestExecutionResult>();
            for(var i = 0; i < selectedTargets.Count; ++i)
            {
                if(executed[i])
                {
                    completedResults.Add(results[i]);
                }
            }

            var passedCount = completedResults.Count(r => r.Passed && !r.TimedOut);
            var failedCount = completedResults.Count - passedCount;
            var skippedTargets = selectedTargets.Count - completedResults.Count;
            Console.WriteLine($"Test summary: {completedResults.Count} ran, {passedCount} passed, {failedCount} failed, {skippedTargets} not run ({totalStopwatch.Elapsed.TotalSeconds:F2}s).");

            if(junitOutputPath is not null)
            {
                JUnitReportMerger.Write(completedResults, junitOutputPath);
                Console.WriteLine($"JUnit report written: {Path.GetFullPath(junitOutputPath)}");
            }

            return failedCount == 0 ? 0 : 1;
        }
        finally
        {
            if(tempJUnitDirectory is not null && Directory.Exists(tempJUnitDirectory))
            {
                try
                {
                    Directory.Delete(tempJUnitDirectory, recursive: true);
                }
                catch
                {
                    // Best-effort cleanup for temporary JUnit reports.
                }
            }
        }
    }

    private static async Task<TargetTestExecutionResult> RunTestProcessAsync(
        string targetName,
        string executable,
        IReadOnlyList<string> arguments,
        int timeoutSeconds,
        string? junitXmlPath)
    {
        using var process = new Process();
        process.StartInfo = new ProcessStartInfo
        {
            FileName = executable,
            WorkingDirectory = Path.GetDirectoryName(executable) ?? Environment.CurrentDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
        };
        foreach(var argument in arguments)
        {
            process.StartInfo.ArgumentList.Add(argument);
        }

        var stopwatch = Stopwatch.StartNew();
        process.Start();
        var stdoutTask = process.StandardOutput.ReadToEndAsync();
        var stderrTask = process.StandardError.ReadToEndAsync();

        var timedOut = false;
        using var cts = timeoutSeconds > 0
            ? new CancellationTokenSource(TimeSpan.FromSeconds(timeoutSeconds))
            : new CancellationTokenSource();
        try
        {
            await process.WaitForExitAsync(cts.Token).ConfigureAwait(false);
        }
        catch(OperationCanceledException)
        {
            timedOut = true;
            TryKill(process);
            try
            {
                await process.WaitForExitAsync().ConfigureAwait(false);
            }
            catch
            {
                // Ignore race where process already exited.
            }
        }

        var stdout = await stdoutTask.ConfigureAwait(false);
        var stderr = await stderrTask.ConfigureAwait(false);
        stopwatch.Stop();
        var exitCode = timedOut ? -1 : process.ExitCode;
        var passed = !timedOut && exitCode == 0;
        return new TargetTestExecutionResult(
            targetName,
            executable,
            passed,
            timedOut,
            exitCode,
            stopwatch.Elapsed,
            stdout,
            stderr,
            junitXmlPath);
    }

    private static int Clean(CommandLineOptions options)
    {
        var workspace = BuildWorkspace.Discover(options.RootDirectory);
        if(options.FullClean)
        {
            if(Directory.Exists(workspace.BuildDirectory))
            {
                Directory.Delete(workspace.BuildDirectory, recursive: true);
            }
            Console.WriteLine($"Removed LunaBuild directory: {workspace.BuildDirectory}");
            return 0;
        }

        var context = CreateBuildContext(options, workspace);
        var buildOptions = context.BuildOptions;
        var targets = context.Targets;
        var categoryFilter = TargetCategoryFilter(options);
        var graph = GenerateGraph(workspace, buildOptions, targets, options.TargetName, options.AllTargets || categoryFilter is not null, categoryFilter);
        var makeSystem = new MakeSystemBackend(Array.Empty<IMakeActionExecutor>());
        var result = makeSystem.Clean(workspace, graph);
        Console.WriteLine($"Clean finished. Nodes: {result.NodesVisited}, Files: {result.FilesDeleted}, Cache records: {result.CacheRecordsRemoved}");
        return 0;
    }

    private static int Package(CommandLineOptions options)
    {
        if(string.IsNullOrWhiteSpace(options.TargetName))
        {
            throw new ArgumentException("package requires --target <name> or a target name.");
        }
        if(options.AllTargets)
        {
            throw new ArgumentException("package cannot be combined with --all.");
        }
        if(options.TargetCategories.Count > 0)
        {
            throw new ArgumentException("package cannot be combined with --category.");
        }

        var context = CreateBuildContext(options);
        var target = ResolveSelectedTarget(context.Targets, options.TargetName)
            ?? throw new ArgumentException($"Unknown target: {options.TargetName}");
        if(target.Options.Platform is not (BuildPlatform.Android or BuildPlatform.IOS or BuildPlatform.MacOS))
        {
            throw new ArgumentException(
                $"Target `{target.QualifiedName}` is configured for {target.Options.Platform}; package currently supports Android, IOS and MacOS targets.");
        }
        if(target.Kind != BuildTargetKind.Application)
        {
            throw new ArgumentException($"Target `{target.QualifiedName}` is {target.Kind} and cannot be packaged as an application. Use BuildTargetKind.Application for app targets.");
        }

        var graph = GenerateGraph(context.Workspace, target.Options, context.Targets, target.QualifiedName, allTargets: false);
        var result = ExecuteBuild(context.Workspace, graph, options.ForceRebuild);
        Console.WriteLine(result.UpToDate
            ? $"Up to date. Nodes: {result.NodesVisited}"
            : $"Build finished. Nodes: {result.NodesVisited}, Actions: {result.ActionsExecuted}");

        if(target.Options.Platform == BuildPlatform.Android)
        {
            var packageResult = PackageAndroid(context.Workspace, target.Options, graph, target, options.OutputPath);
            Console.WriteLine($"Android package finished. Native libraries: {packageResult.NativeLibrariesCopied}, APK: {packageResult.ApkPath}");
            return 0;
        }
        if(target.Options.Platform == BuildPlatform.MacOS)
        {
            var packageResult = PackageMacOS(context.Workspace, target.Options, graph, target, options.OutputPath);
            Console.WriteLine($"macOS package finished. App: {packageResult.AppPath}, Signed: {packageResult.Signed}");
            return 0;
        }

        var iosPackageResult = PackageIOS(context.Workspace, target.Options, graph, target, options.OutputPath);
        Console.WriteLine($"iOS package finished. App: {iosPackageResult.AppPath}" +
            (iosPackageResult.IpaPath is null ? string.Empty : $", IPA: {iosPackageResult.IpaPath}") +
            $", Signed: {iosPackageResult.Signed}");
        return 0;
    }

    private static int Install(CommandLineOptions options)
    {
        if(string.IsNullOrWhiteSpace(options.OutputPath))
        {
            throw new ArgumentException("install requires --output <dir>.");
        }

        var context = CreateBuildContext(options);
        var workspace = context.Workspace;
        var buildOptions = context.BuildOptions;
        var targets = context.Targets;
        var categoryFilter = TargetCategoryFilter(options);
        var effectiveAllTargets = options.AllTargets || categoryFilter is not null || string.IsNullOrWhiteSpace(options.TargetName);
        var graph = GenerateGraph(workspace, buildOptions, targets, options.TargetName, effectiveAllTargets, categoryFilter);
        var outputTargets = SelectTargetsForOutput(targets, buildOptions, options.TargetName, effectiveAllTargets, categoryFilter);
        var result = InstallWriter.Install(workspace, graph, outputTargets, options.OutputPath);
        Console.WriteLine($"Install finished. Files: {result.FilesCopied}, Output: {Path.GetFullPath(options.OutputPath)}");
        return 0;
    }

    private static IReadOnlyList<BuildTargetDefinition> SelectTargetsForOutput(
        IReadOnlyList<BuildTargetDefinition> targets,
        BuildOptions options,
        string? targetName,
        bool allTargets,
        IReadOnlySet<BuildTargetCategory>? categoryFilter,
        bool includeAllDiscoveredWhenUnfiltered = false)
    {
        IReadOnlyList<BuildTargetDefinition> roots;
        if(allTargets || string.IsNullOrWhiteSpace(targetName))
        {
            if(categoryFilter is { Count: > 0 })
            {
                roots = targets
                    .Where(target => target.IsHostProject)
                    .Where(target => categoryFilter.Contains(target.Category))
                    .ToArray();
            }
            else if(includeAllDiscoveredWhenUnfiltered)
            {
                roots = targets.Where(target => target.IsHostProject).ToArray();
            }
            else
            {
                roots = targets
                    .Where(target => target.IsHostProject)
                    .Where(target => BuildTargetCategoryPolicy.IsDefaultEnabled(target.Category))
                    .ToArray();
            }
        }
        else
        {
            roots = new[]
            {
                ResolveSelectedTarget(targets, targetName)
                    ?? throw new ArgumentException($"Unknown target: {targetName}"),
            };
        }

        var targetMap = targets.ToDictionary(target => target.QualifiedName, StringComparer.OrdinalIgnoreCase);
        var selected = new List<BuildTargetDefinition>();
        var visited = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach(var root in roots)
        {
            Visit(root.QualifiedName);
        }
        return selected.OrderBy(target => target.QualifiedName, StringComparer.OrdinalIgnoreCase).ToArray();

        void Visit(string name)
        {
            if(!visited.Add(name) || !targetMap.TryGetValue(name, out var target))
            {
                return;
            }
            foreach(var dependency in target.Dependencies.Order(StringComparer.OrdinalIgnoreCase))
            {
                Visit(dependency);
            }
            selected.Add(target);
        }
    }

    private static BuildGraph GenerateGraph(
        BuildWorkspace workspace,
        BuildOptions buildOptions,
        IReadOnlyList<BuildTargetDefinition> targets,
        string? targetName,
        bool allTargets,
        IReadOnlySet<BuildTargetCategory>? categoryFilter = null)
    {
        if(allTargets)
        {
            return new CppTargetGraphGenerator().GenerateAll(workspace, buildOptions, targets, categoryFilter);
        }
        if(!string.IsNullOrWhiteSpace(targetName))
        {
            return new CppTargetGraphGenerator().Generate(workspace, buildOptions, targets, targetName);
        }
        return new BuildGraphGenerator().GenerateTargetInspectionGraph(workspace, buildOptions, targets);
    }

    private static BuildContext CreateBuildContext(CommandLineOptions options, BuildWorkspace? existingWorkspace = null)
    {
        var workspace = existingWorkspace ?? BuildWorkspace.Discover(options.RootDirectory);
        var session = BuildSession.Create(workspace, options.ToBuildOptions);
        return new BuildContext(
            session.HostWorkspace,
            session.HostProject.PrimaryOptions,
            session.Targets,
            session.HostProject.Definition,
            session);
    }

    private static IReadOnlySet<BuildTargetCategory>? TargetCategoryFilter(CommandLineOptions options)
    {
        return options.TargetCategories.Count == 0
            ? null
            : options.TargetCategories.ToHashSet();
    }

    private static IReadOnlySet<BuildTargetCategory> AllTargetCategories()
    {
        return Enum.GetValues<BuildTargetCategory>().ToHashSet();
    }

    private static BuildTargetDefinition? ResolveSelectedTarget(
        IReadOnlyList<BuildTargetDefinition> targets,
        string? name)
    {
        if(string.IsNullOrWhiteSpace(name))
        {
            return null;
        }
        return name.Contains('.', StringComparison.Ordinal)
            ? targets.FirstOrDefault(target => target.QualifiedName.Equals(name, StringComparison.OrdinalIgnoreCase))
            : targets.FirstOrDefault(target => target.IsHostProject && target.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
    }

    private static BuildGraphOutputFormat ResolveOutputFormat(CommandLineOptions options)
    {
        if(options.OutputFormat is not null)
        {
            return options.OutputFormat.Value;
        }

        var extension = Path.GetExtension(options.OutputPath ?? string.Empty);
        if(extension.Equals(".json", StringComparison.OrdinalIgnoreCase))
        {
            return BuildGraphOutputFormat.Json;
        }
        if(extension.Equals(".xcodeproj", StringComparison.OrdinalIgnoreCase))
        {
            return BuildGraphOutputFormat.Xcode;
        }
        return BuildGraphOutputFormat.Rules;
    }

    private static string ResolveOutputPath(
        BuildWorkspace workspace,
        CommandLineOptions options,
        BuildGraphOutputFormat format)
    {
        if(options.OutputPath is not null)
        {
            return options.OutputPath;
        }

        return format switch
        {
            BuildGraphOutputFormat.Json => Path.Combine(workspace.BuildDirectory, "graph.json"),
            BuildGraphOutputFormat.Rules => Path.Combine(workspace.BuildDirectory, "graph.lunarules"),
            BuildGraphOutputFormat.CompileCommands => Path.Combine(workspace.BuildDirectory, "compile_commands.json"),
            BuildGraphOutputFormat.Vs2022 => Path.Combine(workspace.BuildDirectory, "VS2022"),
            BuildGraphOutputFormat.Vscode => Path.Combine(workspace.RootDirectory, ".vscode"),
            BuildGraphOutputFormat.Xcode => Path.Combine(workspace.BuildDirectory, "Xcode"),
            _ => throw new ArgumentOutOfRangeException(nameof(format), format, null),
        };
    }

    private static void WriteGraph(BuildGraph graph, string outputPath, BuildGraphOutputFormat format)
    {
        if(format == BuildGraphOutputFormat.Json)
        {
            BuildGraphWriter.WriteJson(graph, outputPath);
            return;
        }
        BuildRuleFileWriter.Write(graph, outputPath);
    }

    private static void WriteOutput(
        BuildWorkspace workspace,
        BuildOptions buildOptions,
        BuildGraph graph,
        IReadOnlyList<BuildTargetDefinition> targets,
        string outputPath,
        BuildGraphOutputFormat format,
        CommandLineOptions commandLineOptions)
    {
        if(format != BuildGraphOutputFormat.Vscode && commandLineOptions.VSCodeDebuggerTypes.Count > 0)
        {
            throw new ArgumentException("--vscode-debugger can only be used with --format vscode.");
        }

        switch(format)
        {
            case BuildGraphOutputFormat.Json:
            case BuildGraphOutputFormat.Rules:
                WriteGraph(graph, outputPath, format);
                break;
            case BuildGraphOutputFormat.CompileCommands:
                CompileCommandsWriter.Write(workspace, graph, outputPath);
                break;
            case BuildGraphOutputFormat.Vs2022:
                VisualStudioSolutionWriter.Write(workspace, buildOptions, graph, targets, outputPath);
                break;
            case BuildGraphOutputFormat.Vscode:
                VSCodeWorkspaceWriter.Write(workspace, buildOptions, graph, targets, outputPath, commandLineOptions.ToVSCodeLaunchOptions());
                break;
            case BuildGraphOutputFormat.Xcode:
                XcodeProjectWriter.Write(workspace, buildOptions, graph, targets, outputPath);
                break;
            default:
                throw new ArgumentOutOfRangeException(nameof(format), format, null);
        }
    }

    private static int UnknownCommand(string command)
    {
        Console.Error.WriteLine($"Unknown command: {command}");
        PrintUsage();
        return 1;
    }

    private static bool IsHelp(string value) => value is "-h" or "--help" or "help";

    private static bool IsIdeOutputFormat(BuildGraphOutputFormat format)
    {
        return format is BuildGraphOutputFormat.CompileCommands or BuildGraphOutputFormat.Vs2022 or BuildGraphOutputFormat.Vscode or BuildGraphOutputFormat.Xcode;
    }

    private static string FormatName(BuildGraphOutputFormat format)
    {
        return format switch
        {
            BuildGraphOutputFormat.CompileCommands => "compile_commands",
            BuildGraphOutputFormat.Vs2022 => "vs2022 project",
            BuildGraphOutputFormat.Vscode => "vscode workspace files",
            BuildGraphOutputFormat.Xcode => "xcode project",
            _ => $"build graph ({format.ToString().ToLowerInvariant()})",
        };
    }

    private static MakeSystemResult ExecuteBuild(BuildWorkspace workspace, BuildGraph graph, bool forceRebuild)
    {
        var makeSystem = new MakeSystemBackend(new IMakeActionExecutor[]
        {
            new CppActionExecutor(),
            new LunaMetaActionExecutor(),
            new CppslShaderActionExecutor(),
            new FileCopyActionExecutor(),
            new BinaryEmbedHeaderActionExecutor(),
            new DotNetBuildActionExecutor(),
            new AggregateActionExecutor(),
        });
        return makeSystem.BuildAsync(
            workspace,
            graph,
            options: new MakeSystemBuildOptions(forceRebuild)
            {
                Progress = Console.WriteLine,
            }).GetAwaiter().GetResult();
    }

    private static int RunProcess(string executable, IReadOnlyList<string> arguments)
    {
        using var process = new Process();
        process.StartInfo = new ProcessStartInfo
        {
            FileName = executable,
            WorkingDirectory = Path.GetDirectoryName(executable) ?? Environment.CurrentDirectory,
            UseShellExecute = false,
        };
        foreach(var argument in arguments)
        {
            process.StartInfo.ArgumentList.Add(argument);
        }

        process.Start();
        process.WaitForExit();
        return process.ExitCode;
    }

    private static int RunMacOSApplication(string appPath, IReadOnlyList<string> arguments)
    {
        var openArguments = new List<string> { "-W", "-n", appPath };
        if(arguments.Count > 0)
        {
            openArguments.Add("--args");
            openArguments.AddRange(arguments);
        }
        return RunProcess("/usr/bin/open", openArguments);
    }

    private static int RunIOSSimulatorApplication(string appPath, IReadOnlyList<string> arguments)
    {
        var infoPlistPath = Path.Combine(appPath, "Info.plist");
        var bundleIdentifier = ReadPlistString(infoPlistPath, "CFBundleIdentifier")
            ?? throw new InvalidOperationException($"Packaged iOS app does not contain CFBundleIdentifier: {infoPlistPath}");
        var install = RunProcessCapture("/usr/bin/xcrun", new[] { "simctl", "install", "booted", appPath });
        if(install.ExitCode != 0)
        {
            throw new InvalidOperationException(
                $"Failed to install `{bundleIdentifier}` on the booted iOS Simulator.{Environment.NewLine}{install.Output}");
        }

        var launchArguments = new List<string> { "simctl", "launch", "--console-pty", "booted", bundleIdentifier };
        launchArguments.AddRange(arguments);
        return RunProcess("/usr/bin/xcrun", launchArguments);
    }

    private static CliProcessResult RunProcessCapture(string executable, IReadOnlyList<string> arguments)
    {
        using var process = new Process();
        process.StartInfo = new ProcessStartInfo
        {
            FileName = executable,
            WorkingDirectory = Path.GetDirectoryName(executable) ?? Environment.CurrentDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
        };
        foreach(var argument in arguments)
        {
            process.StartInfo.ArgumentList.Add(argument);
        }

        process.Start();
        var output = process.StandardOutput.ReadToEnd();
        var error = process.StandardError.ReadToEnd();
        process.WaitForExit();
        return new CliProcessResult(process.ExitCode, output + error);
    }

    private static IOSPackageResult PackageIOS(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildGraph graph,
        BuildTargetDefinition target,
        string? outputPath)
    {
        if(!OperatingSystem.IsMacOS())
        {
            throw new PlatformNotSupportedException("iOS packaging requires a macOS host with Xcode command line tools.");
        }
        if(string.IsNullOrWhiteSpace(target.AppleInfoPlistFile))
        {
            throw new ArgumentException($"Target `{target.Name}` does not declare AppleInfoPlist(...).");
        }
        if(!File.Exists(target.AppleInfoPlistFile))
        {
            throw new FileNotFoundException($"iOS Info.plist was not found for target `{target.Name}`: {target.AppleInfoPlistFile}");
        }

        var executable = FindLinkedExecutable(workspace, graph, target.QualifiedName)
            ?? throw new FileNotFoundException($"Target `{target.Name}` did not produce an executable for iOS packaging.");
        var packagePaths = ResolveIOSPackagePaths(workspace, options, target, outputPath);
        if(Directory.Exists(packagePaths.AppPath))
        {
            Directory.Delete(packagePaths.AppPath, recursive: true);
        }
        Directory.CreateDirectory(packagePaths.AppPath);

        var bundleExecutableName = target.Name;
        var bundleExecutablePath = Path.Combine(packagePaths.AppPath, bundleExecutableName);
        File.Copy(executable, bundleExecutablePath, overwrite: true);
        if(!OperatingSystem.IsWindows())
        {
            File.SetUnixFileMode(bundleExecutablePath, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute |
                UnixFileMode.GroupRead | UnixFileMode.GroupExecute |
                UnixFileMode.OtherRead | UnixFileMode.OtherExecute);
        }

        var infoPlistPath = Path.Combine(packagePaths.AppPath, "Info.plist");
        File.WriteAllText(infoPlistPath, ExpandAppleInfoPlistTemplate(options, target, bundleExecutableName, File.ReadAllText(target.AppleInfoPlistFile)));
        CopyAppleSharedLibraries(workspace, options, graph, Path.Combine(packagePaths.AppPath, "Frameworks"));
        CopyBundleInputs(target.AppleBundleResources, target.Directory, packagePaths.AppPath, preserveRelativePaths: true);
        CopyBundleInputs(target.RuntimeFiles, target.Directory, packagePaths.AppPath, preserveRelativePaths: false);
        var shouldSign = ShouldSignIOSBundle(options);
        var provisioningProfile = CopyIOSProvisioningProfile(workspace, options, packagePaths.AppPath, requireValidProfile: shouldSign);

        if(RunProcess("/usr/bin/plutil", new[] { "-lint", infoPlistPath }) != 0)
        {
            throw new InvalidOperationException($"Generated Info.plist failed validation: {infoPlistPath}");
        }

        var bundleIdentifier = ReadPlistString(infoPlistPath, "CFBundleIdentifier")
            ?? throw new InvalidOperationException($"Generated Info.plist does not contain CFBundleIdentifier: {infoPlistPath}");
        var signingEntitlementsFile = PrepareIOSEntitlements(workspace, options, target, packagePaths.AppPath, bundleIdentifier, provisioningProfile, shouldSign);
        var signed = SignIOSBundle(options, packagePaths.AppPath, signingEntitlementsFile);
        if(packagePaths.IpaPath is not null)
        {
            CreateIpa(workspace, options, target, packagePaths.AppPath, packagePaths.IpaPath);
        }
        return new IOSPackageResult(packagePaths.AppPath, packagePaths.IpaPath, signed);
    }

    private static IOSPackagePaths ResolveIOSPackagePaths(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildTargetDefinition target,
        string? outputPath)
    {
        var defaultDirectory = Path.Combine(
            TargetConfigurationDirectory(target, options),
            "package");
        if(string.IsNullOrWhiteSpace(outputPath))
        {
            return new IOSPackagePaths(Path.Combine(defaultDirectory, target.Name + ".app"), null);
        }

        var fullOutput = Path.GetFullPath(outputPath);
        var extension = Path.GetExtension(fullOutput);
        if(extension.Equals(".app", StringComparison.OrdinalIgnoreCase))
        {
            return new IOSPackagePaths(fullOutput, null);
        }
        if(extension.Equals(".ipa", StringComparison.OrdinalIgnoreCase))
        {
            return new IOSPackagePaths(Path.Combine(defaultDirectory, target.Name + ".app"), fullOutput);
        }
        return new IOSPackagePaths(Path.Combine(fullOutput, target.Name + ".app"), null);
    }

    private static MacOSPackageResult PackageMacOS(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildGraph graph,
        BuildTargetDefinition target,
        string? outputPath)
    {
        if(!OperatingSystem.IsMacOS())
        {
            throw new PlatformNotSupportedException("macOS packaging requires a macOS host with Xcode command line tools.");
        }
        if(string.IsNullOrWhiteSpace(target.AppleInfoPlistFile))
        {
            throw new ArgumentException($"Target `{target.Name}` does not declare AppleInfoPlist(...).");
        }
        if(!File.Exists(target.AppleInfoPlistFile))
        {
            throw new FileNotFoundException($"macOS Info.plist was not found for target `{target.Name}`: {target.AppleInfoPlistFile}");
        }

        var executable = FindLinkedExecutable(workspace, graph, target.QualifiedName)
            ?? throw new FileNotFoundException($"Target `{target.Name}` did not produce an executable for macOS packaging.");
        var appPath = ResolveMacOSPackagePath(workspace, options, target, outputPath);
        if(Directory.Exists(appPath))
        {
            Directory.Delete(appPath, recursive: true);
        }

        var contentsPath = Path.Combine(appPath, "Contents");
        var macOSPath = Path.Combine(contentsPath, "MacOS");
        var frameworksPath = Path.Combine(contentsPath, "Frameworks");
        var resourcesPath = Path.Combine(contentsPath, "Resources");
        Directory.CreateDirectory(macOSPath);
        Directory.CreateDirectory(resourcesPath);

        var bundleExecutableName = target.Name;
        var bundleExecutablePath = Path.Combine(macOSPath, bundleExecutableName);
        File.Copy(executable, bundleExecutablePath, overwrite: true);
        if(!OperatingSystem.IsWindows())
        {
            File.SetUnixFileMode(bundleExecutablePath, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute |
                UnixFileMode.GroupRead | UnixFileMode.GroupExecute |
                UnixFileMode.OtherRead | UnixFileMode.OtherExecute);
        }

        var infoPlistPath = Path.Combine(contentsPath, "Info.plist");
        File.WriteAllText(infoPlistPath, ExpandAppleInfoPlistTemplate(options, target, bundleExecutableName, File.ReadAllText(target.AppleInfoPlistFile)));
        CopyAppleSharedLibraries(workspace, options, graph, frameworksPath);
        CopyBundleInputs(target.AppleBundleResources, target.Directory, resourcesPath, preserveRelativePaths: true);
        CopyBundleInputs(target.RuntimeFiles, target.Directory, resourcesPath, preserveRelativePaths: false);

        if(RunProcess("/usr/bin/plutil", new[] { "-lint", infoPlistPath }) != 0)
        {
            throw new InvalidOperationException($"Generated Info.plist failed validation: {infoPlistPath}");
        }
        ValidateMacOSDeploymentTarget(bundleExecutablePath, infoPlistPath, options.Apple.MacOSDeploymentTarget);

        var signed = SignMacOSBundle(appPath);
        return new MacOSPackageResult(appPath, signed);
    }

    private static string ResolveMacOSPackagePath(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildTargetDefinition target,
        string? outputPath)
    {
        var defaultDirectory = Path.Combine(
            TargetConfigurationDirectory(target, options),
            "package");
        if(string.IsNullOrWhiteSpace(outputPath))
        {
            return Path.Combine(defaultDirectory, target.Name + ".app");
        }

        var fullOutput = Path.GetFullPath(outputPath);
        if(Path.GetExtension(fullOutput).Equals(".app", StringComparison.OrdinalIgnoreCase))
        {
            return fullOutput;
        }
        return Path.Combine(fullOutput, target.Name + ".app");
    }

    private static string TargetConfigurationDirectory(BuildTargetDefinition target, BuildOptions options)
    {
        var directory = Path.Combine(
            new[] { target.ProjectBuildDirectory }
                .Concat(BuildOutputLayout.ConfigurationSegments(options))
                .ToArray());
        return target.IsHostProject ? directory : Path.Combine(directory, target.ConfigurationId);
    }

    private static bool IsSameTargetConfiguration(BuildOptions candidate, BuildOptions expected)
    {
        return candidate.Platform == expected.Platform &&
            candidate.Architecture.Equals(expected.Architecture, StringComparison.OrdinalIgnoreCase) &&
            candidate.Mode == expected.Mode &&
            candidate.Shared == expected.Shared &&
            (expected.Platform != BuildPlatform.IOS ||
                BuildOutputLayout.AppleSdkName(candidate) == BuildOutputLayout.AppleSdkName(expected));
    }

    private static string ExpandAppleInfoPlistTemplate(BuildOptions options, BuildTargetDefinition target, string executableName, string template)
    {
        var productName = target.Name;
        var displayName = string.IsNullOrWhiteSpace(target.AppleBundleDisplayName)
            ? productName
            : target.AppleBundleDisplayName!;
        var bundleIdentifier = AppleBundleIdentifier(options, target);
        var replacements = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["DEVELOPMENT_LANGUAGE"] = "en",
            ["EXECUTABLE_NAME"] = executableName,
            ["PRODUCT_BUNDLE_IDENTIFIER"] = bundleIdentifier,
            ["PRODUCT_BUNDLE_PACKAGE_TYPE"] = "APPL",
            ["PRODUCT_DISPLAY_NAME"] = displayName,
            ["PRODUCT_NAME"] = productName,
            ["MACOSX_DEPLOYMENT_TARGET"] = options.Apple.MacOSDeploymentTarget,
            ["IPHONEOS_DEPLOYMENT_TARGET"] = options.Apple.IOSDeploymentTarget,
        };

        foreach(var (key, value) in replacements)
        {
            template = template.Replace("$(" + key + ")", value, StringComparison.Ordinal);
        }
        return template;
    }

    private static string AppleBundleIdentifier(BuildOptions options, BuildTargetDefinition target)
    {
        if(options.Platform == BuildPlatform.IOS && !string.IsNullOrWhiteSpace(options.Apple.IOSBundleIdentifier))
        {
            return options.Apple.IOSBundleIdentifier;
        }
        return string.IsNullOrWhiteSpace(target.AppleBundleIdentifier)
            ? "com.lunasdk." + SanitizeBundleIdentifierComponent(target.Name)
            : target.AppleBundleIdentifier!;
    }

    private static void ValidateMacOSDeploymentTarget(string executablePath, string infoPlistPath, string expectedTarget)
    {
        var plistTarget = ReadPlistString(infoPlistPath, "LSMinimumSystemVersion")
            ?? throw new InvalidOperationException(
                $"Generated macOS Info.plist does not contain LSMinimumSystemVersion: {infoPlistPath}");
        if(!EquivalentVersion(plistTarget, expectedTarget))
        {
            throw new InvalidOperationException(
                $"macOS deployment target mismatch: Info.plist declares {plistTarget}, but the build uses {expectedTarget}. " +
                "Use $(MACOSX_DEPLOYMENT_TARGET) in LSMinimumSystemVersion or pass a matching --macos-deployment-target value.");
        }

        var result = RunProcessCapture("/usr/bin/vtool", new[] { "-show-build", executablePath });
        if(result.ExitCode != 0)
        {
            throw new InvalidOperationException($"Failed to inspect the macOS executable deployment target: {executablePath}{Environment.NewLine}{result.Output}");
        }
        var binaryTargets = result.Output
            .Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
            .Where(line => line.StartsWith("minos ", StringComparison.Ordinal))
            .Select(line => line["minos ".Length..].Trim())
            .Distinct(StringComparer.Ordinal)
            .ToArray();
        if(binaryTargets.Length == 0)
        {
            throw new InvalidOperationException($"vtool did not report a minimum OS version for: {executablePath}");
        }
        if(binaryTargets.Any(target => !EquivalentVersion(target, expectedTarget)))
        {
            throw new InvalidOperationException(
                $"macOS deployment target mismatch: executable declares {string.Join(", ", binaryTargets)}, but Info.plist/build options declare {expectedTarget}.");
        }
    }

    private static bool EquivalentVersion(string left, string right)
    {
        return Version.TryParse(left, out var leftVersion) &&
            Version.TryParse(right, out var rightVersion) &&
            leftVersion == rightVersion;
    }

    private static string SanitizeBundleIdentifierComponent(string value)
    {
        var chars = value
            .Select(ch => char.IsLetterOrDigit(ch) ? char.ToLowerInvariant(ch) : '-')
            .ToArray();
        var result = new string(chars).Trim('-');
        return string.IsNullOrWhiteSpace(result) ? "app" : result;
    }

    private static void CopyBundleInputs(
        IReadOnlyList<string> inputs,
        string targetDirectory,
        string appPath,
        bool preserveRelativePaths)
    {
        foreach(var input in inputs.Order(StringComparer.OrdinalIgnoreCase))
        {
            if(!File.Exists(input))
            {
                throw new FileNotFoundException($"Bundle input is missing: {input}", input);
            }
            var relativePath = preserveRelativePaths
                ? Path.GetRelativePath(targetDirectory, input)
                : Path.GetFileName(input);
            if(relativePath.StartsWith("..", StringComparison.Ordinal) || Path.IsPathRooted(relativePath))
            {
                relativePath = Path.GetFileName(input);
            }
            var destination = Path.Combine(appPath, relativePath);
            Directory.CreateDirectory(Path.GetDirectoryName(destination)!);
            File.Copy(input, destination, overwrite: true);
        }
    }

    private static void CopyAppleSharedLibraries(BuildWorkspace workspace, BuildOptions options, BuildGraph graph, string destinationDirectory)
    {
        var libraries = FindAppleSharedLibraries(workspace, options, graph).ToArray();
        if(libraries.Length == 0)
        {
            return;
        }

        Directory.CreateDirectory(destinationDirectory);
        foreach(var library in libraries)
        {
            File.Copy(library, Path.Combine(destinationDirectory, Path.GetFileName(library)), overwrite: true);
        }
    }

    private static IEnumerable<string> FindAppleSharedLibraries(BuildWorkspace workspace, BuildOptions options, BuildGraph graph)
    {
        return graph.Nodes
            .Where(node => node.Kind == BuildGraphNodeKind.File &&
                IsSameTargetConfiguration(node.Options ?? graph.Options, options) &&
                node.Path is not null &&
                node.Command is not null &&
                node.Path.EndsWith(".dylib", StringComparison.OrdinalIgnoreCase) &&
                BuildActionKind.Extract(node.Command) == "cpp.link.shared")
            .Select(node => workspace.ResolveRepositoryPath(node.Path!))
            .Where(File.Exists)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .Order(StringComparer.OrdinalIgnoreCase);
    }

    private static IOSProvisioningProfile? CopyIOSProvisioningProfile(
        BuildWorkspace workspace,
        BuildOptions options,
        string appPath,
        bool requireValidProfile)
    {
        var configuredProfile = options.Apple.IOSProvisioningProfile;
        if(string.IsNullOrWhiteSpace(configuredProfile) ||
            configuredProfile.Equals("none", StringComparison.OrdinalIgnoreCase))
        {
            return null;
        }

        var profilePath = Path.GetFullPath(configuredProfile, workspace.RootDirectory);
        if(!File.Exists(profilePath))
        {
            throw new FileNotFoundException($"iOS provisioning profile was not found: {profilePath}", profilePath);
        }
        File.Copy(profilePath, Path.Combine(appPath, "embedded.mobileprovision"), overwrite: true);
        if(TryDecodeIOSProvisioningProfile(profilePath, out var profile, out var error))
        {
            return profile;
        }
        if(requireValidProfile)
        {
            throw new InvalidOperationException($"iOS provisioning profile could not be decoded: {profilePath}{Environment.NewLine}{error}");
        }
        return null;
    }

    private static bool ShouldSignIOSBundle(BuildOptions options)
    {
        var identity = options.Apple.IOSCodeSignIdentity;
        return !string.IsNullOrWhiteSpace(identity) && !identity.Equals("none", StringComparison.OrdinalIgnoreCase);
    }

    private static string? PrepareIOSEntitlements(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildTargetDefinition target,
        string appPath,
        string bundleIdentifier,
        IOSProvisioningProfile? provisioningProfile,
        bool shouldSign)
    {
        if(!shouldSign)
        {
            return null;
        }
        if(BuildOutputLayout.AppleSdkName(options) == "iphonesimulator" && provisioningProfile is null)
        {
            return null;
        }

        XElement? entitlements;
        if(!string.IsNullOrWhiteSpace(target.AppleEntitlementsFile))
        {
            if(!File.Exists(target.AppleEntitlementsFile))
            {
                throw new FileNotFoundException($"iOS entitlements file was not found for target `{target.Name}`: {target.AppleEntitlementsFile}", target.AppleEntitlementsFile);
            }
            var template = File.ReadAllText(target.AppleEntitlementsFile);
            var expanded = ExpandAppleEntitlementsTemplate(target, bundleIdentifier, provisioningProfile, template);
            entitlements = ReadPlistRootDict(expanded, target.AppleEntitlementsFile);
        }
        else if(provisioningProfile is not null)
        {
            entitlements = new XElement(provisioningProfile.Entitlements);
        }
        else
        {
            return null;
        }

        if(provisioningProfile is not null)
        {
            ValidateIOSProvisioningProfile(provisioningProfile, bundleIdentifier, entitlements);
        }

        var entitlementsPath = Path.Combine(Path.GetDirectoryName(appPath)!, target.Name + ".xcent");
        WritePlist(entitlementsPath, entitlements);
        return entitlementsPath;
    }

    private static string ExpandAppleEntitlementsTemplate(
        BuildTargetDefinition target,
        string bundleIdentifier,
        IOSProvisioningProfile? provisioningProfile,
        string template)
    {
        var productName = target.Name;
        var displayName = string.IsNullOrWhiteSpace(target.AppleBundleDisplayName)
            ? productName
            : target.AppleBundleDisplayName!;
        var appIdentifierPrefix = provisioningProfile is null
            ? string.Empty
            : AppIdentifierPrefix(provisioningProfile);
        var replacements = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["AppIdentifierPrefix"] = appIdentifierPrefix,
            ["CFBundleIdentifier"] = bundleIdentifier,
            ["DEVELOPMENT_TEAM"] = provisioningProfile?.TeamIdentifier ?? string.Empty,
            ["EXECUTABLE_NAME"] = productName,
            ["PRODUCT_BUNDLE_IDENTIFIER"] = bundleIdentifier,
            ["PRODUCT_DISPLAY_NAME"] = displayName,
            ["PRODUCT_NAME"] = productName,
            ["TeamIdentifierPrefix"] = appIdentifierPrefix,
        };

        foreach(var (key, value) in replacements)
        {
            template = template.Replace("$(" + key + ")", value, StringComparison.Ordinal);
        }
        return template;
    }

    private static string AppIdentifierPrefix(IOSProvisioningProfile profile)
    {
        if(!string.IsNullOrWhiteSpace(profile.ApplicationIdentifier))
        {
            var separator = profile.ApplicationIdentifier!.IndexOf('.');
            if(separator > 0)
            {
                return profile.ApplicationIdentifier[..(separator + 1)];
            }
        }
        return string.IsNullOrWhiteSpace(profile.TeamIdentifier)
            ? string.Empty
            : profile.TeamIdentifier + ".";
    }

    private static bool TryDecodeIOSProvisioningProfile(string profilePath, out IOSProvisioningProfile? profile, out string error)
    {
        profile = null;
        var result = RunProcessCapture("/usr/bin/security", new[] { "cms", "-D", "-i", profilePath });
        if(result.ExitCode != 0)
        {
            error = result.Output;
            return false;
        }

        try
        {
            profile = ParseIOSProvisioningProfile(profilePath, result.Output);
            error = string.Empty;
            return true;
        }
        catch(Exception ex)
        {
            error = ex.Message;
            return false;
        }
    }

    private static IOSProvisioningProfile ParseIOSProvisioningProfile(string profilePath, string plistXml)
    {
        var profileDict = ReadPlistRootDict(plistXml, profilePath);
        var entries = PlistDictionary(profileDict);
        if(!entries.TryGetValue("Entitlements", out var entitlements) || entitlements.Name.LocalName != "dict")
        {
            throw new InvalidOperationException("Provisioning profile does not contain an Entitlements dictionary.");
        }

        var entitlementEntries = PlistDictionary(entitlements);
        var applicationIdentifier = PlistString(entitlementEntries, "application-identifier");
        var teamIdentifier = PlistString(entitlementEntries, "com.apple.developer.team-identifier") ??
            FirstPlistArrayString(entries, "TeamIdentifier");
        return new IOSProvisioningProfile(
            Path: profilePath,
            Name: PlistString(entries, "Name"),
            Uuid: PlistString(entries, "UUID"),
            TeamIdentifier: teamIdentifier,
            ApplicationIdentifier: applicationIdentifier,
            Entitlements: new XElement(entitlements));
    }

    private static void ValidateIOSProvisioningProfile(
        IOSProvisioningProfile profile,
        string bundleIdentifier,
        XElement signingEntitlements)
    {
        if(string.IsNullOrWhiteSpace(profile.ApplicationIdentifier))
        {
            throw new InvalidOperationException($"Provisioning profile `{profile.Path}` does not declare an application-identifier entitlement.");
        }
        if(!ApplicationIdentifierAllowsBundle(profile.ApplicationIdentifier!, bundleIdentifier))
        {
            throw new InvalidOperationException(
                $"Provisioning profile `{profile.Name ?? profile.Path}` allows `{profile.ApplicationIdentifier}`, which does not match bundle id `{bundleIdentifier}`.");
        }

        var allowedEntitlements = PlistDictionary(profile.Entitlements);
        var requestedEntitlements = PlistDictionary(signingEntitlements);
        foreach(var (key, requestedValue) in requestedEntitlements)
        {
            if(!allowedEntitlements.TryGetValue(key, out var allowedValue))
            {
                throw new InvalidOperationException($"Entitlement `{key}` is requested by the app but is not allowed by provisioning profile `{profile.Name ?? profile.Path}`.");
            }
            if(!EntitlementValueAllowed(key, requestedValue, allowedValue))
            {
                throw new InvalidOperationException($"Entitlement `{key}` requested by the app is not allowed by provisioning profile `{profile.Name ?? profile.Path}`.");
            }
        }
    }

    private static bool ApplicationIdentifierAllowsBundle(string applicationIdentifier, string bundleIdentifier)
    {
        var separator = applicationIdentifier.IndexOf('.');
        if(separator < 0 || separator == applicationIdentifier.Length - 1)
        {
            return false;
        }
        return WildcardStringAllows(applicationIdentifier[(separator + 1)..], bundleIdentifier);
    }

    private static bool EntitlementValueAllowed(string key, XElement requestedValue, XElement allowedValue)
    {
        if(requestedValue.Name.LocalName == "array" && allowedValue.Name.LocalName == "array")
        {
            return requestedValue.Elements().All(requestedItem =>
                allowedValue.Elements().Any(allowedItem => EntitlementValueAllowed(key, requestedItem, allowedItem)));
        }
        if(requestedValue.Name.LocalName == "string" && allowedValue.Name.LocalName == "string")
        {
            return key is "application-identifier" or "keychain-access-groups"
                ? WildcardStringAllows(allowedValue.Value, requestedValue.Value)
                : string.Equals(requestedValue.Value, allowedValue.Value, StringComparison.Ordinal);
        }
        return string.Equals(
            requestedValue.ToString(SaveOptions.DisableFormatting),
            allowedValue.ToString(SaveOptions.DisableFormatting),
            StringComparison.Ordinal);
    }

    private static bool WildcardStringAllows(string allowedPattern, string requestedValue)
    {
        if(string.Equals(allowedPattern, requestedValue, StringComparison.Ordinal))
        {
            return true;
        }
        if(allowedPattern == "*")
        {
            return true;
        }
        return allowedPattern.EndsWith("*", StringComparison.Ordinal) &&
            requestedValue.StartsWith(allowedPattern[..^1], StringComparison.Ordinal);
    }

    private static string? ReadPlistString(string plistPath, string key)
    {
        var root = ReadPlistRootDict(File.ReadAllText(plistPath), plistPath);
        return PlistString(PlistDictionary(root), key);
    }

    private static XElement ReadPlistRootDict(string plistXml, string sourceDescription)
    {
        var document = XDocument.Parse(plistXml, LoadOptions.PreserveWhitespace);
        var rootDict = document.Root?.Name.LocalName == "plist"
            ? document.Root.Elements().FirstOrDefault(element => element.Name.LocalName == "dict")
            : document.Root;
        if(rootDict is null || rootDict.Name.LocalName != "dict")
        {
            throw new InvalidOperationException($"Plist does not contain a root dictionary: {sourceDescription}");
        }
        return rootDict;
    }

    private static IReadOnlyDictionary<string, XElement> PlistDictionary(XElement dict)
    {
        var children = dict.Elements().ToArray();
        var result = new Dictionary<string, XElement>(StringComparer.Ordinal);
        for(var i = 0; i < children.Length - 1; ++i)
        {
            if(children[i].Name.LocalName != "key")
            {
                continue;
            }
            result[children[i].Value] = children[i + 1];
            ++i;
        }
        return result;
    }

    private static string? PlistString(IReadOnlyDictionary<string, XElement> dict, string key)
    {
        return dict.TryGetValue(key, out var value) && value.Name.LocalName == "string"
            ? value.Value
            : null;
    }

    private static string? FirstPlistArrayString(IReadOnlyDictionary<string, XElement> dict, string key)
    {
        return dict.TryGetValue(key, out var value) && value.Name.LocalName == "array"
            ? value.Elements().FirstOrDefault(element => element.Name.LocalName == "string")?.Value
            : null;
    }

    private static void WritePlist(string path, XElement rootDict)
    {
        var document = new XDocument(
            new XDeclaration("1.0", "UTF-8", null),
            new XDocumentType("plist", "-//Apple//DTD PLIST 1.0//EN", "http://www.apple.com/DTDs/PropertyList-1.0.dtd", null),
            new XElement("plist",
                new XAttribute("version", "1.0"),
                new XElement(rootDict)));
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var xml = document.ToString(SaveOptions.None)
            .Replace(" />", "/>", StringComparison.Ordinal);
        File.WriteAllText(path, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" + Environment.NewLine + xml, new UTF8Encoding(false));
    }

    private static bool SignIOSBundle(BuildOptions options, string appPath, string? entitlementsFile)
    {
        var identity = options.Apple.IOSCodeSignIdentity;
        if(string.IsNullOrWhiteSpace(identity) || identity.Equals("none", StringComparison.OrdinalIgnoreCase))
        {
            return false;
        }

        var frameworksPath = Path.Combine(appPath, "Frameworks");
        if(Directory.Exists(frameworksPath))
        {
            foreach(var nestedCode in Directory.EnumerateFiles(frameworksPath, "*", SearchOption.AllDirectories)
                .Where(IsAppleCodeBundleInput)
                .Order(StringComparer.OrdinalIgnoreCase))
            {
                SignPath(identity, nestedCode, entitlementsFile: null);
            }
        }
        SignPath(identity, appPath, entitlementsFile);
        return true;
    }

    private static bool SignMacOSBundle(string appPath)
    {
        var frameworksPath = Path.Combine(appPath, "Contents", "Frameworks");
        if(Directory.Exists(frameworksPath))
        {
            foreach(var nestedCode in Directory.EnumerateFiles(frameworksPath, "*", SearchOption.AllDirectories)
                .Where(IsAppleCodeBundleInput)
                .Order(StringComparer.OrdinalIgnoreCase))
            {
                SignPath("-", nestedCode, entitlementsFile: null);
            }
        }
        SignPath("-", appPath, entitlementsFile: null);
        return true;
    }

    private static bool IsAppleCodeBundleInput(string path)
    {
        return path.EndsWith(".dylib", StringComparison.OrdinalIgnoreCase) ||
            path.EndsWith(".framework", StringComparison.OrdinalIgnoreCase);
    }

    private static void SignPath(string identity, string path, string? entitlementsFile)
    {
        var args = new List<string>
        {
            "--force",
            "--sign",
            identity,
        };
        if(!string.IsNullOrWhiteSpace(entitlementsFile))
        {
            args.Add("--entitlements");
            args.Add(entitlementsFile);
        }
        args.Add(path);
        if(RunProcess("/usr/bin/codesign", args) != 0)
        {
            throw new InvalidOperationException($"codesign failed for bundle item: {path}");
        }
    }

    private static void CreateIpa(BuildWorkspace workspace, BuildOptions options, BuildTargetDefinition target, string appPath, string ipaPath)
    {
        var stagingRoot = Path.Combine(TargetConfigurationDirectory(target, options), "IpaStaging", target.Name);
        if(Directory.Exists(stagingRoot))
        {
            Directory.Delete(stagingRoot, recursive: true);
        }
        var payloadDirectory = Path.Combine(stagingRoot, "Payload");
        var stagedAppPath = Path.Combine(payloadDirectory, Path.GetFileName(appPath));
        CopyDirectory(appPath, stagedAppPath);

        Directory.CreateDirectory(Path.GetDirectoryName(ipaPath)!);
        if(File.Exists(ipaPath))
        {
            File.Delete(ipaPath);
        }
        ZipFile.CreateFromDirectory(stagingRoot, ipaPath, CompressionLevel.Optimal, includeBaseDirectory: false);
    }

    private static void CopyDirectory(string sourceDirectory, string destinationDirectory)
    {
        foreach(var directory in Directory.EnumerateDirectories(sourceDirectory, "*", SearchOption.AllDirectories))
        {
            Directory.CreateDirectory(Path.Combine(destinationDirectory, Path.GetRelativePath(sourceDirectory, directory)));
        }
        Directory.CreateDirectory(destinationDirectory);
        foreach(var file in Directory.EnumerateFiles(sourceDirectory, "*", SearchOption.AllDirectories))
        {
            var destination = Path.Combine(destinationDirectory, Path.GetRelativePath(sourceDirectory, file));
            Directory.CreateDirectory(Path.GetDirectoryName(destination)!);
            File.Copy(file, destination, overwrite: true);
        }
    }

    private static string? FindLinkedExecutable(BuildWorkspace workspace, BuildGraph graph, string targetName)
    {
        foreach(var node in graph.Nodes)
        {
            if(node.Command is null || node.Path is null || BuildActionKind.Extract(node.Command) != "cpp.link.executable")
            {
                continue;
            }
            if(string.Equals(PayloadValue(node.Command, "target"), targetName, StringComparison.OrdinalIgnoreCase))
            {
                return workspace.ResolveRepositoryPath(node.Path);
            }
        }
        return null;
    }

    private static string? PayloadValue(string payload, string key)
    {
        using var reader = new StringReader(payload);
        string? line;
        while((line = reader.ReadLine()) is not null)
        {
            var separator = line.IndexOf('=');
            if(separator <= 0)
            {
                continue;
            }
            if(string.Equals(line[..separator], key, StringComparison.Ordinal))
            {
                return line[(separator + 1)..];
            }
        }
        return null;
    }

    private static AndroidPackageResult PackageAndroid(
        BuildWorkspace workspace,
        BuildOptions options,
        BuildGraph graph,
        BuildTargetDefinition target,
        string? outputPath)
    {
        var sourceAndroidProject = Path.Combine(target.Directory, "AndroidProject");
        if(!File.Exists(Path.Combine(sourceAndroidProject, "settings.gradle")))
        {
            throw new DirectoryNotFoundException($"Android project was not found for target `{target.QualifiedName}`: {sourceAndroidProject}");
        }

        var packageRoot = TargetConfigurationDirectory(target, options);
        var androidProject = Path.Combine(packageRoot, "package", target.Name, "AndroidProject");
        if(Directory.Exists(androidProject))
        {
            Directory.Delete(androidProject, recursive: true);
        }
        CopyAndroidProjectDirectory(sourceAndroidProject, androidProject);

        var abi = AndroidAbi(options.Architecture);
        var jniLibsDirectory = Path.Combine(androidProject, "app", "src", "main", "jniLibs", abi);
        if(Directory.Exists(jniLibsDirectory))
        {
            Directory.Delete(jniLibsDirectory, recursive: true);
        }
        Directory.CreateDirectory(jniLibsDirectory);

        var sharedLibraries = FindAndroidSharedLibraries(workspace, options, graph).ToArray();
        var targetLibraryName = $"lib{target.Name}.so";
        if(!sharedLibraries.Any(path => Path.GetFileName(path).Equals(targetLibraryName, StringComparison.OrdinalIgnoreCase)))
        {
            throw new FileNotFoundException($"Android target `{target.Name}` did not produce `{targetLibraryName}`.");
        }

        foreach(var library in sharedLibraries)
        {
            File.Copy(library, Path.Combine(jniLibsDirectory, Path.GetFileName(library)), overwrite: true);
        }
        var cxxRuntime = AndroidNdkToolchainLocator.CxxSharedRuntime(AndroidNdkToolchainLocator.Locate(), options.Architecture);
        File.Copy(cxxRuntime, Path.Combine(jniLibsDirectory, Path.GetFileName(cxxRuntime)), overwrite: true);

        var buildType = options.Mode == BuildMode.Release ? "Release" : "Debug";
        var gradleTask = $":app:assemble{buildType}";
        RunGradle(workspace, androidProject, gradleTask);

        var apkDirectory = Path.Combine(androidProject, "app", "build", "outputs", "apk", buildType.ToLowerInvariant());
        var apks = Directory.Exists(apkDirectory)
            ? Directory.GetFiles(apkDirectory, "*.apk").Order(StringComparer.OrdinalIgnoreCase).ToArray()
            : Array.Empty<string>();
        if(apks.Length == 0)
        {
            throw new FileNotFoundException($"Gradle did not produce an APK under: {apkDirectory}");
        }

        var apk = apks[0];
        if(!string.IsNullOrWhiteSpace(outputPath))
        {
            var fullOutput = Path.GetFullPath(outputPath);
            if(Path.GetExtension(fullOutput).Equals(".apk", StringComparison.OrdinalIgnoreCase))
            {
                Directory.CreateDirectory(Path.GetDirectoryName(fullOutput)!);
                File.Copy(apk, fullOutput, overwrite: true);
                apk = fullOutput;
            }
            else
            {
                Directory.CreateDirectory(fullOutput);
                var copyPath = Path.Combine(fullOutput, Path.GetFileName(apk));
                File.Copy(apk, copyPath, overwrite: true);
                apk = copyPath;
            }
        }

        return new AndroidPackageResult(sharedLibraries.Length + 1, apk);
    }

    private static void CopyAndroidProjectDirectory(string source, string destination)
    {
        Directory.CreateDirectory(destination);
        foreach(var file in Directory.EnumerateFiles(source))
        {
            File.Copy(file, Path.Combine(destination, Path.GetFileName(file)), overwrite: true);
        }
        foreach(var directory in Directory.EnumerateDirectories(source))
        {
            var name = Path.GetFileName(directory);
            if(name.Equals(".gradle", StringComparison.OrdinalIgnoreCase) ||
                name.Equals("build", StringComparison.OrdinalIgnoreCase))
            {
                continue;
            }
            CopyAndroidProjectDirectory(directory, Path.Combine(destination, name));
        }
    }

    private static IEnumerable<string> FindAndroidSharedLibraries(BuildWorkspace workspace, BuildOptions options, BuildGraph graph)
    {
        return graph.Nodes
            .Where(node => node.Kind == BuildGraphNodeKind.File &&
                IsSameTargetConfiguration(node.Options ?? graph.Options, options) &&
                node.Path is not null &&
                node.Command is not null &&
                node.Path.EndsWith(".so", StringComparison.OrdinalIgnoreCase) &&
                BuildActionKind.Extract(node.Command) == "cpp.link.shared")
            .Select(node => workspace.ResolveRepositoryPath(node.Path!))
            .Where(File.Exists)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .Order(StringComparer.OrdinalIgnoreCase);
    }

    private static void RunGradle(BuildWorkspace workspace, string androidProject, string task)
    {
        var gradlew = Path.Combine(androidProject, OperatingSystem.IsWindows() ? "gradlew.bat" : "gradlew");
        if(!File.Exists(gradlew))
        {
            throw new FileNotFoundException($"Gradle wrapper was not found: {gradlew}", gradlew);
        }

        var gradleArguments = new[] { task, "--no-daemon", "--stacktrace", "--console=plain" };
        var startInfo = new ProcessStartInfo
        {
            WorkingDirectory = androidProject,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
        };
        if(OperatingSystem.IsWindows())
        {
            startInfo.FileName = "cmd.exe";
            startInfo.Arguments = $"/d /s /c \"\"{gradlew}\" {string.Join(" ", gradleArguments.Select(QuoteCommandArgument))}\"";
        }
        else
        {
            startInfo.FileName = gradlew;
            foreach(var argument in gradleArguments)
            {
                startInfo.ArgumentList.Add(argument);
            }
        }
        ConfigureAndroidGradleEnvironment(startInfo);
        var gradleUserHome = Path.Combine(workspace.BuildDirectory, "GradleUserHome");
        Directory.CreateDirectory(gradleUserHome);
        startInfo.Environment["GRADLE_USER_HOME"] = gradleUserHome;
        var androidUserHome = Path.Combine(workspace.BuildDirectory, "AndroidUserHome");
        Directory.CreateDirectory(androidUserHome);
        startInfo.Environment["ANDROID_USER_HOME"] = androidUserHome;
        RemoveEnvironmentVariable(startInfo, "ANDROID_SDK_HOME");

        var output = new System.Text.StringBuilder();
        var outputLock = new object();
        void RecordOutput(string line, bool isError)
        {
            lock(outputLock)
            {
                output.AppendLine(line);
            }
            if(isError)
            {
                Console.Error.WriteLine(line);
            }
            else
            {
                Console.WriteLine(line);
            }
        }

        Console.WriteLine($"Running Gradle: {Path.GetFileName(gradlew)} {string.Join(" ", gradleArguments)}");
        using var process = new Process();
        process.StartInfo = startInfo;
        process.OutputDataReceived += (_, e) =>
        {
            if(e.Data is not null)
            {
                RecordOutput(e.Data, isError: false);
            }
        };
        process.ErrorDataReceived += (_, e) =>
        {
            if(e.Data is not null)
            {
                RecordOutput(e.Data, isError: true);
            }
        };
        process.Start();
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        if(!process.WaitForExit((int)TimeSpan.FromMinutes(5).TotalMilliseconds))
        {
            TryKill(process);
            throw new TimeoutException($"Gradle timed out after 300s: {task}{Environment.NewLine}{LastLines(output.ToString(), 80)}");
        }
        process.WaitForExit();

        if(process.ExitCode != 0)
        {
            throw new InvalidOperationException($"Gradle task failed with exit code {process.ExitCode}: {task}{Environment.NewLine}{LastLines(output.ToString(), 80)}");
        }
    }

    private static void ConfigureAndroidGradleEnvironment(ProcessStartInfo startInfo)
    {
        var javaHome = Environment.GetEnvironmentVariable("JAVA_HOME");
        if(string.IsNullOrWhiteSpace(javaHome) || !File.Exists(Path.Combine(javaHome, "bin", OperatingSystem.IsWindows() ? "java.exe" : "java")))
        {
            javaHome = LocateJavaHome();
            if(javaHome is not null)
            {
                startInfo.Environment["JAVA_HOME"] = javaHome;
                PrependPath(startInfo, Path.Combine(javaHome, "bin"));
            }
        }

        var androidSdk = Environment.GetEnvironmentVariable("ANDROID_HOME") ?? Environment.GetEnvironmentVariable("ANDROID_SDK_ROOT");
        if(string.IsNullOrWhiteSpace(androidSdk) || !Directory.Exists(androidSdk))
        {
            androidSdk = LocateAndroidSdk();
            if(androidSdk is not null)
            {
                startInfo.Environment["ANDROID_HOME"] = androidSdk;
                startInfo.Environment["ANDROID_SDK_ROOT"] = androidSdk;
            }
        }
    }

    private static string? LocateJavaHome()
    {
        var candidates = new List<string>();
        if(OperatingSystem.IsWindows())
        {
            var programFiles = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            if(!string.IsNullOrWhiteSpace(programFiles))
            {
                candidates.Add(Path.Combine(programFiles, "Android", "Android Studio", "jbr"));
                candidates.AddRange(Directory.Exists(Path.Combine(programFiles, "Java"))
                    ? Directory.GetDirectories(Path.Combine(programFiles, "Java")).OrderByDescending(Path.GetFileName, StringComparer.OrdinalIgnoreCase)
                    : Array.Empty<string>());
                candidates.AddRange(Directory.Exists(Path.Combine(programFiles, "Eclipse Adoptium"))
                    ? Directory.GetDirectories(Path.Combine(programFiles, "Eclipse Adoptium")).OrderByDescending(Path.GetFileName, StringComparer.OrdinalIgnoreCase)
                    : Array.Empty<string>());
            }
        }
        else if(OperatingSystem.IsMacOS())
        {
            candidates.Add("/Applications/Android Studio.app/Contents/jbr/Contents/Home");
            candidates.AddRange(Directory.Exists("/Library/Java/JavaVirtualMachines")
                ? Directory.GetDirectories("/Library/Java/JavaVirtualMachines")
                    .OrderByDescending(Path.GetFileName, StringComparer.OrdinalIgnoreCase)
                    .Select(path => Path.Combine(path, "Contents", "Home"))
                : Array.Empty<string>());
        }
        else
        {
            candidates.Add("/usr/lib/jvm/default-java");
            candidates.AddRange(Directory.Exists("/usr/lib/jvm")
                ? Directory.GetDirectories("/usr/lib/jvm").OrderByDescending(Path.GetFileName, StringComparer.OrdinalIgnoreCase)
                : Array.Empty<string>());
        }

        var javaName = OperatingSystem.IsWindows() ? "java.exe" : "java";
        return candidates.FirstOrDefault(path => File.Exists(Path.Combine(path, "bin", javaName)));
    }

    private static string? LocateAndroidSdk()
    {
        foreach(var name in new[] { "ANDROID_HOME", "ANDROID_SDK_ROOT" })
        {
            var value = Environment.GetEnvironmentVariable(name);
            if(!string.IsNullOrWhiteSpace(value) && Directory.Exists(value))
            {
                return Path.GetFullPath(value);
            }
        }

        if(OperatingSystem.IsWindows())
        {
            var localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if(!string.IsNullOrWhiteSpace(localAppData))
            {
                var sdk = Path.Combine(localAppData, "Android", "Sdk");
                if(Directory.Exists(sdk))
                {
                    return sdk;
                }
            }
        }
        else if(OperatingSystem.IsMacOS())
        {
            var sdk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Library", "Android", "sdk");
            if(Directory.Exists(sdk))
            {
                return sdk;
            }
        }
        else
        {
            var sdk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Android", "Sdk");
            if(Directory.Exists(sdk))
            {
                return sdk;
            }
        }
        return null;
    }

    private static void PrependPath(ProcessStartInfo startInfo, string path)
    {
        if(!Directory.Exists(path))
        {
            return;
        }

        var key = startInfo.Environment.Keys.FirstOrDefault(key => key.Equals("PATH", StringComparison.OrdinalIgnoreCase)) ?? "PATH";
        var existing = startInfo.Environment.TryGetValue(key, out var value) ? value : string.Empty;
        startInfo.Environment[key] = string.IsNullOrWhiteSpace(existing)
            ? path
            : path + Path.PathSeparator + existing;
    }

    private static void RemoveEnvironmentVariable(ProcessStartInfo startInfo, string name)
    {
        var key = startInfo.Environment.Keys.FirstOrDefault(key => key.Equals(name, StringComparison.OrdinalIgnoreCase));
        if(key is not null)
        {
            startInfo.Environment.Remove(key);
        }
    }

    private static string QuoteCommandArgument(string argument)
    {
        if(argument.Length == 0)
        {
            return "\"\"";
        }
        return argument.Any(char.IsWhiteSpace) || argument.Contains('"')
            ? "\"" + argument.Replace("\"", "\\\"") + "\""
            : argument;
    }

    private static string LastLines(string text, int maxLines)
    {
        var lines = text.Replace("\r\n", "\n", StringComparison.Ordinal).Split('\n');
        if(lines.Length <= maxLines)
        {
            return text.TrimEnd();
        }
        return string.Join(Environment.NewLine, lines.Skip(lines.Length - maxLines)).TrimEnd();
    }

    private static void TryKill(Process process)
    {
        try
        {
            if(!process.HasExited)
            {
                process.Kill(entireProcessTree: true);
            }
        }
        catch
        {
            // Best effort cleanup after timeout.
        }
    }

    private static string AndroidAbi(string architecture)
    {
        return architecture.ToLowerInvariant() switch
        {
            "arm64" or "aarch64" or "arm64-v8a" => "arm64-v8a",
            "x64" or "x86_64" => "x86_64",
            "x86" or "i386" => "x86",
            "arm" or "armv7" or "armeabi-v7a" => "armeabi-v7a",
            _ => throw new ArgumentException($"Unsupported Android architecture: {architecture}"),
        };
    }

    private static (string[] Options, string[] Arguments) SplitRunArguments(string[] args)
    {
        var separatorIndex = Array.IndexOf(args, "--");
        if(separatorIndex < 0)
        {
            return (args, Array.Empty<string>());
        }
        return (args[..separatorIndex], args[(separatorIndex + 1)..]);
    }

    private static string[] NormalizeRunTargetArgument(string[] args)
    {
        if(args.Length == 0 || args[0].StartsWith("--", StringComparison.Ordinal))
        {
            return args;
        }

        return new[] { "--target", args[0] }.Concat(args.Skip(1)).ToArray();
    }

    private static string[] NormalizeTestTargetArguments(string[] args)
    {
        var valueOptions = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        {
            "--root", "--output", "--format", "--vscode-debugger", "--vscode-debuggers",
            "--target", "--category", "--categories", "--mode", "--platform", "--arch", "--rhi",
            "--apple-sdk", "--macos-deployment-target", "--ios-deployment-target",
            "--ios-bundle-identifier", "--ios-codesign-identity", "--ios-provisioning-profile",
            "--property", "--tag", "--exclude-tag", "--filter", "--jobs", "-j", "--timeout", "--junit",
        };
        var normalized = new List<string>(args.Length);
        for(var i = 0; i < args.Length; ++i)
        {
            var token = args[i];
            if(token.StartsWith("-", StringComparison.Ordinal))
            {
                normalized.Add(token);
                if(valueOptions.Contains(token) && i + 1 < args.Length)
                {
                    normalized.Add(args[++i]);
                }
                else if(token.StartsWith("--", StringComparison.Ordinal) &&
                    !token.Contains('=', StringComparison.Ordinal) &&
                    !IsKnownStandaloneOption(token) &&
                    i + 1 < args.Length &&
                    !args[i + 1].StartsWith("--", StringComparison.Ordinal))
                {
                    normalized.Add(args[++i]);
                }
                continue;
            }
            normalized.Add("--target");
            normalized.Add(token);
        }
        return normalized.ToArray();
    }

    private static bool IsKnownStandaloneOption(string option)
    {
        return option.ToLowerInvariant() is
            "--all" or "--force" or "--full" or "--static" or "--shared" or
            "--list" or "--no-build" or "--fail-fast" or "--verbose";
    }

    private static void PrintUsage()
    {
        Console.WriteLine("Usage: lunabuild <inspect|generate|build|clean|install|run|test|package> [options]");
        Console.WriteLine();
        Console.WriteLine("Options:");
        Console.WriteLine("  --root <path>       Host project root. Defaults to auto-discovery.");
        Console.WriteLine("  --output <path>     Graph output path for generate, optional dump for build, or JUnit path for test.");
        Console.WriteLine("  --format <name>     rules, json, compile_commands, vs2022, vscode, or xcode.");
        Console.WriteLine("  --vscode-debugger <name>");
        Console.WriteLine("                       VSCode launch debugger: cppvsdbg, cppdbg, or lldb-dap. Can repeat or use commas.");
        Console.WriteLine("  --target <name>     Select a host target, or use <Project>.<Target> for an imported target.");
        Console.WriteLine("                      Repeatable or comma-separated for `test`.");
        Console.WriteLine("  --all               Select all discovered targets.");
        Console.WriteLine("  --category <name>   Filter all-target operations by Engine, Tests, Examples, or Tools. Can repeat or use commas.");
        Console.WriteLine("  --force             Force build actions to run even when up to date.");
        Console.WriteLine("  --full              Clean the whole build/LunaBuild directory.");
        Console.WriteLine("  --mode <name>       Debug, Profile, or Release. Default: Debug.");
        Console.WriteLine("  --platform <name>   Windows, MacOS, Linux, Android, or IOS. Default: host.");
        Console.WriteLine("  --arch <name>       Architecture string. Default: host architecture.");
        Console.WriteLine("  --rhi <name>        D3D12, Vulkan, or Metal. Default: platform default.");
        Console.WriteLine("  --static            Generate static target configuration.");
        Console.WriteLine("  --apple-sdk <name>  Apple SDK name for iOS builds: iphoneos or iphonesimulator.");
        Console.WriteLine("  --macos-deployment-target <version>");
        Console.WriteLine("                      Minimum macOS deployment target version. Default: 12.0.");
        Console.WriteLine("  --ios-deployment-target <version>");
        Console.WriteLine("                      Minimum iOS deployment target version. Default: 13.0.");
        Console.WriteLine("  --ios-bundle-identifier <id>");
        Console.WriteLine("                      Override the target-declared iOS bundle identifier while packaging.");
        Console.WriteLine("  --ios-codesign-identity <identity>");
        Console.WriteLine("                      Code signing identity for iOS app bundles. Use none to skip signing.");
        Console.WriteLine("  --ios-provisioning-profile <file>");
        Console.WriteLine("                      Provisioning profile to embed in iOS app bundles.");
        Console.WriteLine("  --property <k=v>    Set one project-defined build property.");
        Console.WriteLine("  --<property>        Set one project-defined boolean property to true.");
        Console.WriteLine();
        Console.WriteLine("Run:");
        Console.WriteLine("  lunabuild run --target <name> -- [program arguments]");
        Console.WriteLine("  lunabuild run <name> -- [program arguments]");
        Console.WriteLine();
        Console.WriteLine("Test:");
        Console.WriteLine("  lunabuild test [target...] [options] -- [test arguments]");
        Console.WriteLine("  --tag <tags>        Include test targets matching any tag. Can repeat or use commas.");
        Console.WriteLine("  --exclude-tag <tags>");
        Console.WriteLine("                      Exclude test targets matching any tag. Can repeat or use commas.");
        Console.WriteLine("  --filter <pattern>  Forward --filter <pattern> to each test executable.");
        Console.WriteLine("  --jobs, -j <N>      Maximum test executables to run concurrently. Default: 1.");
        Console.WriteLine("  --timeout <sec>     Per-target timeout in seconds (0 = infinite). Default: 120.");
        Console.WriteLine("  --list              List matching test targets without building or running.");
        Console.WriteLine("  --no-build          Run existing test binaries without invoking the build.");
        Console.WriteLine("  --fail-fast         Stop launching remaining test targets after first failure.");
        Console.WriteLine("  --junit <path>      Write merged JUnit XML report to <path>.");
        Console.WriteLine("  --verbose           Print stdout/stderr even for passing test targets.");
        Console.WriteLine();
        Console.WriteLine("Package:");
        Console.WriteLine("  lunabuild package <name> --platform MacOS --arch arm64 [--output <app-or-dir>]");
        Console.WriteLine("  lunabuild package <name> --platform Android --arch arm64-v8a [--output <apk-or-dir>]");
        Console.WriteLine("  lunabuild package <name> --platform IOS --arch arm64 [--static] [--output <app-ipa-or-dir>]");
    }

    private sealed record AndroidPackageResult(int NativeLibrariesCopied, string ApkPath);

    private sealed record MacOSPackageResult(string AppPath, bool Signed);

    private sealed record CliProcessResult(int ExitCode, string Output);

    private sealed record IOSPackagePaths(string AppPath, string? IpaPath);

    private sealed record IOSPackageResult(string AppPath, string? IpaPath, bool Signed);

    private sealed record IOSProvisioningProfile(
        string Path,
        string? Name,
        string? Uuid,
        string? TeamIdentifier,
        string? ApplicationIdentifier,
        XElement Entitlements);

    private static string DisplayBuildPropertyValue(BuildPropertyValue property)
    {
        return IsSensitiveBuildProperty(property.Name) ? "<redacted>" : property.Value;
    }

    private static bool IsSensitiveBuildProperty(string name)
    {
        return name.Contains("codesign", StringComparison.OrdinalIgnoreCase) ||
            name.Contains("provisioning_profile", StringComparison.OrdinalIgnoreCase) ||
            name.Contains("bundle_identifier", StringComparison.OrdinalIgnoreCase);
    }

    private sealed record BuildContext(
        BuildWorkspace Workspace,
        BuildOptions BuildOptions,
        IReadOnlyList<BuildTargetDefinition> Targets,
        BuildProjectDefinition Project,
        BuildSession Session);
}

internal sealed class CommandLineOptions
{
    public string? RootDirectory { get; private init; }

    public string? OutputPath { get; private init; }

    public string? TargetName { get; private init; }

    public IReadOnlyList<string> TargetNames { get; private init; } = Array.Empty<string>();

    public IReadOnlyList<string> IncludeTags { get; private init; } = Array.Empty<string>();

    public IReadOnlyList<string> ExcludeTags { get; private init; } = Array.Empty<string>();

    public string? TestFilter { get; private init; }

    public int Jobs { get; private init; } = 1;

    public int TimeoutSeconds { get; private init; } = 120;

    public bool ListOnly { get; private init; }

    public bool NoBuild { get; private init; }

    public bool FailFast { get; private init; }

    public string? JUnitOutputPath { get; private init; }

    public bool Verbose { get; private init; }

    public bool HasTestOnlyOptions { get; private init; }

    public bool AllTargets { get; private init; }

    public IReadOnlyList<BuildTargetCategory> TargetCategories { get; private init; } = Array.Empty<BuildTargetCategory>();

    public bool ForceRebuild { get; private init; }

    public bool FullClean { get; private init; }

    public BuildGraphOutputFormat? OutputFormat { get; private init; }

    public BuildMode? Mode { get; private init; }

    public BuildPlatform? Platform { get; private init; }

    public string? Architecture { get; private init; }

    public RhiApi? RhiApi { get; private init; }

    public bool? Shared { get; private init; }

    public IReadOnlyList<VSCodeDebuggerType> VSCodeDebuggerTypes { get; private init; } = Array.Empty<VSCodeDebuggerType>();

    public string? AppleSdkName { get; private init; }

    public string? MacOSDeploymentTarget { get; private init; }

    public string? IOSDeploymentTarget { get; private init; }

    public string? IOSBundleIdentifier { get; private init; }

    public string? IOSCodeSignIdentity { get; private init; }

    public string? IOSProvisioningProfile { get; private init; }

    public IReadOnlyDictionary<string, string?> ProjectPropertyOverrides { get; private init; } = new Dictionary<string, string?>(StringComparer.OrdinalIgnoreCase);

    public static CommandLineOptions Parse(string[] args)
    {
        var options = new MutableOptions();
        for(var i = 0; i < args.Length; ++i)
        {
            switch(args[i])
            {
                case "--root":
                    options.RootDirectory = RequireValue(args, ref i, "--root");
                    break;
                case "--output":
                    options.OutputPath = RequireValue(args, ref i, "--output");
                    break;
                case "--format":
                    options.OutputFormat = ParseOutputFormat(RequireValue(args, ref i, "--format"));
                    break;
                case "--vscode-debugger":
                case "--vscode-debuggers":
                    foreach(var debugger in ParseVSCodeDebuggers(RequireValue(args, ref i, args[i])))
                    {
                        options.VSCodeDebuggerTypes.Add(debugger);
                    }
                    break;
                case "--target":
                    foreach(var target in ParseList(RequireValue(args, ref i, "--target")))
                    {
                        options.TargetNames.Add(target);
                    }
                    break;
                case "--tag":
                    options.HasTestOnlyOptions = true;
                    foreach(var tag in ParseList(RequireValue(args, ref i, "--tag")))
                    {
                        options.IncludeTags.Add(tag);
                    }
                    break;
                case "--exclude-tag":
                    options.HasTestOnlyOptions = true;
                    foreach(var tag in ParseList(RequireValue(args, ref i, "--exclude-tag")))
                    {
                        options.ExcludeTags.Add(tag);
                    }
                    break;
                case "--filter":
                    options.HasTestOnlyOptions = true;
                    options.TestFilter = RequireValue(args, ref i, "--filter");
                    break;
                case "--jobs":
                case "-j":
                    options.HasTestOnlyOptions = true;
                    options.Jobs = ParseInt(RequireValue(args, ref i, args[i]), args[i], minValue: 1);
                    break;
                case "--timeout":
                    options.HasTestOnlyOptions = true;
                    options.TimeoutSeconds = ParseInt(RequireValue(args, ref i, "--timeout"), "--timeout", minValue: 0);
                    break;
                case "--list":
                    options.HasTestOnlyOptions = true;
                    options.ListOnly = true;
                    break;
                case "--no-build":
                    options.HasTestOnlyOptions = true;
                    options.NoBuild = true;
                    break;
                case "--fail-fast":
                    options.HasTestOnlyOptions = true;
                    options.FailFast = true;
                    break;
                case "--junit":
                    options.HasTestOnlyOptions = true;
                    options.JUnitOutputPath = RequireValue(args, ref i, "--junit");
                    break;
                case "--verbose":
                    options.HasTestOnlyOptions = true;
                    options.Verbose = true;
                    break;
                case "--all":
                    options.AllTargets = true;
                    break;
                case "--category":
                case "--categories":
                    foreach(var category in ParseCategories(RequireValue(args, ref i, args[i])))
                    {
                        options.TargetCategories.Add(category);
                    }
                    break;
                case "--force":
                    options.ForceRebuild = true;
                    break;
                case "--full":
                    options.FullClean = true;
                    break;
                case "--mode":
                    options.Mode = ParseEnum<BuildMode>(RequireValue(args, ref i, "--mode"), "--mode");
                    break;
                case "--platform":
                    options.Platform = ParseEnum<BuildPlatform>(RequireValue(args, ref i, "--platform"), "--platform");
                    break;
                case "--arch":
                    options.Architecture = RequireValue(args, ref i, "--arch");
                    break;
                case "--rhi":
                    options.RhiApi = ParseEnum<RhiApi>(RequireValue(args, ref i, "--rhi"), "--rhi");
                    break;
                case "--static":
                    options.Shared = false;
                    break;
                case "--shared":
                    options.Shared = true;
                    break;
                case "--apple-sdk":
                    options.AppleSdkName = RequireValue(args, ref i, "--apple-sdk");
                    break;
                case "--macos-deployment-target":
                    options.MacOSDeploymentTarget = RequireValue(args, ref i, "--macos-deployment-target");
                    break;
                case "--ios-deployment-target":
                    options.IOSDeploymentTarget = RequireValue(args, ref i, "--ios-deployment-target");
                    break;
                case "--ios-bundle-identifier":
                    options.IOSBundleIdentifier = RequireValue(args, ref i, "--ios-bundle-identifier");
                    break;
                case "--ios-codesign-identity":
                    options.IOSCodeSignIdentity = RequireValue(args, ref i, "--ios-codesign-identity");
                    break;
                case "--ios-provisioning-profile":
                    options.IOSProvisioningProfile = RequireValue(args, ref i, "--ios-provisioning-profile");
                    break;
                case "--property":
                    AddProjectProperty(options.ProjectPropertyOverrides, RequireValue(args, ref i, "--property"));
                    break;
                default:
                    if(args[i].StartsWith("--", StringComparison.Ordinal))
                    {
                        AddProjectProperty(options.ProjectPropertyOverrides, ParseProjectPropertyOption(args, ref i));
                        break;
                    }
                    throw new ArgumentException($"Unknown option: {args[i]}");
            }
        }
        if(options.AllTargets && options.TargetNames.Count > 0)
        {
            throw new ArgumentException("--all cannot be combined with --target.");
        }
        if(options.TargetCategories.Count > 0 && options.TargetNames.Count > 0)
        {
            throw new ArgumentException("--category cannot be combined with --target.");
        }
        return options.ToImmutable();
    }

    public void ValidateNonTestCommand(string command)
    {
        if(HasTestOnlyOptions)
        {
            throw new ArgumentException($"Test-only options (--tag, --exclude-tag, --filter, --jobs, --timeout, --list, --no-build, --fail-fast, --junit, --verbose) cannot be used with `{command}`.");
        }
        if(TargetNames.Count > 1)
        {
            throw new ArgumentException($"Command `{command}` accepts at most one --target.");
        }
    }

    public BuildOptions ToBuildOptions(BuildProjectDefinition projectDefinition)
    {
        var defaults = BuildOptions.HostDefault();
        var platform = Platform ?? defaults.Platform;
        var architecture = Architecture ?? defaults.Architecture;
        ValidatePlatformArchitecture(platform, architecture);
        var properties = projectDefinition.ResolveProperties(ProjectPropertyOverrides);
        var appleOptions = defaults.Apple with
        {
            SdkName = AppleSdkName ?? defaults.Apple.SdkName,
            MacOSDeploymentTarget = MacOSDeploymentTarget ?? defaults.Apple.MacOSDeploymentTarget,
            IOSDeploymentTarget = IOSDeploymentTarget ?? defaults.Apple.IOSDeploymentTarget,
            IOSBundleIdentifier = IOSBundleIdentifier ?? defaults.Apple.IOSBundleIdentifier,
            IOSCodeSignIdentity = IOSCodeSignIdentity ?? defaults.Apple.IOSCodeSignIdentity,
            IOSProvisioningProfile = IOSProvisioningProfile ?? defaults.Apple.IOSProvisioningProfile,
        };
        return defaults with
        {
            Mode = Mode ?? defaults.Mode,
            Platform = platform,
            Architecture = architecture,
            Shared = Shared ?? defaults.Shared,
            RhiApi = RhiApi ?? DefaultRhiApi(platform),
            Apple = appleOptions,
            Properties = properties,
        };
    }

    public VSCodeLaunchOptions? ToVSCodeLaunchOptions()
    {
        return VSCodeDebuggerTypes.Count == 0
            ? null
            : new VSCodeLaunchOptions(VSCodeDebuggerTypes);
    }

    private static ProjectPropertyOverride ParseProjectPropertyOption(string[] args, ref int index)
    {
        var token = args[index][2..];
        var equalsIndex = token.IndexOf('=');
        if(equalsIndex >= 0)
        {
            return new ProjectPropertyOverride(token[..equalsIndex], token[(equalsIndex + 1)..]);
        }
        if(index + 1 < args.Length && !args[index + 1].StartsWith("--", StringComparison.Ordinal))
        {
            ++index;
            return new ProjectPropertyOverride(token, args[index]);
        }
        return new ProjectPropertyOverride(token, null);
    }

    private static void AddProjectProperty(IDictionary<string, string?> properties, string value)
    {
        var equalsIndex = value.IndexOf('=');
        if(equalsIndex < 0)
        {
            properties[value] = null;
            return;
        }
        properties[value[..equalsIndex]] = value[(equalsIndex + 1)..];
    }

    private static void AddProjectProperty(IDictionary<string, string?> properties, ProjectPropertyOverride property)
    {
        properties[property.Name] = property.Value;
    }

    private static RhiApi DefaultRhiApi(BuildPlatform platform)
    {
        return platform switch
        {
            BuildPlatform.Windows => LunaBuild.Core.RhiApi.D3D12,
            BuildPlatform.MacOS or BuildPlatform.IOS => LunaBuild.Core.RhiApi.Metal,
            _ => LunaBuild.Core.RhiApi.Vulkan,
        };
    }

    private static void ValidatePlatformArchitecture(BuildPlatform platform, string architecture)
    {
        if(string.IsNullOrWhiteSpace(architecture))
        {
            throw new ArgumentException("Architecture cannot be empty.");
        }
    }

    private static string RequireValue(string[] args, ref int index, string optionName)
    {
        if(index + 1 >= args.Length)
        {
            throw new ArgumentException($"{optionName} requires a value.");
        }
        ++index;
        return args[index];
    }

    private static T ParseEnum<T>(string value, string optionName)
        where T : struct
    {
        if(Enum.TryParse<T>(value, ignoreCase: true, out var parsed))
        {
            return parsed;
        }
        throw new ArgumentException($"{optionName} has invalid value: {value}");
    }

    private static int ParseInt(string value, string optionName, int minValue)
    {
        if(int.TryParse(value, out var parsed) && parsed >= minValue)
        {
            return parsed;
        }
        throw new ArgumentException($"{optionName} has invalid value: {value} (expected integer >= {minValue}).");
    }

    private static IEnumerable<string> ParseList(string value)
    {
        return value.Split(new[] { ',', ';' }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
    }

    private static IEnumerable<BuildTargetCategory> ParseCategories(string value)
    {
        foreach(var part in value.Split(new[] { ',', ';' }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            yield return ParseEnum<BuildTargetCategory>(part, "--category");
        }
    }

    private static IEnumerable<VSCodeDebuggerType> ParseVSCodeDebuggers(string value)
    {
        foreach(var part in value.Split(new[] { ',', ';' }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            yield return VSCodeDebuggerType.Parse(part);
        }
    }

    private static BuildGraphOutputFormat ParseOutputFormat(string value)
    {
        return value.Replace("-", "_").ToLowerInvariant() switch
        {
            "rules" => BuildGraphOutputFormat.Rules,
            "json" => BuildGraphOutputFormat.Json,
            "compile_commands" => BuildGraphOutputFormat.CompileCommands,
            "compilecommands" => BuildGraphOutputFormat.CompileCommands,
            "vs2022" => BuildGraphOutputFormat.Vs2022,
            "vscode" => BuildGraphOutputFormat.Vscode,
            "xcode" => BuildGraphOutputFormat.Xcode,
            "xcodeproj" => BuildGraphOutputFormat.Xcode,
            _ => throw new ArgumentException($"--format has invalid value: {value}"),
        };
    }

    private sealed class MutableOptions
    {
        public string? RootDirectory { get; set; }
        public string? OutputPath { get; set; }
        public List<string> TargetNames { get; } = new();
        public List<string> IncludeTags { get; } = new();
        public List<string> ExcludeTags { get; } = new();
        public string? TestFilter { get; set; }
        public int Jobs { get; set; } = 1;
        public int TimeoutSeconds { get; set; } = 120;
        public bool ListOnly { get; set; }
        public bool NoBuild { get; set; }
        public bool FailFast { get; set; }
        public string? JUnitOutputPath { get; set; }
        public bool Verbose { get; set; }
        public bool HasTestOnlyOptions { get; set; }
        public bool AllTargets { get; set; }
        public List<BuildTargetCategory> TargetCategories { get; } = new();
        public bool ForceRebuild { get; set; }
        public bool FullClean { get; set; }
        public BuildGraphOutputFormat? OutputFormat { get; set; }
        public BuildMode? Mode { get; set; }
        public BuildPlatform? Platform { get; set; }
        public string? Architecture { get; set; }
        public RhiApi? RhiApi { get; set; }
        public bool? Shared { get; set; }
        public List<VSCodeDebuggerType> VSCodeDebuggerTypes { get; } = new();

        public string? AppleSdkName { get; set; }
        public string? MacOSDeploymentTarget { get; set; }
        public string? IOSDeploymentTarget { get; set; }
        public string? IOSBundleIdentifier { get; set; }
        public string? IOSCodeSignIdentity { get; set; }
        public string? IOSProvisioningProfile { get; set; }
        public Dictionary<string, string?> ProjectPropertyOverrides { get; } = new(StringComparer.OrdinalIgnoreCase);

        public CommandLineOptions ToImmutable()
        {
            var distinctTargets = TargetNames.Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
            return new CommandLineOptions
            {
                RootDirectory = RootDirectory,
                OutputPath = OutputPath,
                TargetName = distinctTargets.Length > 0 ? distinctTargets[0] : null,
                TargetNames = distinctTargets,
                IncludeTags = IncludeTags.Distinct(StringComparer.OrdinalIgnoreCase).ToArray(),
                ExcludeTags = ExcludeTags.Distinct(StringComparer.OrdinalIgnoreCase).ToArray(),
                TestFilter = TestFilter,
                Jobs = Jobs,
                TimeoutSeconds = TimeoutSeconds,
                ListOnly = ListOnly,
                NoBuild = NoBuild,
                FailFast = FailFast,
                JUnitOutputPath = JUnitOutputPath,
                Verbose = Verbose,
                HasTestOnlyOptions = HasTestOnlyOptions,
                AllTargets = AllTargets,
                TargetCategories = TargetCategories.Distinct().OrderBy(category => category.ToString(), StringComparer.Ordinal).ToArray(),
                ForceRebuild = ForceRebuild,
                FullClean = FullClean,
                OutputFormat = OutputFormat,
                Mode = Mode,
                Platform = Platform,
                Architecture = Architecture,
                RhiApi = RhiApi,
                Shared = Shared,
                VSCodeDebuggerTypes = VSCodeDebuggerTypes.Distinct().ToArray(),
                AppleSdkName = AppleSdkName,
                MacOSDeploymentTarget = MacOSDeploymentTarget,
                IOSDeploymentTarget = IOSDeploymentTarget,
                IOSBundleIdentifier = IOSBundleIdentifier,
                IOSCodeSignIdentity = IOSCodeSignIdentity,
                IOSProvisioningProfile = IOSProvisioningProfile,
                ProjectPropertyOverrides = new Dictionary<string, string?>(ProjectPropertyOverrides, StringComparer.OrdinalIgnoreCase),
            };
        }
    }

    private sealed record ProjectPropertyOverride(string Name, string? Value);
}

internal enum BuildGraphOutputFormat
{
    Rules,
    Json,
    CompileCommands,
    Vs2022,
    Vscode,
    Xcode,
}
