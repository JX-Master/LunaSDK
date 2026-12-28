namespace LunaBuild.Core.Targets;

public sealed class TLSNetworkTargetRules : TargetRules
{
    public TLSNetworkTargetRules() : base("TLSNetwork", "Modules/Luna/TLSNetwork", "Modules/Luna/TLSNetwork/TLSNetwork.Target.cs")
    {
        Headers("*.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "TLS", "Network");
    }
}
