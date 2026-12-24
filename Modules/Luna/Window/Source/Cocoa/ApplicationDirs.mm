/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ApplicationDirs.mm
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "../Window.hpp"
#import <Foundation/Foundation.h>

namespace Luna
{
    namespace Window
    {
        static R<Path> query_foundation_directory(NSSearchPathDirectory directory, const c8* name)
        {
            @autoreleasepool
            {
                NSArray<NSString*>* paths = NSSearchPathForDirectoriesInDomains(directory, NSUserDomainMask, YES);
                NSString* first = [paths firstObject];
                const char* utf8 = first ? [first fileSystemRepresentation] : nullptr;
                if(!utf8 || !utf8[0])
                {
                    return set_error(E_BAD_PLATFORM_CALL,
                        "NSSearchPathForDirectoriesInDomains(%s) returned an empty path.", name);
                }
                Path result(utf8);
                if(!test_flags(result.flags(), PathFlag::absolute))
                {
                    return set_error(E_BAD_PLATFORM_CALL,
                        "NSSearchPathForDirectoriesInDomains(%s) did not return an absolute path.", name);
                }
                return result;
            }
        }

        R<Path> platform_get_application_data_dir()
        {
            return query_foundation_directory(NSApplicationSupportDirectory, "NSApplicationSupportDirectory");
        }

        R<Path> platform_get_application_cache_dir()
        {
            return query_foundation_directory(NSCachesDirectory, "NSCachesDirectory");
        }
    }
}
