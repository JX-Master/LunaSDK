# LunaBuild

LunaBuild is the C# front-end for LunaSDK builds.

The build front-end and back-end are separated in C#:

- `LunaBuild.Core` owns workspace discovery, build sessions, project import and configuration, target rule loading, build options, and build graph data.
- `LunaBuild.Cli` exposes `inspect`, `generate`, `build`, `clean`, `install`, `run`, `test`, and `package`.
- `build` passes the in-memory `BuildGraph` object directly to the C# MakeSystem backend.
- `generate` writes a LunaRules debug dump by default. JSON output is still available for inspection with `--format json`; IDE/project files are available with `--format compile_commands`, `--format vs2022`, `--format vscode`, and `--format xcode`.

Target configuration lives in project-local C# `TargetRules` classes. A rule
file must be named `*.Target.cs` and should live in the target's project
directory. LunaBuild target rules are the authoritative build definitions.
LunaBuild loads root-level rule files and recursively scans only the directories
declared by `TargetDirectories(...)` in the project rules constructor. No
subdirectory is scanned by default. It compiles each project into its own
rules assembly under that project's build directory, then loads the resulting
`TargetRules` types in isolated load contexts.
`Tools/LunaBuild` should stay project-agnostic.

A root-level `*.Project.cs` file may import another LunaBuild project from any
filesystem location. The importer explicitly assigns the imported project's
configuration, may adopt named action configurations exported by that project,
and refers to imported targets as `<Project>.<Target>`. Bare CLI target names
always select targets from the host project. Imported outputs default to:

```text
<host-build>/Projects/<imported-root>-<canonical-root-hash>/
```

This keeps rules assemblies, generated files, object files, binaries, caches,
and .NET intermediates out of the imported source tree. See
`docs/TargetRules.md` for the project import API and visibility rules.

The target rule authoring format is documented in `docs/TargetRules.md`.
The LunaRules debug format is documented in `docs/LunaRules.md`. It is not the normal front-end/back-end transport.

Common commands:

```powershell
dotnet run --project LunaBuild.csproj -- inspect --root .
dotnet run --project LunaBuild.csproj -- build --root . --target ImportedProject.Runtime
dotnet run --project LunaBuild.csproj -- generate --root . --target ObjLoader --output build/LunaBuild/ObjLoader.lunarules
dotnet run --project LunaBuild.csproj -- generate --root . --target ObjLoader --format json --output build/LunaBuild/ObjLoader.graph.json
dotnet run --project LunaBuild.csproj -- generate --root . --format vs2022 --all --platform Windows --arch x64
dotnet run --project LunaBuild.csproj -- generate --root . --format vscode --all
dotnet run --project LunaBuild.csproj -- generate --root . --format xcode --platform MacOS --arch arm64
dotnet run --project LunaBuild.csproj -- build --root . --target ObjLoader --output build/LunaBuild/ObjLoader.lunarules
dotnet run --project LunaBuild.csproj -- build --root . --category Tests
dotnet run --project LunaBuild.csproj -- build --root . --all --mode Release --api-validation --memory-profiler
dotnet run --project LunaBuild.csproj -- run --root . --target RuntimeTest
dotnet run --project LunaBuild.csproj -- run RuntimeTest -- --list
dotnet run --project LunaBuild.csproj -- test --tag unit --jobs 4 --junit build/LunaBuild/test-report.xml
dotnet run --project LunaBuild.csproj -- test --target TestSelfTest --mode Debug --shared --memory-profiler -- --check-leaks
dotnet run --project LunaBuild.csproj -- test --list --exclude-tag gpu
dotnet run --project LunaBuild.csproj -- package MultiPlatformSample --platform Android --arch arm64-v8a --rhi Vulkan --output build/LunaBuild/AndroidPackages
dotnet run --project LunaBuild.csproj -- package IOSPackageSmoke --platform IOS --arch arm64 --ios-codesign-identity none --output build/LunaBuild/IOSPackageSmoke.app
dotnet run --project LunaBuild.csproj -- clean --root . --all
dotnet run --project LunaBuild.csproj -- install --root . --all --output ./install/debug
```

Create a standalone project that imports the current LunaSDK checkout:

```powershell
./create_project.sh ../MyLunaApp
create_project.bat ..\MyLunaApp
```

Pass `--name <name>` when the directory name should not be used as the project
and target name. The destination must be absent or empty and cannot contain, or
be contained by, the LunaSDK checkout. The generated project has its own
`LunaBuild.csproj`, project rules, executable target, starter source file, and
README. See `LunaSDK-Docs/Drafts/Creating an External LunaSDK Project.md` for
the complete workflow.

Project-specific build switches are declared in project `*.Project.cs` rules,
not in LunaBuild Core. LunaSDK currently declares `--api-validation` (also
accepted as `--contract-assertion`), `--thread-safe-assertion`,
`--memory-profiler`, and `--rhi-debug`. Apple and iOS switches such as
`--apple-sdk`, `--macos-deployment-target`, `--ios-deployment-target`, `--ios-bundle-identifier`,
`--ios-codesign-identity`, and `--ios-provisioning-profile` are built-in
LunaBuild options. The generic spelling `--property name=value` works for any
project-defined property.

The Xcode generator writes an external-build-tool project under
`build/LunaBuild/Xcode/<repo>.xcodeproj` by default. Xcode owns browsing,
schemes, and target dependencies; build, clean, and forced rebuild still call
back into LunaBuild through the generated `lunabuild-xcode.sh` helper script.

Android application packaging is also driven by LunaBuild. `package` first
builds the selected `Application` target as an Android native shared library,
copies all required `.so` files into the target's `AndroidProject` `jniLibs`
directory, then invokes the Gradle wrapper only for APK packaging. Gradle does
not compile native code.

iOS application packaging is driven by LunaBuild as well. `package` builds the
selected `Application` target with the Apple iOS SDK, expands the target's
`AppleInfoPlist(...)` template, assembles an `.app` bundle, optionally signs it,
and writes an `.ipa` when `--output` ends in `.ipa`. Shared builds embed Luna
module dylibs under the app bundle's `Frameworks/` directory; static builds link
them into the app executable. `--ios-provisioning-profile <file>` embeds a
profile as `embedded.mobileprovision`; when signing is enabled, LunaBuild also
decodes the profile, checks it against the bundle id, and signs with generated
or target-declared entitlements. Device and simulator outputs are kept in
separate `IOS/iphoneos/...` and `IOS/iphonesimulator/...` build directories.

macOS `Application` targets are packaged as `.app` bundles and ad-hoc signed.
`--macos-deployment-target <version>` is applied to both compilation and
linking; the target plist should use `$(MACOSX_DEPLOYMENT_TARGET)` for
`LSMinimumSystemVersion`. `run` launches the packaged bundle through
LaunchServices instead of executing its inner Mach-O file directly.

When running long builds locally, prefer the repository timeout wrapper:

```powershell
.\Tools\run_with_timeout.ps1 -FilePath (Get-Command dotnet).Source -ArgumentList @('run','--no-restore','--project','LunaBuild.csproj','--','build','--root','.','--target','RuntimeTest') -TimeoutSeconds 300
```

The C# MakeSystem backend currently owns graph validation, incremental cache
state, ready-queue scheduling, Windows/MSVC `cpp.compile` and `cpp.link.*`
executors, header-level `luna.meta.parse` and target-level `luna.meta.merge`,
`cppsl.shader`, and `file.copy`. Metadata parses share the scheduler's global
task budget; Merge publishes generated headers and registration code after all
of a target's parses succeed.

Dependency analysis uses an in-memory file-state snapshot shared by all nodes in
one build invocation. It resolves each path once and reads each distinct file's
existence and timestamp once, including missing files. A new snapshot is created
for every build; action output validation and cache updates read the live
filesystem. File states are not persisted in the incremental cache. A missing
cached implicit dependency invalidates its action so stale outputs cannot be
reported as up to date.

Run the graph and scheduler regressions with:

```powershell
dotnet run --project Tools/LunaBuild/tests/LunaBuild.Core.Tests/LunaBuild.Core.Tests.csproj
```

After building `LunaMetaTool`, its native Parse/Merge protocol tests exercise
parallel parsing with missing physical generated headers, include dependencies,
deterministic merging, and rejected intermediates:

```powershell
dotnet run --project LunaBuild.csproj -- build --target LunaMetaTool
python Tools/LunaMetaTool/tests/test_pipeline.py --tool build/LunaBuild/Windows/x64/Debug/bin/LunaMetaTool.exe
dotnet run --project LunaBuild.csproj -- run --target LunaMetaToolSmoke
```
