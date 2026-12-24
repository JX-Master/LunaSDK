/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Application.hpp
* @author JXMaster
* @date 2022/10/31
*/
#pragma once
#include <Luna/Runtime/Base.hpp>
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Result.hpp>

#ifdef LUNA_PLATFORM_WINDOWS
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#endif

#ifndef LUNA_WINDOW_API
#define LUNA_WINDOW_API
#endif

namespace Luna
{
    namespace Window
    {
        //! @addtogroup Window Window
        //! @{

        //! Platform-specific application startup parameters.
        struct StartupParams
        {
            //! The application name.
            const c8* name = nullptr;
            //! A stable, filesystem-safe single path component identifying the application
            //! (for example, `"com.mycompany.myapp"`).
            //! @details Kept separate from the display title @ref name so renaming or localizing
            //! the application title does not relocate storage. Leaving this `nullptr` or empty is
            //! permitted during Window initialization for applications that do not call
            //! @ref get_application_data_dir or @ref get_application_cache_dir. On desktop platforms,
            //! querying those directories requires a configured identifier.
            //! When non-empty, the value is validated during Window module initialization and must be
            //! valid UTF-8 of 1..255 bytes, not `"."` or `".."`, contain no `'/'`, `'\\'`, control
            //! characters (`0x00`..`0x1F`, `0x7F`), or Windows forbidden characters (`< > : " | ? *`),
            //! have no leading ASCII whitespace or trailing `' '` / `'.'`, and must not have a Windows
            //! reserved device name stem (`CON`, `PRN`, `AUX`, `NUL`, `COM1`..`COM9`, `LPT1`..`LPT9`,
            //! case-insensitive) before the first `'.'`.
            const c8* identifier = nullptr;
            //! The application version.
            Version version = Version(0, 0, 0);
#ifdef LUNA_PLATFORM_WINDOWS
            //! The `hInstance` passed from `WinMain`. Set to `NULL` will let the
            //! system fetch the instance handle from `GetModuleHandleW(NULL)`.
            HINSTANCE hInstance = NULL;
            //! The `hPrevInstance` passed from `WinMain`.
            HINSTANCE hPrevInstance = NULL;
            //! The `lpCmdLine` passed from `WinMain`.
            LPSTR lpCmdLine = NULL;
            //! The `nCmdShow` passed from `WinMain`.
            int nCmdShow = 0;
            //! The icon handle from `LoadIcon` if not `NULL`.
            HICON hIcon = NULL;
            //! The icon handle from `LoadIcon` if not `NULL`.
            HICON hIconSm = NULL;
#endif
        };

        //! Sets the startup parameters for Window module. This should be called
        //! before the Window module is initialized.
        //! @param[in] params The startup parameters to set.
        LUNA_WINDOW_API void set_startup_params(const StartupParams& params);

        //! Gets the application name.
        //! @return Returns one string that represents the application name. The string is valid 
        //! until this module is closed.
        //! @remark The application name is set by filling @ref StartupParams::name and calling @ref set_startup_params
        //! before Window module is initialized.
        LUNA_WINDOW_API const c8* get_app_name();

        //! Gets the application version.
        //! @return Returns the application version.
        //! @remark The application version is set by filling @ref StartupParams::version and calling @ref set_startup_params
        //! before Window module is initialized.
        LUNA_WINDOW_API Version get_app_version();

        //! Gets the validated application identifier.
        //! @return Returns a null-terminated string representing the configured application identifier,
        //! or an empty string if none was configured. The string is valid until the Window module is closed.
        //! @remark The identifier is set by filling @ref StartupParams::identifier and calling @ref set_startup_params
        //! before Window module is initialized.
        LUNA_WINDOW_API const c8* get_app_identifier();

        //! Queries the platform-standard, application-dedicated directory for persistent application data and configuration.
        //! @return Returns an absolute native @ref Path dedicated to this application.
        //! @details This function is query-only: LunaSDK does not create the returned directory or guarantee
        //! that it exists. On desktop platforms (Windows and macOS), @ref StartupParams::identifier is appended
        //! as a single path component (`%LOCALAPPDATA%\<identifier>` on Windows; `~/Library/Application Support/<identifier>`
        //! on macOS, automatically scoped inside the container when App Sandbox is enabled). On mobile platforms
        //! (iOS and Android), the per-app sandbox directory is returned directly (`<AppSandbox>/Library/Application Support`
        //! on iOS; `ANativeActivity::internalDataPath` on Android). On Android, the underlying framework call may create
        //! the base directory on first access. This function is thread-safe while the Window module is initialized.
        //! @par Possible Errors
        //! * @ref E_BAD_CALLING_TIME if the Window module is not initialized, or if the Android native activity is unavailable.
        //! * @ref E_NOT_CONFIGURED on desktop platforms if @ref StartupParams::identifier was not configured.
        //! * @ref E_BAD_PLATFORM_CALL if the operating system fails to resolve a valid absolute path.
        LUNA_WINDOW_API R<Path> get_application_data_dir();

        //! Queries the platform-standard, application-dedicated directory for evictable application cache files.
        //! @return Returns an absolute native @ref Path dedicated to this application.
        //! @details This function is query-only: LunaSDK does not create the returned directory or guarantee
        //! that it exists. On desktop platforms (Windows and macOS), @ref StartupParams::identifier is appended
        //! as a single path component (normalized `GetTempPathW` + `<identifier>` on Windows; `~/Library/Caches/<identifier>`
        //! on macOS, automatically scoped inside the container when App Sandbox is enabled). On mobile platforms
        //! (iOS and Android), the per-app sandbox cache directory is returned directly (`<AppSandbox>/Library/Caches`
        //! on iOS; `Context.getCacheDir()` on Android). The returned directory is disjoint from
        //! @ref get_application_data_dir. This function is thread-safe while the Window module is initialized.
        //! @par Possible Errors
        //! * @ref E_BAD_CALLING_TIME if the Window module is not initialized, or if the Android native activity is unavailable.
        //! * @ref E_NOT_CONFIGURED on desktop platforms if @ref StartupParams::identifier was not configured.
        //! * @ref E_BAD_PLATFORM_CALL if the operating system fails to resolve a valid absolute path.
        LUNA_WINDOW_API R<Path> get_application_cache_dir();

        //! @}
    }
}
