namespace LunaBuild.Core;

public abstract class TargetRules
{
    private readonly List<string> _dependencies = new();
    private readonly List<string> _sourcePatterns = new();
    private readonly List<string> _excludedSourcePatterns = new();
    private readonly List<string> _headerPatterns = new();
    private readonly List<string> _metaHeaderPatterns = new();
    private readonly List<string> _includeDirectories = new();
    private readonly List<string> _publicIncludeDirectories = new();
    private readonly List<string> _defines = new();
    private readonly List<string> _publicDefines = new();
    private readonly List<string> _undefines = new();
    private readonly List<string> _publicUndefines = new();
    private readonly List<string> _linkLibraryFiles = new();
    private readonly List<string> _systemLibraries = new();
    private readonly List<string> _frameworks = new();
    private readonly List<string> _runtimeFilePatterns = new();
    private readonly List<string> _requiredFiles = new();
    private readonly List<string> _appleBundleResourcePatterns = new();
    private readonly List<EmbeddedHeaderRule> _embeddedHeaders = new();
    private readonly List<ShaderRule> _shaders = new();
    private readonly HashSet<BuildPlatform> _supportedPlatforms = new();
    private readonly List<string> _tags = new();
    private BuildWorkspace? _currentWorkspace;
    private BuildOptions? _currentOptions;
    private string? _msvcRuntimeLibrary;
    private bool _enableMsvcUtf8 = true;
    private bool _enableRtti = true;
    private string? _appleBundleIdentifier;
    private string? _appleBundleDisplayName;
    private string? _appleInfoPlistFile;
    private string? _appleEntitlementsFile;
    private DotNetProjectRule? _dotNetProject;

    protected TargetRules(string name, string targetDirectory, string rulesPath)
    {
        Name = name;
        TargetDirectory = targetDirectory;
        RulesPath = rulesPath;
    }

    public string Name { get; }

    public string TargetDirectory { get; }

    public string RulesPath { get; }

    public BuildTargetKind Kind { get; protected set; } = BuildTargetKind.SharedLibrary;

    public BuildTargetCategory Category { get; protected set; } = BuildTargetCategory.Engine;

    protected BuildWorkspace Workspace => _currentWorkspace ?? throw new InvalidOperationException("TargetRules workspace is only available during Configure/ToDefinition.");

    protected BuildOptions Options => _currentOptions ?? throw new InvalidOperationException("TargetRules options are only available during Configure/ToDefinition.");

    protected BuildPlatform Platform => Options.Platform;

    protected string Architecture => Options.Architecture;

    protected RhiApi RhiApi => Options.RhiApi;

    protected string ProjectProperty(string name)
    {
        return Options.Properties.GetString(name);
    }

    protected bool ProjectBoolProperty(string name)
    {
        return Options.Properties.GetBoolean(name);
    }

    protected string? ProjectOption(string name)
    {
        return Options.Properties.TryGetString(name, out var value) ? value : null;
    }

    protected bool ProjectBoolOption(string name, bool defaultValue = false)
    {
        return Options.Properties.TryGetBoolean(name, out var value) ? value : defaultValue;
    }

    public bool SupportsPlatform(BuildPlatform platform)
    {
        return _supportedPlatforms.Count == 0 || _supportedPlatforms.Contains(platform);
    }

    protected void SupportedPlatforms(params BuildPlatform[] platforms)
    {
        foreach(var platform in platforms)
        {
            _supportedPlatforms.Add(platform);
        }
    }

    protected void Tags(params string[] tags)
    {
        foreach(var tag in tags)
        {
            if(string.IsNullOrWhiteSpace(tag))
            {
                throw new ArgumentException($"Target `{Name}` declares an empty tag.", nameof(tags));
            }
            _tags.Add(tag.Trim());
        }
    }

    protected void DependsOn(params string[] targetNames)
    {
        _dependencies.AddRange(targetNames);
    }

    protected void Sources(params string[] patterns)
    {
        _sourcePatterns.AddRange(patterns);
    }

    protected void ExcludeSources(params string[] patterns)
    {
        _excludedSourcePatterns.AddRange(patterns);
    }

    protected void Headers(params string[] patterns)
    {
        _headerPatterns.AddRange(patterns);
    }

    protected void MetaHeaders(params string[] patterns)
    {
        _metaHeaderPatterns.AddRange(patterns);
    }

    protected void IncludeDirectories(params string[] directories)
    {
        _includeDirectories.AddRange(directories);
    }

    protected void PublicIncludeDirectories(params string[] directories)
    {
        _publicIncludeDirectories.AddRange(directories);
    }

    protected void Defines(params string[] defines)
    {
        _defines.AddRange(defines);
    }

    protected void PublicDefines(params string[] defines)
    {
        _publicDefines.AddRange(defines);
    }

    protected void Undefines(params string[] undefines)
    {
        _undefines.AddRange(undefines);
    }

    protected void PublicUndefines(params string[] undefines)
    {
        _publicUndefines.AddRange(undefines);
    }

    protected void Packages(params string[] packageNames)
    {
        throw new InvalidOperationException(
            $"Target `{Name}` uses Packages(...), but LunaBuild no longer manages packages. Declare an external target and use DependsOn(...) instead.");
    }

    protected void LinkLibraryFiles(params string[] files)
    {
        _linkLibraryFiles.AddRange(files);
    }

    protected void SystemLibraries(params string[] libraries)
    {
        _systemLibraries.AddRange(libraries);
    }

    protected void Frameworks(params string[] frameworks)
    {
        _frameworks.AddRange(frameworks);
    }

    protected void MsvcRuntimeLibrary(string runtimeLibrary)
    {
        _msvcRuntimeLibrary = runtimeLibrary;
    }

    protected void MsvcUtf8(bool enabled)
    {
        _enableMsvcUtf8 = enabled;
    }

    protected void Rtti(bool enabled)
    {
        _enableRtti = enabled;
    }

    protected void DotNetProject(string projectFile, string outputFile)
    {
        _dotNetProject = new DotNetProjectRule(projectFile, outputFile);
    }

    protected void RuntimeFiles(params string[] patterns)
    {
        _runtimeFilePatterns.AddRange(patterns);
    }

    protected void RequiredFiles(params string[] files)
    {
        _requiredFiles.AddRange(files);
    }

    protected void AppleBundle(string bundleIdentifier, string? displayName = null)
    {
        _appleBundleIdentifier = bundleIdentifier;
        _appleBundleDisplayName = displayName;
    }

    protected void AppleInfoPlist(string file)
    {
        _appleInfoPlistFile = file;
    }

    protected void AppleEntitlements(string file)
    {
        _appleEntitlementsFile = file;
    }

    protected void AppleBundleResources(params string[] patterns)
    {
        _appleBundleResourcePatterns.AddRange(patterns);
    }

    protected void EmbeddedHeader(string sourceFile, string headerFile, string dataSymbol, string sizeSymbol)
    {
        _embeddedHeaders.Add(new EmbeddedHeaderRule(sourceFile, headerFile, dataSymbol, sizeSymbol));
    }

    protected void Shader(string sourceFile, string stage, string entryPoint)
    {
        _shaders.Add(new ShaderRule(sourceFile, stage, entryPoint));
    }

    protected virtual void Configure(BuildWorkspace workspace, BuildOptions options)
    {
    }

    public virtual BuildTargetDefinition ToDefinition(
        BuildWorkspace workspace,
        BuildOptions options,
        string? projectName = null,
        string? configurationId = null,
        bool isHostProject = true)
    {
        var state = CaptureState();
        _currentWorkspace = workspace;
        _currentOptions = options;
        try
        {
            Configure(workspace, options);

            var directory = workspace.ResolveRepositoryPath(TargetDirectory);
            var excludedSources = TargetPatternExpander.ExpandPatterns(directory, _excludedSourcePatterns)
                .ToHashSet(StringComparer.OrdinalIgnoreCase);
            return new BuildTargetDefinition(
                Name: Name,
                Directory: directory,
                ScriptPath: workspace.ResolveRepositoryPath(RulesPath),
                Dependencies: _dependencies.Distinct(StringComparer.OrdinalIgnoreCase).Order(StringComparer.OrdinalIgnoreCase).ToArray(),
                SourceFiles: TargetPatternExpander.ExpandPatterns(directory, _sourcePatterns)
                    .Where(source => !excludedSources.Contains(source))
                    .ToArray(),
                HeaderFiles: TargetPatternExpander.ExpandPatterns(directory, _headerPatterns),
                MetaHeaderFiles: TargetPatternExpander.ExpandPatterns(directory, _metaHeaderPatterns),
                IncludeDirectories: _includeDirectories
                    .Select(includeDirectory => ResolveTargetPath(workspace, TargetDirectory, includeDirectory))
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                PublicIncludeDirectories: _publicIncludeDirectories
                    .Select(includeDirectory => ResolveTargetPath(workspace, TargetDirectory, includeDirectory))
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                Defines: _defines
                    .Distinct(StringComparer.Ordinal)
                    .Order(StringComparer.Ordinal)
                    .ToArray(),
                PublicDefines: _publicDefines
                    .Distinct(StringComparer.Ordinal)
                    .Order(StringComparer.Ordinal)
                    .ToArray(),
                Undefines: _undefines
                    .Distinct(StringComparer.Ordinal)
                    .Order(StringComparer.Ordinal)
                    .ToArray(),
                PublicUndefines: _publicUndefines
                    .Distinct(StringComparer.Ordinal)
                    .Order(StringComparer.Ordinal)
                    .ToArray(),
                LinkLibraryFiles: _linkLibraryFiles
                    .Select(file => ResolveTargetPath(workspace, TargetDirectory, file))
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                SystemLibraries: _systemLibraries
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                Frameworks: _frameworks
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                RuntimeFiles: Kind == BuildTargetKind.External
                    ? _runtimeFilePatterns
                        .Select(file => ResolveTargetPath(workspace, TargetDirectory, file))
                        .Distinct(StringComparer.OrdinalIgnoreCase)
                        .Order(StringComparer.OrdinalIgnoreCase)
                        .ToArray()
                    : TargetPatternExpander.ExpandPatterns(directory, _runtimeFilePatterns),
                RequiredFiles: _requiredFiles
                    .Select(file => ResolveTargetPath(workspace, TargetDirectory, file))
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                AppleBundleIdentifier: _appleBundleIdentifier,
                AppleBundleDisplayName: _appleBundleDisplayName,
                AppleInfoPlistFile: _appleInfoPlistFile is null
                    ? null
                    : ResolveTargetPath(workspace, TargetDirectory, _appleInfoPlistFile),
                AppleEntitlementsFile: _appleEntitlementsFile is null
                    ? null
                    : ResolveTargetPath(workspace, TargetDirectory, _appleEntitlementsFile),
                AppleBundleResources: TargetPatternExpander.ExpandPatterns(directory, _appleBundleResourcePatterns),
                EmbeddedHeaders: _embeddedHeaders
                    .Select(header => new BuildEmbeddedHeaderDefinition(
                        workspace.ResolveRepositoryPath(Path.Combine(TargetDirectory, header.SourceFile)),
                        header.HeaderFile,
                        header.DataSymbol,
                        header.SizeSymbol))
                    .Distinct()
                    .OrderBy(header => header.HeaderFile, StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                Shaders: _shaders
                    .Select(shader => new BuildShaderDefinition(
                        workspace.ResolveRepositoryPath(Path.Combine(TargetDirectory, shader.SourceFile)),
                        shader.Stage,
                        shader.EntryPoint))
                    .Distinct()
                    .OrderBy(shader => shader.SourceFile, StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                Kind: Kind,
                Category: Category,
                Tags: _tags
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .Order(StringComparer.OrdinalIgnoreCase)
                    .ToArray(),
                MsvcRuntimeLibrary: _msvcRuntimeLibrary,
                EnableMsvcUtf8: _enableMsvcUtf8,
                EnableRtti: _enableRtti,
                DotNetProjectFile: _dotNetProject is null
                    ? null
                    : workspace.ResolveRepositoryPath(Path.Combine(TargetDirectory, _dotNetProject.ProjectFile)),
                DotNetOutputFile: _dotNetProject is null
                    ? null
                    : workspace.ResolveRepositoryPath(Path.Combine(TargetDirectory, _dotNetProject.OutputFile)),
                ProjectName: projectName ?? string.Empty,
                QualifiedName: projectName is null ? Name : projectName + "." + Name,
                ProjectRootDirectory: workspace.RootDirectory,
                ProjectBuildDirectory: workspace.BuildDirectory,
                ConfigurationId: configurationId ?? ProjectConfigurationIdentity.Create(options),
                Options: options,
                IsHostProject: isHostProject);
        }
        finally
        {
            RestoreState(state);
            _currentWorkspace = null;
            _currentOptions = null;
        }
    }

    private static string ResolveTargetPath(BuildWorkspace workspace, string targetDirectory, string path)
    {
        return Path.IsPathRooted(path)
            ? Path.GetFullPath(path)
            : workspace.ResolveRepositoryPath(Path.Combine(targetDirectory, path));
    }

    private TargetRuleState CaptureState()
    {
        return new TargetRuleState(
            Dependencies: _dependencies.Count,
            SourcePatterns: _sourcePatterns.Count,
            ExcludedSourcePatterns: _excludedSourcePatterns.Count,
            HeaderPatterns: _headerPatterns.Count,
            MetaHeaderPatterns: _metaHeaderPatterns.Count,
            IncludeDirectories: _includeDirectories.Count,
            PublicIncludeDirectories: _publicIncludeDirectories.Count,
            Defines: _defines.Count,
            PublicDefines: _publicDefines.Count,
            Undefines: _undefines.Count,
            PublicUndefines: _publicUndefines.Count,
            LinkLibraryFiles: _linkLibraryFiles.Count,
            SystemLibraries: _systemLibraries.Count,
            Frameworks: _frameworks.Count,
            RuntimeFilePatterns: _runtimeFilePatterns.Count,
            RequiredFiles: _requiredFiles.Count,
            AppleBundleResourcePatterns: _appleBundleResourcePatterns.Count,
            EmbeddedHeaders: _embeddedHeaders.Count,
            Shaders: _shaders.Count,
            SupportedPlatforms: _supportedPlatforms.ToArray(),
            Tags: _tags.Count,
            Category: Category,
            MsvcRuntimeLibrary: _msvcRuntimeLibrary,
            EnableMsvcUtf8: _enableMsvcUtf8,
            EnableRtti: _enableRtti,
            AppleBundleIdentifier: _appleBundleIdentifier,
            AppleBundleDisplayName: _appleBundleDisplayName,
            AppleInfoPlistFile: _appleInfoPlistFile,
            AppleEntitlementsFile: _appleEntitlementsFile,
            DotNetProject: _dotNetProject);
    }

    private void RestoreState(TargetRuleState state)
    {
        Truncate(_dependencies, state.Dependencies);
        Truncate(_sourcePatterns, state.SourcePatterns);
        Truncate(_excludedSourcePatterns, state.ExcludedSourcePatterns);
        Truncate(_headerPatterns, state.HeaderPatterns);
        Truncate(_metaHeaderPatterns, state.MetaHeaderPatterns);
        Truncate(_includeDirectories, state.IncludeDirectories);
        Truncate(_publicIncludeDirectories, state.PublicIncludeDirectories);
        Truncate(_defines, state.Defines);
        Truncate(_publicDefines, state.PublicDefines);
        Truncate(_undefines, state.Undefines);
        Truncate(_publicUndefines, state.PublicUndefines);
        Truncate(_linkLibraryFiles, state.LinkLibraryFiles);
        Truncate(_systemLibraries, state.SystemLibraries);
        Truncate(_frameworks, state.Frameworks);
        Truncate(_runtimeFilePatterns, state.RuntimeFilePatterns);
        Truncate(_requiredFiles, state.RequiredFiles);
        Truncate(_appleBundleResourcePatterns, state.AppleBundleResourcePatterns);
        Truncate(_embeddedHeaders, state.EmbeddedHeaders);
        Truncate(_shaders, state.Shaders);
        _supportedPlatforms.Clear();
        foreach(var platform in state.SupportedPlatforms)
        {
            _supportedPlatforms.Add(platform);
        }
        Truncate(_tags, state.Tags);
        Category = state.Category;
        _msvcRuntimeLibrary = state.MsvcRuntimeLibrary;
        _enableMsvcUtf8 = state.EnableMsvcUtf8;
        _enableRtti = state.EnableRtti;
        _appleBundleIdentifier = state.AppleBundleIdentifier;
        _appleBundleDisplayName = state.AppleBundleDisplayName;
        _appleInfoPlistFile = state.AppleInfoPlistFile;
        _appleEntitlementsFile = state.AppleEntitlementsFile;
        _dotNetProject = state.DotNetProject;
    }

    private static void Truncate<T>(List<T> list, int count)
    {
        if(list.Count > count)
        {
            list.RemoveRange(count, list.Count - count);
        }
    }

    private sealed record ShaderRule(string SourceFile, string Stage, string EntryPoint);

    private sealed record EmbeddedHeaderRule(string SourceFile, string HeaderFile, string DataSymbol, string SizeSymbol);

    private sealed record DotNetProjectRule(string ProjectFile, string OutputFile);

    private sealed record TargetRuleState(
        int Dependencies,
        int SourcePatterns,
        int ExcludedSourcePatterns,
        int HeaderPatterns,
        int MetaHeaderPatterns,
        int IncludeDirectories,
        int PublicIncludeDirectories,
        int Defines,
        int PublicDefines,
        int Undefines,
        int PublicUndefines,
        int LinkLibraryFiles,
        int SystemLibraries,
        int Frameworks,
        int RuntimeFilePatterns,
        int RequiredFiles,
        int AppleBundleResourcePatterns,
        int EmbeddedHeaders,
        int Shaders,
        BuildPlatform[] SupportedPlatforms,
        int Tags,
        BuildTargetCategory Category,
        string? MsvcRuntimeLibrary,
        bool EnableMsvcUtf8,
        bool EnableRtti,
        string? AppleBundleIdentifier,
        string? AppleBundleDisplayName,
        string? AppleInfoPlistFile,
        string? AppleEntitlementsFile,
        DotNetProjectRule? DotNetProject);
}

public interface ITargetRulesProvider
{
    IReadOnlyList<TargetRules> GetTargetRules(BuildWorkspace workspace);
}
