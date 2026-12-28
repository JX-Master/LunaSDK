/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Codec.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "../HTTP.hpp"

namespace Luna::HTTP
{
    struct Limits
    {
        usize line;
        usize section;
        usize fields;
        u64 body;
    };

    // The cursor points at the first unconsumed byte, including any pipelined message.
    struct Input
    {
        const u8* data;
        usize size;
        void advance(usize count) { data += count; size -= count; }
    };

    struct Body
    {
        Blob storage;
        usize capacity = 0; // Zero selects a growable, bounded blob.
        usize front = 0;
        usize used = 0;
        u64 total = 0;

        bool full() const { return capacity && used == capacity; }
        void append(Input& input, usize count, u64 limit);
        usize drain(void* buffer, usize size);
        Blob finish();
    };

    struct Decoder
    {
        enum class Phase : u8
        {
            start_line, headers, fixed, until_close, chunk_size, chunk_data, chunk_end, trailers, done
        };
        Phase phase = Phase::start_line;
        String line;
        bool cr = false;
        usize section_size = 0;
        u64 remaining = 0;
        bool close = false;
        bool expect_continue = false;
        u8 informational_count = 0;
        Body body;

        bool has_head() const { return phase != Phase::start_line && phase != Phase::headers; }
        bool complete() const { return phase == Phase::done; }
        bool started() const { return phase != Phase::start_line || !line.empty() || cr; }
        u16 request(Input& input, const Limits& limits, Request& request);
        RV response(Input& input, const Limits& limits, bool head, ClientResponse& response);

    private:
        u16 read_line(Input& input, usize max_length, u16 overflow);
        u16 read_fields(Input& input, const Limits& limits, Vector<Header>& fields);
        u16 framing(const Vector<Header>& fields, const Limits& limits, HTTPVersion version,
            bool request, bool no_content);
        u16 content(Input& input, const Limits& limits, Vector<Header>& trailers);
    };

    bool serialize_request(const ClientRequest& request, const String& authority, Vector<u8>& output);
    RV serialize_response(const Response& response, const Name& method, bool close, Vector<u8>& output, usize limit);
    void make_error_response(u16 status, bool close, Vector<u8>& output);
}
