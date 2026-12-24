## Status
Approved.

## Last updated
2026/12/24

## Background
Applications need a portable, permission-free way to locate platform-appropriate read-write directories for persistent user data/configuration and evictable cache files across Windows, macOS, iOS, and Android, without hardcoding OS conventions or relying on read-only installation directories.

VFS already decouples `IFileSystem` instances from virtual namespace mounts (ADR-0019) and remains platform-agnostic. The `Window` module already owns the unified application entry points (`AppMain.hpp`), application metadata (`Application.hpp`), and all four GUI platform backends, including `ANativeActivity` on Android and Foundation/AppKit/UIKit on Apple platforms.

On mobile platforms (iOS and Android), the operating system isolates each application inside its own sandbox directories. On desktop platforms (Windows and non-sandboxed macOS), the OS base directories are shared across applications. Returning raw shared roots on desktop forces callers to write platform-conditional subdirectory logic.

## Decision
Add a stable application identifier to `Window::StartupParams` and expose two zero-argument, query-only, thread-safe directory query functions in `Modules/Luna/Window/Application.hpp`:

- `const c8* identifier = nullptr;` in `Window::StartupParams`
- `LUNA_WINDOW_API const c8* get_app_identifier();`
- `LUNA_WINDOW_API R<Path> get_application_data_dir();`
- `LUNA_WINDOW_API R<Path> get_application_cache_dir();`

### Application identifier contract and validation
`StartupParams::identifier` is a stable, filesystem-safe single path component (for example, `"com.mycompany.myapp"`). It is intentionally separate from the display title `StartupParams::name`.

An empty or null `identifier` is allowed during `Window` module initialization so existing applications that do not query application directories continue working unchanged.

When a non-empty `identifier` is supplied, `Window` validates it during module initialization (before calling `platform_init()`) and fails initialization with `E_BAD_ARGUMENTS` if any rule is violated:
- Valid UTF-8 with byte length in `[1, 255]`.
- Not `"."` or `".."`.
- Contains no `'/'`, `'\\'`, control characters (`0x00`..`0x1F`, `0x7F`), or Windows forbidden filename characters (`< > : " | ? *`).
- Has no leading ASCII whitespace and no trailing `' '` or `'.'`.
- The stem before the first `'.'` (or the whole string if no `'.'` is present) does not match a Windows reserved device name (`CON`, `PRN`, `AUX`, `NUL`, `COM1`..`COM9`, `LPT1`..`LPT9`), case-insensitively.

### Unified application-dedicated directory contract
- On desktop platforms (Windows and macOS), `get_application_data_dir()` and `get_application_cache_dir()` require a configured `identifier` (returning `E_NOT_CONFIGURED` if unset) and append `<identifier>` as a single path node onto the OS base root.
- On mobile platforms (iOS and Android), both functions return the per-app sandbox directories directly without appending `<identifier>`, because the OS sandbox already isolates each application.
- As a result, all four platforms return an application-dedicated, disjoint absolute `Path` that callers can use directly without platform-conditional subdirectory appending.
- Keep VFS unchanged: callers receive absolute native `Path` values, create missing directories themselves, and mount them into VFS via `VFS::new_native_file_system` and `VFS::mount`.
- Both directory queries require the `Window` module to be initialized (`E_BAD_CALLING_TIME` otherwise) and return `E_BAD_PLATFORM_CALL` when the operating system fails to resolve a valid absolute path.
- Query-only contract: LunaSDK does not create the returned directory or guarantee that it exists. On Android, `ANativeActivity::internalDataPath` and `Context.getCacheDir()` are populated by the Android framework (`ContextImpl`), which may create the base `files` or `cache` directory on first query; callers must still never assume the returned directory or any nested subdirectory exists.

### Platform mapping
| Platform | `get_application_data_dir()` | `get_application_cache_dir()` | Notes |
| --- | --- | --- | --- |
| Windows | `%LOCALAPPDATA%\<identifier>` via `SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, nullptr, &path)` | `%LOCALAPPDATA%\Temp\<identifier>` (or normalized `GetTempPathW` override + `<identifier>`) | Disjoint, application-dedicated paths (Layout 2). Avoids `LocalAppDataLow`, `RoamingAppData`, and `Documents` (OneDrive / Controlled Folder Access interference), and keeps cache compatible with Windows Storage Sense / Disk Cleanup. |
| macOS | `~/Library/Application Support/<identifier>` via `NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)` | `~/Library/Caches/<identifier>` via `NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES)` | Automatically resolves inside the sandbox container when App Sandbox is enabled; appending `<identifier>` keeps non-sandboxed and sandboxed paths consistent. |
| iOS | `<AppSandbox>/Library/Application Support` (`NSApplicationSupportDirectory`) | `<AppSandbox>/Library/Caches` (`NSCachesDirectory`) | Isolated per app container. `Library/Application Support` is not pre-created on fresh installs and avoids exposing internal data through the Files app (`Documents`). |
| Android | `ANativeActivity::internalDataPath` (`Context.getFilesDir()`, `/data/user/0/<pkg>/files`) | JNI `Context.getCacheDir().getAbsolutePath()` (`/data/user/0/<pkg>/cache`) using `ANativeActivity::vm` and `ANativeActivity::clazz` | Isolated per package and always writable without runtime storage permissions. Attaches/detaches the current thread only when `GetEnv` returns `JNI_EDETACHED`. |

## Impact
`Window` explicitly links `Foundation` on macOS (`Window.Target.cs`) and `Shell32.lib`/`Ole32.lib` on Windows. `Runtime` and `VFS` remain untouched and free of GUI, Foundation, or JNI dependencies.

Applications targeting Windows or macOS that call `get_application_data_dir()` or `get_application_cache_dir()` must configure `StartupParams::identifier` before initializing the `Window` module. Existing applications that do not query these directories require no changes.

Headless CLI/server targets and Linux (which `Window` does not currently support) cannot use these functions. If headless support is required later, the implementation can be moved down into `Runtime` while keeping `Window` wrappers.

## Alternatives considered
### Add virtual persistent-path mapping APIs directly to VFS
Adding OS path resolution or default persistent mounts directly into `VFS` would make `VFS` platform-dependent and break ADR-0019's separation between storage creation and virtual path routing.

### Place the functions in Runtime
Placing these queries in `Runtime` would require Objective-C++ `.mm` sources and the `Foundation` framework in `Runtime`, plus an Android `ANativeActivity` bootstrap hook from `Window` executed before `Luna::init()`.

### Create a new Application module
A new module containing only application directory queries would be over-fragmented, while extracting `AppMain` and application lifecycle management from `Window` would be a large breaking refactor across iOS `UISceneDelegate` and Android `onAppCmd`.

### Reuse `StartupParams::name` instead of adding `identifier`
`StartupParams::name` is a user-facing display title that may be localized, renamed, or contain spaces and characters invalid in filesystem paths. A separate `identifier` keeps storage paths stable and safe.

### Windows Layout 1 (`%LOCALAPPDATA%\<id>\Data` + `\Cache`) or nesting `Cache` inside `Data`
Nesting `Cache` inside `Data` causes directory enumeration, VFS mounts, or backups of `Data` to unintentionally include cache files. Layout 2 (`%LOCALAPPDATA%\<id>` + `<GetTempPathW>\<id>`) keeps both directories disjoint while leveraging Windows' native temporary directory (`TMP`/`TEMP`) for Storage Sense and Disk Cleanup compatibility.

### Automatically create missing directories on query
Keeping the functions query-only avoids unexpected filesystem side effects and preserves explicit control over directory creation and error handling.

### Accept a relative Path parameter
Adding a relative `Path` parameter introduces ambiguity between application-namespace subdirectories and internal subpaths, whereas `Luna::Path::push_back` and `Luna::Path::append` already compose subpaths cleanly in one line.

## Version history
* **2026/12/24** Proposed and approved application data and cache directory queries in Window; implemented across Windows, macOS, iOS, and Android. Added `WindowAppDirTest`; `WindowAppDirTest` and `WindowEventTest` built and passed on Windows x64 Debug (`shared`). macOS, iOS, and Android backends were written by inspection and have not yet been compiled or executed on those hosts.
* **2026/12/24** Added `StartupParams::identifier` and `Window::get_app_identifier()` so all four platforms return application-dedicated directories directly without platform-conditional subdirectory appending. Selected Windows Layout 2 (`%LOCALAPPDATA%\<identifier>` and normalized `GetTempPathW` + `<identifier>`) while keeping the query-only contract. Updated `WindowAppDirTest` (covering invalid identifiers, `E_NOT_CONFIGURED` in a child process, Layout 2 paths, query-only non-creation, Unicode/relative `TMP`/`TEMP`, thread safety, and direct VFS mounting); `WindowAppDirTest` and `WindowEventTest` built and passed on Windows x64 Debug (`shared`). macOS, iOS, and Android paths remain unverified on those hosts.
