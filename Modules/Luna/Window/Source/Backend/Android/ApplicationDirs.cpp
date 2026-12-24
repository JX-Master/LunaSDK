/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ApplicationDirs.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "../../Window.hpp"
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Unicode.hpp>
#include <jni.h>

extern "C"
{
#include "../../../Android/native_app_glue/android_native_app_glue.h"
#include <android/native_activity.h>
}

namespace Luna
{
    namespace Window
    {
        extern android_app* g_android_app;

        R<Path> platform_get_application_data_dir()
        {
            if(!g_android_app || !g_android_app->activity) return E_BAD_CALLING_TIME;
            const c8* internal_path = g_android_app->activity->internalDataPath;
            if(!internal_path || !internal_path[0])
            {
                return set_error(E_BAD_PLATFORM_CALL, "ANativeActivity::internalDataPath is empty.");
            }
            Path result(internal_path);
            if(!test_flags(result.flags(), PathFlag::absolute))
            {
                return set_error(E_BAD_PLATFORM_CALL, "ANativeActivity::internalDataPath is not an absolute path.");
            }
            return result;
        }

        R<Path> platform_get_application_cache_dir()
        {
            if(!g_android_app || !g_android_app->activity) return E_BAD_CALLING_TIME;
            ANativeActivity* activity = g_android_app->activity;
            JavaVM* vm = activity->vm;
            jobject activity_obj = activity->clazz;
            if(!vm || !activity_obj) return E_BAD_CALLING_TIME;

            JNIEnv* env = nullptr;
            bool attached = false;
            jint env_result = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
            if(env_result == JNI_EDETACHED)
            {
                if(vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env)
                {
                    return set_error(E_BAD_PLATFORM_CALL, "Failed to attach current thread to the Android JavaVM.");
                }
                attached = true;
            }
            else if(env_result != JNI_OK || !env)
            {
                return set_error(E_BAD_PLATFORM_CALL, "Failed to get JNIEnv from the Android JavaVM.");
            }

            jclass activity_class = nullptr;
            jobject cache_dir = nullptr;
            jclass file_class = nullptr;
            jstring path_string = nullptr;
            String utf8;
            bool ok_result = false;
            const c8* error_message = "Failed to query Android Context.getCacheDir().";

            do
            {
                activity_class = env->GetObjectClass(activity_obj);
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "GetObjectClass failed on NativeActivity."; break; }
                if(!activity_class) { error_message = "GetObjectClass returned null on NativeActivity."; break; }

                jmethodID get_cache_dir = env->GetMethodID(activity_class, "getCacheDir", "()Ljava/io/File;");
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "Failed to find Context.getCacheDir()."; break; }
                if(!get_cache_dir) { error_message = "Context.getCacheDir() method ID is null."; break; }

                cache_dir = env->CallObjectMethod(activity_obj, get_cache_dir);
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "Context.getCacheDir() threw an exception."; break; }
                if(!cache_dir) { error_message = "Context.getCacheDir() returned null."; break; }

                file_class = env->GetObjectClass(cache_dir);
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "GetObjectClass failed on cache File."; break; }
                if(!file_class) { error_message = "GetObjectClass returned null on cache File."; break; }

                jmethodID get_absolute_path = env->GetMethodID(file_class, "getAbsolutePath", "()Ljava/lang/String;");
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "Failed to find File.getAbsolutePath()."; break; }
                if(!get_absolute_path) { error_message = "File.getAbsolutePath() method ID is null."; break; }

                path_string = static_cast<jstring>(env->CallObjectMethod(cache_dir, get_absolute_path));
                if(env->ExceptionCheck()) { env->ExceptionClear(); error_message = "File.getAbsolutePath() threw an exception."; break; }
                if(!path_string) { error_message = "File.getAbsolutePath() returned null."; break; }

                jsize char_len = env->GetStringLength(path_string);
                const jchar* chars = env->GetStringChars(path_string, nullptr);
                if(!chars)
                {
                    if(env->ExceptionCheck()) env->ExceptionClear();
                    error_message = "GetStringChars failed on cache path string.";
                    break;
                }
                if(char_len > 0)
                {
                    utf16_to_utf8_str(utf8, reinterpret_cast<const c16*>(chars), static_cast<usize>(char_len));
                }
                env->ReleaseStringChars(path_string, chars);
                if(utf8.empty())
                {
                    error_message = "Context.getCacheDir() returned an empty path.";
                    break;
                }
                ok_result = true;
            } while(false);

            if(path_string) env->DeleteLocalRef(path_string);
            if(file_class) env->DeleteLocalRef(file_class);
            if(cache_dir) env->DeleteLocalRef(cache_dir);
            if(activity_class) env->DeleteLocalRef(activity_class);
            if(attached) vm->DetachCurrentThread();

            if(!ok_result)
            {
                return set_error(E_BAD_PLATFORM_CALL, "%s", error_message);
            }
            Path result(utf8);
            if(!test_flags(result.flags(), PathFlag::absolute))
            {
                return set_error(E_BAD_PLATFORM_CALL, "Context.getCacheDir() did not return an absolute path.");
            }
            return result;
        }
    }
}
