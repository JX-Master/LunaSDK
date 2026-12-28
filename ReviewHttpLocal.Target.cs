namespace LunaBuild.Core.Targets;

public sealed class ReviewHttpLocalTargetRules : TargetRules
{
    public ReviewHttpLocalTargetRules() : base("ReviewHttpLocal", ".", "ReviewHttpLocal.Target.cs")
    {
        Kind = BuildTargetKind.Executable;
        Sources("build/ReviewHttpLocal.cpp");
        DependsOn("Runtime", "Network", "HTTP", "TLS", "HTTPS");
    }
}
