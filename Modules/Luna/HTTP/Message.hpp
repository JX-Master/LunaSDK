/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Message.hpp
* @author JXMaster
* @date 2026/8/19
* @brief HTTP message types.
*/
#pragma once
#include <Luna/Network/Network.hpp>
#include <Luna/Runtime/Blob.hpp>
#include <Luna/Runtime/Functional.hpp>
#include <Luna/Runtime/Interface.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Name.hpp>
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Vector.hpp>

#ifndef LUNA_HTTP_API
#define LUNA_HTTP_API
#endif

namespace Luna
{
    //! @addtogroup HTTP HTTP
    //! @{

    namespace HTTP
    {
        //! Specifies the HTTP protocol version of a received message.
        enum class HTTPVersion : u8
        {
            //! HTTP/1.0. The initial server closes the connection after its response.
            http_1_0,
            //! HTTP/1.1. The connection is persistent unless either endpoint requests closure.
            http_1_1,
        };

        //! Stores one HTTP header or trailer field line.
        struct Header
        {
            //! The field name.
            //! @details Received names are validated and normalized to lowercase ASCII. Field names
            //! are case-insensitive identifiers, so application-created names should also be lowercase.
            Name name;
            //! The field value after leading and trailing optional whitespace is removed.
            String value;
        };

        //! Stores one completely received HTTP request.
        struct Request
        {
            //! The case-sensitive HTTP method token.
            Name method;
            //! The request-target exactly as received on the request line.
            String target;
            //! The path derived from the request-target without percent-decoding or normalization.
            String path;
            //! The query derived from the request-target without the leading question mark.
            String query;
            //! The received HTTP protocol version.
            HTTPVersion version = HTTPVersion::http_1_1;
            //! Header field lines in received order. Duplicate names are preserved.
            Vector<Header> headers;
            //! Trailer field lines in received order. Duplicate names are preserved.
            Vector<Header> trailers;
            //! The decoded request content. Chunk framing is not included.
            Blob body;
            //! The remote TCP endpoint that sent this request.
            Network::SocketAddress remote_address = {};
        };

        //! Describes one HTTP response returned by a request handler.
        struct Response
        {
            //! The final HTTP status code in the range 200 through 599.
            u16 status_code = 200;
            //! Application response field lines.
            //! @details `content-length`, `transfer-encoding`, and `connection` are controlled by the
            //! server and are ignored when supplied here. Other names and all values are validated
            //! before serialization.
            Vector<Header> headers;
            //! The response content.
            Blob body;
            //! Requests connection closure after this response is completely sent.
            bool close_connection = false;
        };


        //! Describes a buffered request to one origin.
        struct ClientRequest
        {
            //! Case-sensitive method token.
            Name method = Name("GET");
            //! Origin-form path and optional query, already escaped.
            String target = "/";
            //! Application fields. The client supplies authority, framing and connection fields.
            Vector<Header> headers;
            //! Complete request content.
            Blob body;
        };

        //! Describes a received final response before body delivery.
        struct ResponseHead
        {
            //! Wire protocol of the response.
            HTTPVersion version = HTTPVersion::http_1_1;
            //! Final HTTP status. A 4xx or 5xx is a valid response.
            u16 status_code = 0;
            //! Reason phrase as sent by the peer.
            String reason_phrase;
            //! Ordered fields including duplicates.
            Vector<Header> headers;
        };

        //! Owns a completed result transferred by @ref IExchange::take_response.
        struct ClientResponse
        {
            //! Final response metadata.
            ResponseHead head;
            //! Ordered trailer fields from the terminating chunk.
            Vector<Header> trailers;
            //! Decoded content in buffered mode. Empty in streaming mode.
            Blob body;
        };
    }

    //! @}
}
