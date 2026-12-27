/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLS.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TLS_API LUNA_EXPORT
#include "TLSImpl.hpp"
#include "TLS.meta.generated.hpp"
#include <mbedtls/threading.h>
#include <psa/crypto.h>
#include <psa/crypto_extra.h>

#ifdef _MSC_VER
// TF-PSA-Crypto obtains entropy through BCryptGenRandom.
#pragma comment(lib, "bcrypt.lib")
#endif

namespace Luna::TLS
{
    struct TLSModule : Module
    {
        const c8* get_name() override { return "TLS"; }

        RV on_register() override
        {
            if(!register_error_category(ERROR_CATEGORY, "TLS") ||
                !register_error_code(E_KEY_MISMATCH, "key_mismatch", "The key does not match the leaf certificate.") ||
                !register_error_code(E_BAD_PASSWORD, "bad_password", "The private key password is missing or incorrect.") ||
                !register_error_code(E_CERTIFICATE_VERIFY_FAILED, "certificate_verify_failed", "Peer certificate verification failed.") ||
                !register_error_code(E_PROTOCOL_ERROR, "protocol_error", "TLS negotiation or record processing failed.") ||
                !register_error_code(E_TRUNCATED, "truncated", "Transport EOF before the TLS close alert."))
                return E_ALREADY_EXISTS;
            return ok;
        }

        RV on_init() override
        {
#ifdef MBEDTLS_THREADING_ALT
            // PSA owns process-wide key slots and random state shared by independent connections.
            mbedtls_threading_set_alt(
                [](SRWLOCK* lock) { InitializeSRWLock(lock); return 0; },
                [](SRWLOCK*) {},
                [](SRWLOCK* lock) { AcquireSRWLockExclusive(lock); return 0; },
                [](SRWLOCK* lock) { ReleaseSRWLockExclusive(lock); return 0; },
                [](CONDITION_VARIABLE* cv) { InitializeConditionVariable(cv); return 0; },
                [](CONDITION_VARIABLE*) {},
                [](CONDITION_VARIABLE* cv) { WakeConditionVariable(cv); return 0; },
                [](CONDITION_VARIABLE* cv) { WakeAllConditionVariable(cv); return 0; },
                [](CONDITION_VARIABLE* cv, SRWLOCK* lock)
                {
                    return SleepConditionVariableSRW(cv, lock, INFINITE, 0) ? 0 : MBEDTLS_ERR_THREADING_USAGE_ERROR;
                });
#endif
            if(psa_crypto_init() != PSA_SUCCESS)
            {
                on_close();
                return E_BAD_PLATFORM_CALL;
            }
            Meta::register_TLS_types();
            return ok;
        }

        void on_close() override
        {
            mbedtls_psa_crypto_free();
#ifdef MBEDTLS_THREADING_ALT
            mbedtls_threading_free_alt();
#endif
        }
    };

    LUNA_TLS_API Module* module_tls()
    {
        static TLSModule module;
        return &module;
    }
}
