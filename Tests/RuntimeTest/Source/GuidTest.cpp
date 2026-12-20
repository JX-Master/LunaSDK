/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file GuidTest.cpp
* @author JXMaster
* @date 2026/8/25
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/HashSet.hpp>
#include <Luna/Runtime/Random.hpp>
#include <Luna/Runtime/Thread.hpp>

namespace Luna
{
    namespace
    {
        constexpr const c8* TEST_GUID_STRING = "123e4567-e89b-12d3-a456-426614174000";
        constexpr Guid TEST_GUID(TEST_GUID_STRING);

        constexpr bool guid_constexpr_test()
        {
            c8 buffer[GUID_STRING_LENGTH]{};
            if(!encode_guid(TEST_GUID, buffer, sizeof(buffer)).valid()) return false;
            for(usize i = 0; i < GUID_STRING_LENGTH; ++i)
            {
                if(buffer[i] != TEST_GUID_STRING[i]) return false;
            }
            Guid decoded;
            if(!decode_guid(buffer, sizeof(buffer), decoded).valid()) return false;
            return decoded == TEST_GUID;
        }

        static_assert(guid_constexpr_test());

        void secure_random_bytes_test()
        {
            auto generator = new_random_number_generator(42);
            u64 first = generator->gen_u64();
            generator->set_seed(42);
            lupanic_if_failed(secure_random_bytes(nullptr, 0));
            luassert_always(secure_random_bytes(nullptr, 1).errcode() == E_BAD_ARGUMENTS);
            u8 bytes[4099] = {};
            bytes[0] = 0x5a;
            bytes[4098] = 0xa5;
            lupanic_if_failed(secure_random_bytes(bytes, 0));
            luassert_always(bytes[0] == 0x5a);
            lupanic_if_failed(secure_random_bytes(bytes + 1, 4097));
            luassert_always(bytes[0] == 0x5a && bytes[4098] == 0xa5);
            u8 zeroes[32] = {};
            luassert_always(memcmp(bytes + 1, zeroes, sizeof(zeroes)) != 0);
            luassert_always(memcmp(bytes + 4098 - sizeof(zeroes), zeroes, sizeof(zeroes)) != 0);
            luassert_always(generator->gen_u64() == first);
        }

        struct UUIDBatch
        {
            Guid ids[256];
        };

        void generate_uuids(void* data)
        {
            auto& batch = *(UUIDBatch*)data;
            for(Guid& id : batch.ids)
            {
                auto result = new_uuid_v4();
                lupanic_if_failed(result);
                id = result.get();
            }
        }

        void uuid_v4_test()
        {
            UUIDBatch batches[4];
            Vector<Ref<IThread>> workers;
            for(auto& batch : batches)
            {
                auto thread = new_thread(generate_uuids, &batch);
                lupanic_if_failed(thread);
                workers.push_back(move(thread.get()));
            }
            for(auto& worker : workers) worker->wait();
            HashSet<Guid> seen;
            for(const auto& batch : batches)
            {
                for(const Guid& id : batch.ids)
                {
                    luassert_always(seen.insert(id).second);
                    c8 text[GUID_STRING_LENGTH];
                    lupanic_if_failed(encode_guid(id, text, sizeof(text)));
                    luassert_always(text[14] == '4');
                    luassert_always(text[19] == '8' || text[19] == '9' || text[19] == 'a' || text[19] == 'b');
                    Guid decoded;
                    lupanic_if_failed(decode_guid(text, sizeof(text), decoded));
                    luassert_always(decoded == id);
                }
            }
        }
    }

    void guid_test()
    {
        secure_random_bytes_test();
        uuid_v4_test();
        c8 buffer[GUID_STRING_LENGTH + 1];
        for(usize i = 0; i < sizeof(buffer); ++i) buffer[i] = '?';
        luassert_always(succeeded(encode_guid(TEST_GUID, buffer, sizeof(buffer))));
        luassert_always(buffer[GUID_STRING_LENGTH] == '?');
        for(usize i = 0; i < GUID_STRING_LENGTH; ++i)
        {
            luassert_always(buffer[i] == TEST_GUID_STRING[i]);
        }

        luassert_always(encode_guid(TEST_GUID, nullptr, GUID_STRING_LENGTH).errcode() == E_BAD_ARGUMENTS);
        luassert_always(encode_guid(TEST_GUID, buffer, GUID_STRING_LENGTH - 1).errcode() ==
            E_INSUFFICIENT_USER_BUFFER);

        Guid decoded;
        luassert_always(succeeded(decode_guid(buffer, GUID_STRING_LENGTH, decoded)));
        luassert_always(decoded == TEST_GUID);
        constexpr const c8* braced = "{123E4567-E89B-12D3-A456-426614174000}";
        luassert_always(succeeded(decode_guid(braced, GUID_STRING_LENGTH + 2, decoded)));
        luassert_always(decoded == TEST_GUID);

        Guid unchanged(1, 2);
        c8 invalid[GUID_STRING_LENGTH];
        for(usize i = 0; i < GUID_STRING_LENGTH; ++i) invalid[i] = TEST_GUID_STRING[i];
        invalid[0] = 'x';
        luassert_always(decode_guid(invalid, sizeof(invalid), unchanged).errcode() == E_BAD_DATA);
        luassert_always(unchanged == Guid(1, 2));
        luassert_always(decode_guid(TEST_GUID_STRING, GUID_STRING_LENGTH - 1, unchanged).errcode() == E_BAD_DATA);
        luassert_always(decode_guid(nullptr, GUID_STRING_LENGTH, unchanged).errcode() == E_BAD_ARGUMENTS);
    }
}
