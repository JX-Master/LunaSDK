/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Assert.hpp
* @author JXMaster
* @date 2018/10/26
 */
#pragma once
#include "Base.hpp"

#ifndef LUNA_RUNTIME_API
#define LUNA_RUNTIME_API
#endif

//! @addtogroup Runtime
//! @{
//! @defgroup RuntimeAssert Assertions
//! @}

//! @addtogroup RuntimeAssert
//! @{

namespace Luna
{
    //! Reports an assertion failure information to the underlying OS or CRT.
    //! @details This function works in all builds, and can be called even if the runtime is not initialized.
    //! If a custom assertion handler is installed via @ref set_assert_handler, that handler is invoked;
    //! otherwise @ref default_assert_fail is called.
    //! @param[in] msg The UTF-8 error message to show.
    //! @param[in] file The UTF-8 name of the file that causes the panic.
    //! @param[in] line The code line the assertion is placed.
    LUNA_RUNTIME_API void assert_fail(const c8* msg, const c8* file, u32 line);

    //! The callback function type invoked when an assertion fails.
    //! @param[in] msg The UTF-8 error message.
    //! @param[in] file The UTF-8 source file path where the assertion failed.
    //! @param[in] line The source line number where the assertion failed.
    //! @param[in] userdata The user-provided context pointer registered with @ref set_assert_handler.
    using assert_handler_t = void(const c8* msg, const c8* file, u32 line, void* userdata);

    //! Performs the default platform assertion failure behavior.
    //! @details Works in all builds and can be called before @ref Luna::init or after @ref Luna::close.
    //! @param[in] msg The UTF-8 error message to show.
    //! @param[in] file The UTF-8 name of the file that causes the assertion failure.
    //! @param[in] line The source line number where the assertion is placed.
    LUNA_RUNTIME_API void default_assert_fail(const c8* msg, const c8* file, u32 line);

    //! Sets a custom global assertion failure handler.
    //! @details Pass `nullptr` to restore @ref default_assert_fail. Thread-safe and safe to call before
    //! @ref Luna::init or after @ref Luna::close. The handler must not rely on Runtime heap services if
    //! an assertion can fire outside Runtime lifetime.
    //! @param[in] handler The handler callback, or `nullptr` to restore default behavior.
    //! @param[in] userdata Optional opaque context pointer passed back to `handler`. Ignored when `handler` is `nullptr`.
    LUNA_RUNTIME_API void set_assert_handler(assert_handler_t* handler, void* userdata = nullptr);

    //! Gets the currently installed custom assertion failure handler.
    //! @param[out] out_userdata If not `nullptr`, receives the userdata pointer associated with the active handler,
    //! or `nullptr` if the default handler is active.
    //! @return Returns the installed custom assertion failure handler, or `nullptr` if @ref default_assert_fail is active.
    LUNA_RUNTIME_API assert_handler_t* get_assert_handler(void** out_userdata = nullptr);

    //! Enables or disables interactive assertion dialogs in @ref default_assert_fail (for example, Windows CRT dialogs).
    //! @details When disabled, @ref default_assert_fail writes diagnostics to standard error, flushes, and aborts
    //! without blocking on UI dialogs. Safe to call before @ref Luna::init or after @ref Luna::close.
    //! @param[in] enabled `true` to permit interactive dialogs, `false` to suppress them.
    LUNA_RUNTIME_API void set_assert_dialog_enabled(bool enabled);

    //! Queries whether interactive assertion dialogs are enabled for @ref default_assert_fail.
    //! @return Returns `true` if interactive dialogs are enabled, `false` otherwise.
    LUNA_RUNTIME_API bool is_assert_dialog_enabled();

    //! Triggers a debug break, pauses the program and attaches the debugger to the program.
    //! @details This only works in debug build.
    LUNA_RUNTIME_API void debug_break();
}

#define luna_u8_string_(s) (const Luna::c8*) u8 ## s
#define luna_u8_string(s) luna_u8_string_(s)

//! Evaluates the given expression, and if the result value cannot pass `if` statement, calls `assert_fail`.
//! This function works in all builds.
#define luassert_always(_condition) (void)(                                                   \
            (!!(_condition)) ||                                                               \
            (::Luna::assert_fail((const Luna::c8*)u8###_condition, luna_u8_string(__FILE__), (unsigned)(__LINE__)), 0)       \
        )

//! Same as @ref luassert_always, but displays a custom message instead of the expression.
#define luassert_msg_always(_condition, _message) (void)(                                     \
            (!!(_condition)) ||                                                               \
            (::Luna::assert_fail((const Luna::c8*)u8##_message, luna_u8_string(__FILE__), (unsigned)(__LINE__)), 0)         \
        )

//! Triggers an assertion failure directly.
#define lupanic_always() luassert_msg_always(false, "Panic has been called.")

//! Triggers an assertion failure with custom message.
#define lupanic_msg_always(_message) luassert_msg_always(false, _message)

#ifdef LUNA_DEBUG
//! Checks whether the specified condition evaluates to a non-zero value, and reports an assertion failure if not.
//! @details This only works in Debug compile mode.
//! @param[in] _condition The condition to evaluate.
#define luassert(_condition) luassert_always(_condition)
//! Reports an assertion failure immediately.
//! @details This only works in Debug compile mode.
#define lupanic() lupanic_always()
//! Checks whether the specified condition evaluates to a non-zero value, and reports an assertion failure with the user-defined message if not.
//! @details This only works in Debug compile mode.
//! @param[in] _condition The condition to evaluate.
//! @param[in] _message The message to output along with the assertion failure.
#define luassert_msg(_condition, _message) luassert_msg_always(_condition, _message)
//! Reports an assertion failure immediately.
//! @details This only works in Debug compile mode.
//! @param[in] _message The message to output along with the assertion failure.
#define lupanic_msg(_message) lupanic_msg_always(_message)
#else
#define luassert(_condition) ((void)0)
#define lupanic() ((void)0)
#define luassert_msg(_condition, _message) ((void)0)
#define lupanic_msg(_message) ((void)0)
#endif

#ifdef LUNA_ENABLE_API_VALIDATION
//! Checks whether the specified condition evaluates to a non-zero value, and reports an assertion failure if not.
//! @details This only works when contract assertion option is enabled.
//! @param[in] _condition The condition to evaluate.
#define lucheck(_condition) luassert_always(_condition)
//! Checks whether the specified condition evaluates to a non-zero value, and reports an assertion failure with the user-defined message if not.
//! @details This only works when contract assertion option is enabled.
//! @param[in] _condition The condition to evaluate.
//! @param[in] _message The message to output along with the assertion failure.
#define lucheck_msg(_condition, _message) luassert_msg_always(_condition, _message)
#else
#define lucheck(_condition) ((void)0)
#define lucheck_msg(_condition, _message) ((void)0)
#endif

//! @}