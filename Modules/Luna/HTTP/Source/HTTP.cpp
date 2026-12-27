/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTP.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_HTTP_API LUNA_EXPORT
#include "HTTPImpl.hpp"
#include "ClientImpl.hpp"
#include "HTTP.meta.generated.hpp"

namespace Luna::HTTP
{
    R<Ref<ITransport>> bind_tcp(Network::ITCPSocket* socket)
    {
        auto transport = new_object<TCPTransport>();
        transport->m_socket = socket;
        return Ref<ITransport>(transport);
    }

    RV TCPTransport::send(const void* data, usize size, usize* sent)
    {
        m_wait = Events::writable;
        RV result = m_socket->send(data, size, sent);
        return result.errcode() == E_INTERRUPTED ? RV(E_NOT_READY) : result;
    }

    RV TCPTransport::receive(void* data, usize size, usize* received)
    {
        m_wait = Events::readable;
        RV result = m_socket->receive(data, size, received);
        return result.errcode() == E_INTERRUPTED ? RV(E_NOT_READY) : result;
    }

    RV Channel::update(Network::ISocketPoller* poller)
    {
        if(registered == wait) return ok;
        RV result = poller->modify(token, wait);
        if(succeeded(result)) registered = wait;
        return result;
    }

    void Channel::release(Network::ISocketPoller* poller)
    {
        transport.reset();
        if(token)
        {
            RV removed = poller->remove(token);
            (void)removed;
            token = {};
        }
        if(socket) socket->close();
        socket.reset();
    }

    RV Channel::retry(RV result)
    {
        if(result.errcode() == E_NOT_READY)
        {
            wait = transport->get_wait_events();
            if(wait == Events::none) return E_BAD_DATA;
        }
        return result;
    }

    RV Channel::send(const void* data, usize size, usize& quota)
    {
        // Do not trim the attempt to this turn's budget. A retry must offer exactly the same slice.
        usize attempt = min(IO_SIZE, size - sent);
        usize count = 0;
        RV result = transport->send((const u8*)data + sent, attempt, &count);
        if(failed(result)) return retry(result);
        if(!count || count > attempt) return E_BAD_DATA;
        sent += count;
        quota -= min(quota, count);
        return ok;
    }

    RV Channel::receive(usize& quota)
    {
        if(!buffer.size()) buffer.resize(IO_SIZE, false);
        usize count = 0;
        RV result = transport->receive(buffer.data(), IO_SIZE, &count);
        if(failed(result)) return retry(result);
        if(count > IO_SIZE) return E_BAD_DATA;
        input = {(const u8*)buffer.data(), count};
        quota -= min(quota, count);
        return ok;
    }

    struct HTTPModule : public Module
    {
        virtual const c8* get_name() override { return "HTTP"; }

        virtual RV on_register() override
        {
            Meta::register_HTTP_types();
            return add_dependency_module(this, module_network());
        }
    };

    LUNA_HTTP_API Module* module_http()
    {
        static HTTPModule module;
        return &module;
    }
}
