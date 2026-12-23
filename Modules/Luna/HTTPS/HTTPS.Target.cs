namespace LunaBuild.Core.Targets;

public sealed class HTTPSTargetRules : TargetRules
{
    public HTTPSTargetRules() : base("HTTPS", "Modules/Luna/HTTPS", "Modules/Luna/HTTPS/HTTPS.Target.cs")
    {
        Headers("*.hpp", "Source/*.hpp");
        MetaHeaders("Source/HTTPSImpl.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "HTTP", "TLS", "TLSNetwork");
    }
}
