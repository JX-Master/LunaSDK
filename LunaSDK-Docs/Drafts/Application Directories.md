`Window::get_application_data_dir()` and `Window::get_application_cache_dir()` query the operating system for standard, permission-free, **application-dedicated** read-write directories for persistent application data and evictable cache files across Windows, macOS, iOS, and Android. They solve the problem of locating writable per-application storage without hardcoding platform paths, writing platform-conditional subdirectory code, assuming installation directories are writable, or fighting sandbox restrictions. Both functions return normalized native `Path` values that work directly with Runtime file APIs and can be mounted into [[VFS]] as native filesystem instances.

## Concepts

### Application data directory vs. application cache directory

- **Application data directory** (`get_application_data_dir`): Stores persistent user data, configuration files, save games, and databases owned by the application. On platforms with automatic backup (such as iOS `Library/Application Support`), this location is intended for durable application state and avoids exposing internal files in user-facing document folders.
- **Application cache directory** (`get_application_cache_dir`): Stores temporary or reconstructible data such as compiled shader caches, downloaded thumbnails, or staging files. The operating system may evict contents under storage pressure (for example, Windows temp cleanup, iOS/macOS `Library/Caches`, or Android `cacheDir`), and on iOS it is excluded from iCloud backup.

### Application identifier (`StartupParams::identifier`)

Because desktop OS base directories are shared across applications, `Window::StartupParams::identifier` supplies a stable, filesystem-safe single path component (for example, `"com.mycompany.myapp"`). It is separate from the user-facing display title `StartupParams::name`, so renaming or localizing the window title does not move application storage.

When set to a non-empty string, `Window` validates `identifier` during module initialization and rejects invalid values with `E_BAD_ARGUMENTS`:
- Must be valid UTF-8 and 1 to 255 bytes long.
- Must not be `"."` or `".."`.
- Must not contain `'/'`, `'\\'`, ASCII control characters (`0x00`..`0x1F`, `0x7F`), or `< > : " | ? *`.
- Must not start with ASCII whitespace or end with `' '` or `'.'`.
- The portion before the first `'.'` (or the whole string) must not be a Windows reserved device name (`CON`, `PRN`, `AUX`, `NUL`, `COM1`..`COM9`, `LPT1`..`LPT9`, case-insensitive).

Leaving `identifier` null or empty is allowed if the application does not call the directory query functions. On desktop platforms (Windows and macOS), querying either directory without configuring `identifier` returns `E_NOT_CONFIGURED`.

### Query-only contract

These functions only resolve and return paths. They do **not** create the target directories and do **not** guarantee that the returned directories exist on disk. On Android, the underlying framework APIs (`Context.getFilesDir()` and `Context.getCacheDir()`) may create the base `files` or `cache` directory when first queried, so callers must still ensure the returned directory exists before opening files or creating a native VFS instance.

### Platform directories

On all four platforms, the returned data and cache directories are disjoint and dedicated to the application:

| Platform | Data directory | Cache directory | Notes |
| --- | --- | --- | --- |
| Windows | `%LOCALAPPDATA%\<identifier>` (`FOLDERID_LocalAppData`) | `%LOCALAPPDATA%\Temp\<identifier>` (or normalized `TMP`/`TEMP` override + `<identifier>`) | Disjoint roots; cache stays in the system temp area for native disk cleanup. |
| macOS | `~/Library/Application Support/<identifier>` (`NSApplicationSupportDirectory`) | `~/Library/Caches/<identifier>` (`NSCachesDirectory`) | Automatically scoped to the container when App Sandbox is enabled. |
| iOS | `<AppSandbox>/Library/Application Support` (`NSApplicationSupportDirectory`) | `<AppSandbox>/Library/Caches` (`NSCachesDirectory`) | Already isolated per app container; `<identifier>` is not appended. `Library/Application Support` is not pre-created on fresh installs. |
| Android | `ANativeActivity::internalDataPath` (`/data/user/0/<package>/files`) | `Context.getCacheDir()` (`/data/user/0/<package>/cache`) | Already isolated per package and writable without runtime storage permissions; `<identifier>` is not appended. |

## Programming guide

### Configure `StartupParams::identifier` and initialize modules

Set `Window::StartupParams::identifier` after registering the `Window` module and before calling `init_modules()`. Applications that also mount the directory into VFS register `module_vfs()` as well:

```cpp
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/VFS/VFS.hpp>
#include <Luna/Window/Application.hpp>
#include <Luna/Window/Window.hpp>

lupanic_if_failed(Luna::init());
lupanic_if_failed(Luna::add_modules({Luna::module_window(), Luna::module_vfs()}));

Luna::Window::StartupParams startup_params;
startup_params.name = "My App";
startup_params.identifier = "com.example.myapp";
Luna::Window::set_startup_params(startup_params);

lupanic_if_failed(Luna::init_modules());
```

You can inspect the validated identifier at runtime with `Window::get_app_identifier()`, which returns an empty string if none was configured.

### Query data and cache directories

Both functions are thread-safe while the `Window` module is initialized:

```cpp
auto data_dir = Luna::Window::get_application_data_dir();
auto cache_dir = Luna::Window::get_application_cache_dir();
```

On success, each returns an absolute `Luna::Path` dedicated to the current application. No platform-conditional subdirectory appending is required.

### Create missing directories before use

Because the functions are query-only and `Luna::create_dir` creates one directory level at a time (returning `E_NOT_FOUND` if a parent directory is missing), ensure the returned path exists by creating missing intermediate levels in order while ignoring `E_ALREADY_EXISTS`:

```cpp
static Luna::RV ensure_dir_exists(const Luna::Path& dir)
{
    Luna::Path current;
    current.root() = dir.root();
    current.flags() = dir.flags();
    for(const auto& node : dir)
    {
        current.push_back(node);
        Luna::RV r = Luna::create_dir(current.encode(Luna::PathSeparator::system_preferred).c_str());
        if(Luna::failed(r) && Luna::unwrap_errcode(r.errcode()) != Luna::E_ALREADY_EXISTS)
        {
            return r;
        }
    }
    return Luna::ok;
}
```

### Mount directly into VFS

VFS does not reserve or automatically mount application directories. Once the directory exists, construct a native filesystem instance with `VFS::new_native_file_system` and mount it at the virtual path of your choice (see [[File System Instances]]):

```cpp
auto fs = Luna::VFS::new_native_file_system(
    data_dir.encode(Luna::PathSeparator::system_preferred).c_str());
lupanic_if_failed(fs);
lupanic_if_failed(Luna::VFS::mount(fs.get(), "/UserData"));
```

### Error handling and shutdown

- `E_BAD_ARGUMENTS`: Returned by `init_modules()` / `init_module()` when a non-empty `StartupParams::identifier` violates the single-path-component validation rules.
- `E_BAD_CALLING_TIME`: Returned by the query functions if the `Window` module is not initialized (or, on Android, if the native activity handle is unavailable).
- `E_NOT_CONFIGURED`: Returned on desktop platforms (Windows and macOS) if `StartupParams::identifier` was not set before initializing the `Window` module.
- `E_BAD_PLATFORM_CALL`: Returned if the operating system fails to provide a valid absolute path.

Neither query function retains internal allocations that require manual release. Release any VFS handles and unmount virtual filesystems normally before closing `Luna` with `Luna::close()`.

## Example

```cpp
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/VFS/NativeFileSystem.hpp>
#include <Luna/VFS/VFS.hpp>
#include <Luna/Window/AppMain.hpp>
#include <Luna/Window/Application.hpp>
#include <Luna/Window/Window.hpp>

using namespace Luna;

static RV ensure_dir_exists(const Path& dir)
{
    Path current;
    current.root() = dir.root();
    current.flags() = dir.flags();
    for(const auto& node : dir)
    {
        current.push_back(node);
        RV r = create_dir(current.encode(PathSeparator::system_preferred).c_str());
        if(failed(r) && unwrap_errcode(r.errcode()) != E_ALREADY_EXISTS)
        {
            return r;
        }
    }
    return ok;
}

static RV run()
{
    lutry
    {
        luexp(add_modules({module_window(), module_vfs()}));

        Window::StartupParams startup_params;
        startup_params.name = "My App";
        startup_params.identifier = "com.example.myapp";
        Window::set_startup_params(startup_params);

        luexp(init_modules());

        lulet(data_dir, Window::get_application_data_dir());
        luexp(ensure_dir_exists(data_dir));

        lulet(fs, VFS::new_native_file_system(data_dir.encode(PathSeparator::system_preferred).c_str()));
        luexp(VFS::mount(fs.get(), "/UserData"));
        {
            lulet(file, VFS::open_file("/UserData/settings.json",
                FileOpenFlag::write, FileCreationMode::create_always));
            const c8 payload[] = "{\"volume\":1.0}";
            luexp(file->write(payload, sizeof(payload) - 1));
        }
        luexp(VFS::unmount("/UserData"));
    }
    lucatchret;
    return ok;
}

int luna_main(int, const char*[])
{
    if(failed(Luna::init())) return -1;
    RV result = run();
    Luna::close();
    return failed(result) ? -1 : 0;
}
```
