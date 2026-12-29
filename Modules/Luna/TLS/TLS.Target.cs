namespace LunaBuild.Core.Targets;

public sealed class TLSTargetRules : TargetRules
{
    public TLSTargetRules() : base("TLS", "Modules/Luna/TLS", "Modules/Luna/TLS/TLS.Target.cs")
    {
        Headers("*.hpp", "Source/*.hpp");
        MetaHeaders("Certificate.hpp", "PrivateKey.hpp", "CertificateRevocationList.hpp",
            "TLS.hpp", "Source/TLSImpl.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "mbedtls");
    }

    protected override void Configure(BuildWorkspace workspace, BuildOptions options)
    {
        if (Platform is BuildPlatform.MacOS or BuildPlatform.IOS)
        {
            Frameworks("Security", "CoreFoundation");
        }
    }
}
