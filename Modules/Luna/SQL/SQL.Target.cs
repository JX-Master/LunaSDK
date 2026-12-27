namespace LunaBuild.Core.Targets;

public sealed class SQLTargetRules : TargetRules
{
    public SQLTargetRules() : base("SQL", "Modules/Luna/SQL", "Modules/Luna/SQL/SQL.Target.cs")
    {
        Headers("*.hpp", "Source/*.hpp");
        MetaHeaders("SQL.hpp", "Source/Database.hpp");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "sqlite3");
    }
}
