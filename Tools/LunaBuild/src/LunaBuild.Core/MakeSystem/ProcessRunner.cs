using System.Diagnostics;
using System.Text;

namespace LunaBuild.Core.MakeSystem;

internal sealed record ProcessRunResult(int ExitCode, string Output);

internal static class ProcessRunner
{
    internal static readonly string[] NestedDotNetEnvironmentVariablesToRemove =
    [
        "MSBuildSDKsPath",
        "MSBuildExtensionsPath",
        "MSBuildExtensionsPath32",
        "MSBuildExtensionsPath64",
        "MSBuildUserExtensionsPath",
        "MSBUILD_EXE_PATH",
        "MSBuildLoadMicrosoftTargetsReadOnly",
        "DOTNET_MSBUILD_SDK_RESOLVER_CLI_DIR",
        "DOTNET_MSBUILD_SDK_RESOLVER_SDKS_DIR",
        "DOTNET_MSBUILD_SDK_RESOLVER_SDKS_VER",
        "DOTNET_MSBUILD_SDK_RESOLVER_OVERRIDE",
        "DOTNET_HOST_PATH",
    ];

    public static async Task<ProcessRunResult> RunAsync(
        string fileName,
        string arguments,
        string workingDirectory,
        TimeSpan timeout,
        CancellationToken cancellationToken,
        IReadOnlyDictionary<string, string>? environmentVariables = null,
        IEnumerable<string>? removedEnvironmentVariables = null)
    {
        return await RunAsync(fileName, arguments, null, workingDirectory, timeout, cancellationToken, environmentVariables, removedEnvironmentVariables);
    }

    public static async Task<ProcessRunResult> RunAsync(
        string fileName,
        IReadOnlyList<string> arguments,
        string workingDirectory,
        TimeSpan timeout,
        CancellationToken cancellationToken,
        IReadOnlyDictionary<string, string>? environmentVariables = null,
        IEnumerable<string>? removedEnvironmentVariables = null)
    {
        return await RunAsync(fileName, null, arguments, workingDirectory, timeout, cancellationToken, environmentVariables, removedEnvironmentVariables);
    }

    private static async Task<ProcessRunResult> RunAsync(
        string fileName,
        string? argumentString,
        IReadOnlyList<string>? argumentList,
        string workingDirectory,
        TimeSpan timeout,
        CancellationToken cancellationToken,
        IReadOnlyDictionary<string, string>? environmentVariables,
        IEnumerable<string>? removedEnvironmentVariables)
    {
        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeoutCts.CancelAfter(timeout);

        var output = new StringBuilder();
        var startInfo = new ProcessStartInfo
        {
            FileName = fileName,
            WorkingDirectory = workingDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardOutputEncoding = Encoding.Default,
            StandardErrorEncoding = Encoding.Default,
            CreateNoWindow = true,
        };
        if(argumentList is not null)
        {
            foreach(var argument in argumentList)
            {
                startInfo.ArgumentList.Add(argument);
            }
        }
        else
        {
            startInfo.Arguments = argumentString ?? string.Empty;
        }
        RemoveEnvironmentVariables(startInfo, removedEnvironmentVariables);
        ApplyEnvironmentVariables(startInfo, environmentVariables);

        using var process = new Process();
        process.StartInfo = startInfo;
        var outputLock = new object();
        process.OutputDataReceived += (_, e) =>
        {
            if(e.Data is not null)
            {
                lock(outputLock)
                {
                    output.AppendLine(e.Data);
                }
            }
        };
        process.ErrorDataReceived += (_, e) =>
        {
            if(e.Data is not null)
            {
                lock(outputLock)
                {
                    output.AppendLine(e.Data);
                }
            }
        };

        process.Start();
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();

        try
        {
            await process.WaitForExitAsync(timeoutCts.Token);
        }
        catch(OperationCanceledException)
        {
            TryKill(process);
            if(cancellationToken.IsCancellationRequested)
            {
                throw;
            }
            throw new TimeoutException($"Process timed out after {timeout.TotalSeconds:0}s: {fileName} {FormatArguments(argumentString, argumentList)}");
        }

        lock(outputLock)
        {
            return new ProcessRunResult(process.ExitCode, output.ToString());
        }
    }

    internal static void RemoveEnvironmentVariables(
        ProcessStartInfo startInfo,
        IEnumerable<string>? variableNames)
    {
        if(variableNames is null)
        {
            return;
        }

        var namesToRemove = new HashSet<string>(variableNames, StringComparer.OrdinalIgnoreCase);
        if(namesToRemove.Count == 0)
        {
            return;
        }

        foreach(var existingKey in startInfo.Environment.Keys
            .Where(key => namesToRemove.Contains(key))
            .ToArray())
        {
            startInfo.Environment.Remove(existingKey);
        }
    }

    internal static void ApplyEnvironmentVariables(
        ProcessStartInfo startInfo,
        IReadOnlyDictionary<string, string>? environmentVariables)
    {
        if(environmentVariables is null)
        {
            return;
        }

        foreach(var variable in environmentVariables)
        {
            foreach(var existingKey in startInfo.Environment.Keys
                .Where(key => key.Equals(variable.Key, StringComparison.OrdinalIgnoreCase))
                .ToArray())
            {
                startInfo.Environment.Remove(existingKey);
            }
            startInfo.Environment[variable.Key] = variable.Value;
        }
    }

    private static string FormatArguments(string? argumentString, IReadOnlyList<string>? argumentList)
    {
        return argumentList is null ? argumentString ?? string.Empty : string.Join(" ", argumentList);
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
            // Best effort cleanup after timeout or build cancellation.
        }
    }
}
