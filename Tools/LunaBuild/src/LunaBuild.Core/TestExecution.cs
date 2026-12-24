using System.Globalization;
using System.Xml.Linq;

namespace LunaBuild.Core;

public sealed record TargetTestExecutionResult(
    string TargetName,
    string ExecutablePath,
    bool Passed,
    bool TimedOut,
    int ExitCode,
    TimeSpan Duration,
    string Stdout,
    string Stderr,
    string? JUnitXmlPath);

public static class TestTargetSelector
{
    public static IReadOnlyList<BuildTargetDefinition> Select(
        IReadOnlyList<BuildTargetDefinition> targets,
        IReadOnlyList<string> targetNames,
        IReadOnlyList<string> includeTags,
        IReadOnlyList<string> excludeTags)
    {
        var candidates = new List<BuildTargetDefinition>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        if(targetNames.Count > 0)
        {
            foreach(var name in targetNames)
            {
                var target = ResolveTarget(targets, name)
                    ?? throw new ArgumentException($"Unknown target: {name}");
                if(!(target.Kind.ProducesNativeExecutable() || target.Kind == BuildTargetKind.DotNetProject))
                {
                    throw new ArgumentException($"Target `{target.QualifiedName}` is {target.Kind} and cannot be run as a test.");
                }
                if(seen.Add(target.QualifiedName))
                {
                    candidates.Add(target);
                }
            }
        }
        else
        {
            foreach(var target in targets)
            {
                if(!target.IsHostProject)
                {
                    continue;
                }
                if(target.Category != BuildTargetCategory.Tests || target.Kind != BuildTargetKind.Executable)
                {
                    continue;
                }
                if(seen.Add(target.QualifiedName))
                {
                    candidates.Add(target);
                }
            }
        }

        var includeSet = includeTags
            .Where(tag => !string.IsNullOrWhiteSpace(tag))
            .Select(tag => tag.Trim())
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        var excludeSet = excludeTags
            .Where(tag => !string.IsNullOrWhiteSpace(tag))
            .Select(tag => tag.Trim())
            .ToHashSet(StringComparer.OrdinalIgnoreCase);

        return candidates
            .Where(target => MatchesTags(target.Tags, includeSet, excludeSet))
            .OrderBy(target => target.QualifiedName, StringComparer.OrdinalIgnoreCase)
            .ToArray();
    }

    private static bool MatchesTags(
        IReadOnlyList<string> targetTags,
        IReadOnlySet<string> includeTags,
        IReadOnlySet<string> excludeTags)
    {
        if(includeTags.Count > 0 && !targetTags.Any(tag => includeTags.Contains(tag)))
        {
            return false;
        }
        if(excludeTags.Count > 0 && targetTags.Any(tag => excludeTags.Contains(tag)))
        {
            return false;
        }
        return true;
    }

    private static BuildTargetDefinition? ResolveTarget(IReadOnlyList<BuildTargetDefinition> targets, string name)
    {
        if(string.IsNullOrWhiteSpace(name))
        {
            return null;
        }
        return name.Contains('.', StringComparison.Ordinal)
            ? targets.FirstOrDefault(target => target.QualifiedName.Equals(name, StringComparison.OrdinalIgnoreCase))
            : targets.FirstOrDefault(target => target.IsHostProject && target.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
    }
}

public static class TestExitClassifier
{
    public static string DescribeStatus(int exitCode, bool timedOut)
    {
        if(timedOut)
        {
            return "TIMEOUT";
        }
        if(exitCode == 0)
        {
            return "PASS";
        }
        if(OperatingSystem.IsWindows())
        {
            var unsigned = unchecked((uint)exitCode);
            if(exitCode < 0 || unsigned >= 0xC0000000u)
            {
                return $"CRASH (exit 0x{unsigned:X8})";
            }
            if(exitCode == 3)
            {
                return "CRASH (abort exit 3)";
            }
        }
        else if(exitCode > 128 && exitCode <= 192)
        {
            return $"CRASH (signal {exitCode - 128})";
        }
        return $"FAIL (exit {exitCode})";
    }

    public static bool IsCrash(int exitCode, bool timedOut)
    {
        if(timedOut || exitCode == 0)
        {
            return false;
        }
        if(OperatingSystem.IsWindows())
        {
            var unsigned = unchecked((uint)exitCode);
            return exitCode < 0 || unsigned >= 0xC0000000u || exitCode == 3;
        }
        return exitCode > 128 && exitCode <= 192;
    }
}

public static class JUnitReportMerger
{
    public static XDocument Merge(IReadOnlyList<TargetTestExecutionResult> results)
    {
        var suites = new List<XElement>();
        var usedSuiteNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var totalTests = 0;
        var totalFailures = 0;
        var totalErrors = 0;
        var totalSkipped = 0;
        var totalTimeSeconds = 0.0;

        foreach(var result in results)
        {
            var imported = TryImportSuites(result, usedSuiteNames);
            if(imported is null)
            {
                var synthetic = BuildSyntheticSuite(result, usedSuiteNames);
                suites.Add(synthetic);
                totalTests += ReadIntAttribute(synthetic, "tests");
                totalFailures += ReadIntAttribute(synthetic, "failures");
                totalErrors += ReadIntAttribute(synthetic, "errors");
                totalSkipped += ReadIntAttribute(synthetic, "skipped");
                totalTimeSeconds += ReadDoubleAttribute(synthetic, "time");
                continue;
            }

            foreach(var suite in imported)
            {
                suites.Add(suite);
                totalTests += ReadIntAttribute(suite, "tests");
                totalFailures += ReadIntAttribute(suite, "failures");
                totalErrors += ReadIntAttribute(suite, "errors");
                totalSkipped += ReadIntAttribute(suite, "skipped");
                totalTimeSeconds += ReadDoubleAttribute(suite, "time");
            }
        }

        var root = new XElement(
            "testsuites",
            new XAttribute("name", "lunabuild"),
            new XAttribute("tests", totalTests),
            new XAttribute("failures", totalFailures),
            new XAttribute("errors", totalErrors),
            new XAttribute("skipped", totalSkipped),
            new XAttribute("time", totalTimeSeconds.ToString("F6", CultureInfo.InvariantCulture)),
            suites);

        return new XDocument(new XDeclaration("1.0", "UTF-8", null), root);
    }

    public static void Write(IReadOnlyList<TargetTestExecutionResult> results, string outputPath)
    {
        var fullPath = Path.GetFullPath(outputPath);
        var directory = Path.GetDirectoryName(fullPath);
        if(!string.IsNullOrWhiteSpace(directory))
        {
            Directory.CreateDirectory(directory);
        }
        var document = Merge(results);
        document.Save(fullPath);
    }

    private static List<XElement>? TryImportSuites(TargetTestExecutionResult result, HashSet<string> usedSuiteNames)
    {
        if(string.IsNullOrWhiteSpace(result.JUnitXmlPath) || !File.Exists(result.JUnitXmlPath))
        {
            return null;
        }

        XDocument document;
        try
        {
            document = XDocument.Load(result.JUnitXmlPath);
        }
        catch
        {
            return null;
        }

        if(document.Root is null)
        {
            return null;
        }

        var rawSuites = document.Root.Name.LocalName switch
        {
            "testsuites" => document.Root.Elements("testsuite").Select(element => new XElement(element)).ToList(),
            "testsuite" => new List<XElement> { new XElement(document.Root) },
            _ => new List<XElement>(),
        };

        if(rawSuites.Count == 0)
        {
            return null;
        }

        var existingFailures = 0;
        var existingErrors = 0;
        foreach(var suite in rawSuites)
        {
            if(suite.Attribute("package") is null)
            {
                suite.SetAttributeValue("package", result.TargetName);
            }
            var suiteName = suite.Attribute("name")?.Value;
            suite.SetAttributeValue("name", MakeUniqueSuiteName(string.IsNullOrWhiteSpace(suiteName) ? result.TargetName : suiteName, usedSuiteNames));
            RecomputeSuiteCounts(suite);
            existingFailures += ReadIntAttribute(suite, "failures");
            existingErrors += ReadIntAttribute(suite, "errors");
        }

        // Preserve crash/timeout/non-zero exit signals even if the child wrote a partial or all-green XML before failing.
        if((result.TimedOut || !result.Passed) && existingFailures == 0 && existingErrors == 0)
        {
            var lastSuite = rawSuites[^1];
            var message = TestExitClassifier.DescribeStatus(result.ExitCode, result.TimedOut);
            var errorCase = new XElement(
                "testcase",
                new XAttribute("classname", result.TargetName),
                new XAttribute("name", $"{result.TargetName}.__process_exit__"),
                new XAttribute("time", result.Duration.TotalSeconds.ToString("F6", CultureInfo.InvariantCulture)),
                new XElement(
                    "error",
                    new XAttribute("type", result.TimedOut ? "timeout" : "process_exit"),
                    new XAttribute("message", message),
                    FormatOutputBody(result)));
            lastSuite.Add(errorCase);
            RecomputeSuiteCounts(lastSuite);
        }

        return rawSuites;
    }

    private static XElement BuildSyntheticSuite(TargetTestExecutionResult result, HashSet<string> usedSuiteNames)
    {
        var suiteName = MakeUniqueSuiteName(result.TargetName, usedSuiteNames);
        var timeString = result.Duration.TotalSeconds.ToString("F6", CultureInfo.InvariantCulture);
        var testCase = new XElement(
            "testcase",
            new XAttribute("classname", result.TargetName),
            new XAttribute("name", result.TargetName),
            new XAttribute("time", timeString));

        var failures = 0;
        var errors = 0;
        if(result.TimedOut)
        {
            errors = 1;
            testCase.Add(new XElement(
                "error",
                new XAttribute("type", "timeout"),
                new XAttribute("message", $"Timed out after {result.Duration.TotalSeconds:F2}s"),
                FormatOutputBody(result)));
        }
        else if(!result.Passed)
        {
            var status = TestExitClassifier.DescribeStatus(result.ExitCode, timedOut: false);
            if(TestExitClassifier.IsCrash(result.ExitCode, timedOut: false))
            {
                errors = 1;
                testCase.Add(new XElement(
                    "error",
                    new XAttribute("type", "crash"),
                    new XAttribute("message", status),
                    FormatOutputBody(result)));
            }
            else
            {
                failures = 1;
                testCase.Add(new XElement(
                    "failure",
                    new XAttribute("type", "exit_code"),
                    new XAttribute("message", status),
                    FormatOutputBody(result)));
            }
        }

        return new XElement(
            "testsuite",
            new XAttribute("name", suiteName),
            new XAttribute("tests", 1),
            new XAttribute("failures", failures),
            new XAttribute("errors", errors),
            new XAttribute("skipped", 0),
            new XAttribute("time", timeString),
            testCase);
    }

    private static void RecomputeSuiteCounts(XElement suite)
    {
        var cases = suite.Elements("testcase").ToList();
        var tests = cases.Count;
        var failures = cases.Count(c => c.Element("failure") is not null);
        var errors = cases.Count(c => c.Element("error") is not null);
        var skipped = cases.Count(c => c.Element("skipped") is not null);
        suite.SetAttributeValue("tests", tests);
        suite.SetAttributeValue("failures", failures);
        suite.SetAttributeValue("errors", errors);
        suite.SetAttributeValue("skipped", skipped);
        if(suite.Attribute("time") is null)
        {
            var sum = cases.Sum(c => ReadDoubleAttribute(c, "time"));
            suite.SetAttributeValue("time", sum.ToString("F6", CultureInfo.InvariantCulture));
        }
    }

    private static string MakeUniqueSuiteName(string desired, HashSet<string> used)
    {
        if(used.Add(desired))
        {
            return desired;
        }
        for(var index = 2; ; ++index)
        {
            var candidate = $"{desired}#{index}";
            if(used.Add(candidate))
            {
                return candidate;
            }
        }
    }

    private static string FormatOutputBody(TargetTestExecutionResult result)
    {
        var parts = new List<string>();
        if(!string.IsNullOrWhiteSpace(result.Stdout))
        {
            parts.Add("=== stdout ===\n" + result.Stdout.TrimEnd());
        }
        if(!string.IsNullOrWhiteSpace(result.Stderr))
        {
            parts.Add("=== stderr ===\n" + result.Stderr.TrimEnd());
        }
        return parts.Count == 0 ? string.Empty : string.Join("\n", parts);
    }

    private static int ReadIntAttribute(XElement element, string name)
    {
        var value = element.Attribute(name)?.Value;
        return int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out var parsed) ? parsed : 0;
    }

    private static double ReadDoubleAttribute(XElement element, string name)
    {
        var value = element.Attribute(name)?.Value;
        return double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out var parsed) ? parsed : 0.0;
    }
}
