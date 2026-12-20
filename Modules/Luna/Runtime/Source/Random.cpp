/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Random.cpp
* @author JXMaster
* @date 2019/12/26
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_RUNTIME_API LUNA_EXPORT
#include "RandomImpl.hpp"
#include "ErrorImpl.hpp"
#include "Platform/Random.hpp"
#include "../Mutex.hpp"
#include <Luna/Runtime/Time.hpp>
namespace Luna
{
    std::mt19937 g_random_engine;
    Ref<IMutex> g_random_mutex;
    void random_init()
    {
        g_random_engine.seed((unsigned int)get_ticks());
        g_random_mutex = new_mutex();
    }
    void random_close()
    {
        g_random_mutex = nullptr;
    }
    LUNA_RUNTIME_API Ref<IRandom> new_random_number_generator(u32 initial_seed)
    {
        auto ret = new_object<Random>();
        ret->set_seed(initial_seed);
        return ret;
    }
    LUNA_RUNTIME_API u32 random_u32()
    {
        g_random_mutex->wait();
        u32 r = g_random_engine();
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API i32 random_i32()
    {
        g_random_mutex->wait();
        i32 r = (i32)g_random_engine();
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API u64 random_u64()
    {
        g_random_mutex->wait();
        u64 r = ((u64)g_random_engine()) + (((u64)g_random_engine()) << 32);
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API i64 random_i64()
    {
        g_random_mutex->wait();
        i64 r = ((i64)g_random_engine()) + (((i64)g_random_engine()) << 32);
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API f32 random_f32(f32 range_begin, f32 range_end)
    {
        g_random_mutex->wait();
        std::uniform_real_distribution<f32> dis(range_begin, range_end);
        f64 r = dis(g_random_engine);
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API f64 random_f64(f64 range_begin, f64 range_end)
    {
        g_random_mutex->wait();
        std::uniform_real_distribution<f64> dis(range_begin, range_end);
        f64 r = dis(g_random_engine);
        g_random_mutex->unlock();
        return r;
    }
    LUNA_RUNTIME_API RV secure_random_bytes(void* buffer, usize size)
    {
        if(!size) return ok;
        if(!buffer) return E_BAD_ARGUMENTS;
        return encode_platform_result(Platform::secure_random_bytes(buffer, size));
    }
    LUNA_RUNTIME_API R<Guid> new_uuid_v4()
    {
        Guid guid;
        RV result = secure_random_bytes(&guid, sizeof(guid));
        if(failed(result)) return result.errcode();
        // RFC 9562 section 5.4, expressed in the numeric halves used by encode_guid.
        guid.high = (guid.high & 0xffffffffffff0fffULL) | 0x4000ULL;
        guid.low = (guid.low & 0x3fffffffffffffffULL) | 0x8000000000000000ULL;
        return guid;
    }
}
