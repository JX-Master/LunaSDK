/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Codec.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include "Codec.hpp"
#include <Luna/Runtime/Algorithm.hpp>
#include <stdio.h>

namespace Luna::HTTP
{
    static bool is_token_char(u8 ch)
    {
        if((ch >= 'a' && ch <= 'z') ||
            (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9')) return true;
        switch(ch)
        {
        case '!': case '#': case '$': case '%': case '&': case '\'':
        case '*': case '+': case '-': case '.': case '^': case '_':
        case '`': case '|': case '~': return true;
        default: return false;
        }
    }

    static bool is_valid_token(const u8* data, usize size)
    {
        if(!size) return false;
        for(usize i = 0; i < size; ++i)
        {
            if(!is_token_char(data[i])) return false;
        }
        return true;
    }

    static bool ascii_equal_ignore_case(const c8* lhs, usize lhs_size, const c8* rhs, usize rhs_size)
    {
        if(lhs_size != rhs_size) return false;
        for(usize i = 0; i < lhs_size; ++i)
        {
            u8 a = (u8)lhs[i];
            u8 b = (u8)rhs[i];
            if(a >= 'A' && a <= 'Z') a = a - 'A' + 'a';
            if(b >= 'A' && b <= 'Z') b = b - 'A' + 'a';
            if(a != b) return false;
        }
        return true;
    }

    static bool name_equal_ignore_case(const Name& name, const c8* value)
    {
        return ascii_equal_ignore_case(name.c_str(), name.size(), value, strlen(value));
    }

    static bool value_equal_ignore_case(const String& value, const c8* expected)
    {
        return ascii_equal_ignore_case(value.data(), value.size(), expected, strlen(expected));
    }

    static void append_bytes(Vector<u8>& buffer, const void* data, usize size)
    {
        if(!size) return;
        usize old_size = buffer.size();
        buffer.resize(old_size + size);
        memcpy(buffer.data() + old_size, data, size);
    }

    static void append_text(Vector<u8>& buffer, const c8* text)
    {
        append_bytes(buffer, text, strlen(text));
    }

    static bool validate_field_value(const u8* data, usize size)
    {
        for(usize i = 0; i < size; ++i)
        {
            u8 ch = data[i];
            if(ch == '\t' || (ch >= 0x20 && ch != 0x7f)) continue;
            return false;
        }
        return true;
    }

    static bool parse_header_line(
        const u8* data,
        usize size,
        Header& header)
    {
        if(!size || data[0] == ' ' || data[0] == '\t') return false;
        usize colon = size;
        for(usize i = 0; i < size; ++i)
        {
            if(data[i] == ':')
            {
                colon = i;
                break;
            }
        }
        if(colon == size || !is_valid_token(data, colon)) return false;

        String lower_name((const c8*)data, colon);
        for(usize i = 0; i < lower_name.size(); ++i)
        {
            if(lower_name[i] >= 'A' && lower_name[i] <= 'Z')
            {
                lower_name[i] = lower_name[i] - 'A' + 'a';
            }
        }

        usize value_begin = colon + 1;
        while(value_begin < size && (data[value_begin] == ' ' || data[value_begin] == '\t'))
        {
            ++value_begin;
        }
        usize value_end = size;
        while(value_end > value_begin &&
            (data[value_end - 1] == ' ' || data[value_end - 1] == '\t'))
        {
            --value_end;
        }
        if(!validate_field_value(data + value_begin, value_end - value_begin)) return false;

        header.name = lower_name;
        header.value.assign((const c8*)data + value_begin, value_end - value_begin);
        return true;
    }

    static bool parse_decimal(const c8* data, usize size, u64& value)
    {
        if(!size) return false;
        u64 result = 0;
        for(usize i = 0; i < size; ++i)
        {
            c8 ch = data[i];
            if(ch < '0' || ch > '9') return false;
            usize digit = (usize)(ch - '0');
            if(result > (U64_MAX - digit) / 10) return false;
            result = result * 10 + digit;
        }
        value = result;
        return true;
    }

    static bool parse_content_length_value(
        const String& value,
        bool& has_length,
        u64& content_length)
    {
        usize begin = 0;
        bool found_value = false;
        while(begin <= value.size())
        {
            usize end = begin;
            while(end < value.size() && value[end] != ',') ++end;
            usize trimmed_begin = begin;
            usize trimmed_end = end;
            while(trimmed_begin < trimmed_end &&
                (value[trimmed_begin] == ' ' || value[trimmed_begin] == '\t')) ++trimmed_begin;
            while(trimmed_end > trimmed_begin &&
                (value[trimmed_end - 1] == ' ' || value[trimmed_end - 1] == '\t')) --trimmed_end;
            u64 parsed = 0;
            if(!parse_decimal(value.data() + trimmed_begin, trimmed_end - trimmed_begin, parsed))
            {
                return false;
            }
            if(has_length && parsed != content_length) return false;
            has_length = true;
            found_value = true;
            content_length = parsed;
            if(end == value.size()) break;
            begin = end + 1;
        }
        return found_value;
    }

    static bool parse_transfer_encoding(const Vector<Header>& headers, bool& chunked)
    {
        bool found = false;
        usize coding_count = 0;
        bool final_chunked = false;
        for(const Header& header : headers)
        {
            if(header.name != Name("transfer-encoding")) continue;
            found = true;
            usize begin = 0;
            while(begin <= header.value.size())
            {
                usize end = begin;
                while(end < header.value.size() && header.value[end] != ',') ++end;
                usize token_begin = begin;
                usize token_end = end;
                while(token_begin < token_end &&
                    (header.value[token_begin] == ' ' || header.value[token_begin] == '\t')) ++token_begin;
                while(token_end > token_begin &&
                    (header.value[token_end - 1] == ' ' || header.value[token_end - 1] == '\t')) --token_end;
                if(token_begin == token_end ||
                    !is_valid_token((const u8*)header.value.data() + token_begin, token_end - token_begin))
                {
                    return false;
                }
                ++coding_count;
                final_chunked = ascii_equal_ignore_case(
                    header.value.data() + token_begin,
                    token_end - token_begin,
                    "chunked",
                    7);
                if(end == header.value.size()) break;
                begin = end + 1;
            }
        }
        if(!found)
        {
            chunked = false;
            return true;
        }
        chunked = coding_count == 1 && final_chunked;
        return chunked;
    }

    static bool field_has_token(
        const Vector<Header>& headers,
        const Name& field_name,
        const c8* expected)
    {
        usize expected_size = strlen(expected);
        for(const Header& header : headers)
        {
            if(header.name != field_name) continue;
            usize begin = 0;
            while(begin <= header.value.size())
            {
                usize end = begin;
                while(end < header.value.size() && header.value[end] != ',') ++end;
                usize token_begin = begin;
                usize token_end = end;
                while(token_begin < token_end &&
                    (header.value[token_begin] == ' ' || header.value[token_begin] == '\t')) ++token_begin;
                while(token_end > token_begin &&
                    (header.value[token_end - 1] == ' ' || header.value[token_end - 1] == '\t')) --token_end;
                if(ascii_equal_ignore_case(
                    header.value.data() + token_begin,
                    token_end - token_begin,
                    expected,
                    expected_size)) return true;
                if(end == header.value.size()) break;
                begin = end + 1;
            }
        }
        return false;
    }

    static bool parse_hex_size(const u8* data, usize size, u64& value)
    {
        if(!size) return false;
        u64 result = 0;
        for(usize i = 0; i < size; ++i)
        {
            u8 ch = data[i];
            usize digit = 0;
            if(ch >= '0' && ch <= '9') digit = ch - '0';
            else if(ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
            else if(ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
            else return false;
            if(result > (U64_MAX - digit) / 16) return false;
            result = result * 16 + digit;
        }
        value = result;
        return true;
    }

    static bool is_forbidden_trailer(const Name& name)
    {
        return name == Name("content-length") ||
            name == Name("transfer-encoding") ||
            name == Name("host") ||
            name == Name("connection") ||
            name == Name("trailer") ||
            name == Name("te") ||
            name == Name("upgrade") ||
            name == Name("authorization") ||
            name == Name("proxy-authorization") ||
            name == Name("proxy-authenticate") ||
            name == Name("www-authenticate") ||
            name == Name("cookie") ||
            name == Name("set-cookie") ||
            name == Name("content-encoding") ||
            name == Name("content-range") ||
            name == Name("content-type");
    }

    static void derive_target_parts(Request& request)
    {
        const c8* target = request.target.data();
        usize target_size = request.target.size();
        usize path_begin = 0;
        if(target_size >= 7 &&
            (ascii_equal_ignore_case(target, 7, "http://", 7) ||
            (target_size >= 8 && ascii_equal_ignore_case(target, 8, "https://", 8))))
        {
            usize scheme_end = 0;
            while(scheme_end + 2 < target_size &&
                !(target[scheme_end] == ':' && target[scheme_end + 1] == '/' && target[scheme_end + 2] == '/'))
            {
                ++scheme_end;
            }
            path_begin = scheme_end + 3;
            while(path_begin < target_size && target[path_begin] != '/' && target[path_begin] != '?')
            {
                ++path_begin;
            }
        }
        usize query = path_begin;
        while(query < target_size && target[query] != '?') ++query;
        if(path_begin == target_size || target[path_begin] == '?') request.path = "/";
        else request.path.assign(target + path_begin, query - path_begin);
        if(query < target_size) request.query.assign(target + query + 1, target_size - query - 1);
    }

    static u16 request_line(const u8* data, usize request_line_end, Request& request)
    {
        usize first_space = request_line_end;
        usize second_space = request_line_end;
        for(usize i = 0; i < request_line_end; ++i)
        {
            if(data[i] != ' ') continue;
            if(first_space == request_line_end) first_space = i;
            else
            {
                second_space = i;
                break;
            }
        }
        if(first_space == request_line_end || second_space == request_line_end ||
            second_space + 1 >= request_line_end ||
            !is_valid_token(data, first_space))
        {
            return 400;
        }
        for(usize i = second_space + 1; i < request_line_end; ++i)
        {
            if(data[i] == ' ')
            {
                return 400;
            }
        }
        usize target_begin = first_space + 1;
        usize target_size = second_space - target_begin;
        if(!target_size)
        {
            return 400;
        }
        for(usize i = target_begin; i < second_space; ++i)
        {
            if(data[i] <= 0x20 || data[i] >= 0x7f)
            {
                return 400;
            }
        }
        const u8* version = data + second_space + 1;
        usize version_size = request_line_end - second_space - 1;
        if(version_size == 8 && memcmp(version, "HTTP/1.1", 8) == 0)
        {
            request.version = HTTPVersion::http_1_1;
        }
        else if(version_size == 8 && memcmp(version, "HTTP/1.0", 8) == 0)
        {
            request.version = HTTPVersion::http_1_0;
        }
        else
        {
            return 505;
        }
        request.method = Name((const c8*)data, first_space);
        request.target.assign((const c8*)data + target_begin, target_size);
        derive_target_parts(request);

        return 0;
    }

    static bool response_line(const String& line, ResponseHead& head)
    {
        const c8* p = line.data();
        if(line.size() < 12 || p[8] != ' ' || (line.size() > 12 && p[12] != ' ')) return false;
        if(!memcmp(p, "HTTP/1.1", 8)) head.version = HTTPVersion::http_1_1;
        else if(!memcmp(p, "HTTP/1.0", 8)) head.version = HTTPVersion::http_1_0;
        else return false;
        u64 code;
        if(!parse_decimal(p + 9, 3, code) || code < 100 || code > 599) return false;
        const c8* phrase = line.size() > 12 ? p + 13 : "";
        usize phrase_size = line.size() > 12 ? line.size() - 13 : 0;
        if(!validate_field_value((const u8*)phrase, phrase_size)) return false;
        head.status_code = (u16)code;
        head.reason_phrase.assign(phrase, phrase_size);
        return true;
    }

    void Body::append(Input& input, usize count, u64 limit)
    {
        if(capacity)
        {
            if(!storage.size()) storage.resize(capacity, false);
            usize tail = (front + used) % capacity;
            usize prefix = min(count, capacity - tail);
            memcpy((u8*)storage.data() + tail, input.data, prefix);
            if(prefix < count) memcpy(storage.data(), input.data + prefix, count - prefix);
            used += count;
        }
        else
        {
            usize end = (usize)total + count;
            if(end > storage.size())
            {
                usize growth = (usize)min(limit - storage.size(), (u64)storage.size());
                storage.resize(max(end, storage.size() + growth));
            }
            memcpy((u8*)storage.data() + total, input.data, count);
        }
        input.advance(count);
        total += count;
    }

    usize Body::drain(void* buffer, usize size)
    {
        usize count = min(size, used);
        if(!count) return 0;
        usize prefix = min(count, capacity - front);
        memcpy(buffer, (u8*)storage.data() + front, prefix);
        if(prefix < count) memcpy((u8*)buffer + prefix, storage.data(), count - prefix);
        front = (front + count) % capacity;
        used -= count;
        return count;
    }

    Blob Body::finish()
    {
        if(capacity) storage.clear();
        else if(storage.size() != total) storage.resize((usize)total);
        return move(storage);
    }

    // Zero denotes a complete line, one denotes incomplete input, other values are HTTP errors.
    static constexpr u16 INCOMPLETE = 1;

    u16 Decoder::read_line(Input& input, usize max_length, u16 overflow)
    {
        while(input.size)
        {
            u8 ch = input.data[0];
            input.advance(1);
            if(cr)
            {
                cr = false;
                return ch == '\n' ? 0 : 400;
            }
            if(ch == '\r') cr = true;
            else if(ch == '\n') return 400;
            else if(line.size() >= max_length) return overflow;
            else line.push_back((c8)ch);
        }
        return INCOMPLETE;
    }

    u16 Decoder::read_fields(Input& input, const Limits& limits, Vector<Header>& fields)
    {
        for(;;)
        {
            if(limits.section - section_size < 2) return 431;
            u16 result = read_line(input, limits.section - section_size - 2, 431);
            if(result) return result;
            if(line.empty())
            {
                section_size = 0;
                return 0;
            }
            if(fields.size() >= limits.fields) return 431;
            Header field;
            if(!parse_header_line((const u8*)line.data(), line.size(), field) ||
                (phase == Phase::trailers && is_forbidden_trailer(field.name))) return 400;
            fields.push_back(move(field));
            section_size += line.size() + 2;
            line.clear();
        }
    }

    u16 Decoder::framing(const Vector<Header>& fields, const Limits& limits, HTTPVersion version,
        bool request, bool no_content)
    {
        bool length = false;
        bool chunked = false;
        bool host = false;
        for(const Header& field : fields)
        {
            if(field.name == Name("content-length"))
            {
                if(!parse_content_length_value(field.value, length, remaining)) return 400;
            }
            else if(request && field.name == Name("host"))
            {
                if(host || field.value.empty()) return 400;
                host = true;
            }
            else if(request && field.name == Name("expect"))
            {
                if(expect_continue || version != HTTPVersion::http_1_1 ||
                    !value_equal_ignore_case(field.value, "100-continue")) return 417;
                expect_continue = true;
            }
        }
        if(request && version == HTTPVersion::http_1_1 && !host) return 400;
        if(!parse_transfer_encoding(fields, chunked) ||
            (chunked && (length || version == HTTPVersion::http_1_0))) return 400;
        close = version == HTTPVersion::http_1_0 || field_has_token(fields, Name("connection"), "close");
        if(no_content) phase = Phase::done;
        else if(chunked) phase = Phase::chunk_size;
        else if(request || length)
        {
            if(remaining > limits.body) return 413;
            phase = remaining ? Phase::fixed : Phase::done;
        }
        else
        {
            close = true;
            phase = Phase::until_close;
        }
        return 0;
    }

    static bool parse_chunk_line(const String& line, u64& size)
    {
        const u8* p = (const u8*)line.data();
        usize i = 0;
        while(i < line.size() && p[i] != ';' && p[i] != ' ' && p[i] != '\t') ++i;
        if(!parse_hex_size(p, i, size)) return false;
        auto skip_spaces = [&]() { while(i < line.size() && (p[i] == ' ' || p[i] == '\t')) ++i; };
        auto token = [&]()
        {
            usize start = i;
            while(i < line.size() && is_token_char(p[i])) ++i;
            return i != start;
        };
        while(i < line.size())
        {
            skip_spaces();
            if(i == line.size() || p[i++] != ';') return false;
            skip_spaces();
            if(!token()) return false;
            skip_spaces();
            if(i == line.size() || p[i] != '=') continue;
            ++i;
            skip_spaces();
            if(i < line.size() && p[i] == '"')
            {
                ++i;
                while(i < line.size() && p[i] != '"')
                {
                    if(p[i] == '\\' && ++i == line.size()) return false;
                    if(!validate_field_value(p + i++, 1)) return false;
                }
                if(i == line.size()) return false;
                ++i;
            }
            else if(!token()) return false;
        }
        return true;
    }

    u16 Decoder::content(Input& input, const Limits& limits, Vector<Header>& trailers)
    {
        while(input.size && !complete() && !body.full())
        {
            if(phase == Phase::trailers)
            {
                u16 result = read_fields(input, limits, trailers);
                if(result) return result;
                phase = Phase::done;
            }
            else if(phase == Phase::chunk_size || phase == Phase::chunk_end)
            {
                u16 result = read_line(input, phase == Phase::chunk_end ? 0 : limits.section, 400);
                if(result) return result;
                if(phase == Phase::chunk_end) phase = Phase::chunk_size;
                else
                {
                    if(!parse_chunk_line(line, remaining)) return 400;
                    if(remaining > limits.body - body.total) return 413;
                    phase = remaining ? Phase::chunk_data : Phase::trailers;
                    line.clear();
                }
            }
            else
            {
                usize count = input.size;
                if(phase != Phase::until_close) count = (usize)min((u64)count, remaining);
                if(body.capacity) count = min(count, body.capacity - body.used);
                if(count > limits.body - body.total) return 413;
                body.append(input, count, limits.body);
                if(phase != Phase::until_close)
                {
                    remaining -= count;
                    if(!remaining) phase = phase == Phase::fixed ? Phase::done : Phase::chunk_end;
                }
            }
        }
        return 0;
    }

    u16 Decoder::request(Input& input, const Limits& limits, Request& request)
    {
        if(phase == Phase::start_line)
        {
            u16 result = read_line(input, limits.line, 414);
            if(result) return result == INCOMPLETE ? 0 : result;
            result = request_line((const u8*)line.data(), line.size(), request);
            if(result) return result;
            line.clear();
            phase = Phase::headers;
        }
        if(phase == Phase::headers)
        {
            u16 result = read_fields(input, limits, request.headers);
            if(result) return result == INCOMPLETE ? 0 : result;
            result = framing(request.headers, limits, request.version, true, false);
            if(result) return result;
        }
        u16 result = content(input, limits, request.trailers);
        return result == INCOMPLETE ? 0 : result;
    }

    static RV response_error(u16 status)
    {
        if(status == INCOMPLETE || !status) return ok;
        if(status == 431 || status == 413 || status == 414) return E_DATA_TOO_BIG;
        return E_BAD_DATA;
    }

    static constexpr u8 MAX_INFORMATIONAL_RESPONSES = 8;

    RV Decoder::response(Input& input, const Limits& limits, bool head, ClientResponse& response)
    {
        while(!has_head())
        {
            if(phase == Phase::start_line)
            {
                u16 result = read_line(input, limits.line, 414);
                if(result) return response_error(result);
                if(!response_line(line, response.head)) return E_BAD_DATA;
                line.clear();
                phase = Phase::headers;
            }
            u16 result = read_fields(input, limits, response.head.headers);
            if(result) return response_error(result);
            u16 code = response.head.status_code;
            if(code == 101 || field_has_token(response.head.headers, Name("connection"), "upgrade"))
                return E_NOT_SUPPORTED;
            if(code < 200 && ++informational_count > MAX_INFORMATIONAL_RESPONSES)
            {
                response.head = ResponseHead();
                phase = Phase::start_line;
                return E_DATA_TOO_BIG;
            }
            result = framing(response.head.headers, limits, response.head.version, false,
                head || code < 200 || code == 204 || code == 304);
            if(result) return response_error(result);
            if(code < 200)
            {
                response.head = ResponseHead();
                remaining = 0;
                phase = Phase::start_line;
            }
        }
        return response_error(content(input, limits, response.trailers));
    }


    static const c8* reason_phrase(u16 status)
    {
        switch(status)
        {
        case 100: return "Continue";
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 206: return "Partial Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 307: return "Temporary Redirect";
        case 308: return "Permanent Redirect";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 411: return "Length Required";
        case 413: return "Content Too Large";
        case 414: return "URI Too Long";
        case 417: return "Expectation Failed";
        case 426: return "Upgrade Required";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        case 505: return "HTTP Version Not Supported";
        default: return "";
        }
    }

    static bool is_response_control_header(const Name& name)
    {
        return name_equal_ignore_case(name, "content-length") ||
            name_equal_ignore_case(name, "transfer-encoding") ||
            name_equal_ignore_case(name, "connection");
    }

    static bool response_has_no_content(u16 status)
    {
        return (status >= 100 && status < 200) || status == 204 || status == 304;
    }

    RV serialize_response(
        const Response& response,
        const Name& request_method,
        bool close_connection,
        Vector<u8>& output,
        usize limit)
    {
        if(response.status_code < 200 || response.status_code > 599) return E_BAD_DATA;
        c8 status_line[128];
        int status_line_size = snprintf(
            status_line,
            sizeof(status_line),
            "HTTP/1.1 %u %s\r\n",
            (u32)response.status_code,
            reason_phrase(response.status_code));
        if(status_line_size <= 0 || (usize)status_line_size >= sizeof(status_line)) return E_BAD_DATA;
        if((usize)status_line_size > limit) return E_DATA_TOO_BIG;
        append_bytes(output, status_line, (usize)status_line_size);

        for(const Header& header : response.headers)
        {
            if(is_response_control_header(header.name)) continue;
            usize space = limit - output.size();
            if(space < 4 || header.name.size() > space - 4 ||
                header.value.size() > space - 4 - header.name.size()) return E_DATA_TOO_BIG;
            if(!is_valid_token((const u8*)header.name.c_str(), header.name.size()) ||
                !validate_field_value((const u8*)header.value.data(), header.value.size()))
            {
                return E_BAD_DATA;
            }
            for(usize i = 0; i < header.name.size(); ++i)
            {
                u8 ch = (u8)header.name.c_str()[i];
                if(ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
                append_bytes(output, &ch, 1);
            }
            append_text(output, ": ");
            append_bytes(output, header.value.data(), header.value.size());
            append_text(output, "\r\n");
        }

        if(response.status_code != 204)
        {
            c8 length_line[64];
            int length_line_size = snprintf(
                length_line,
                sizeof(length_line),
                "content-length: %llu\r\n",
                (unsigned long long)response.body.size());
            if(length_line_size <= 0 || (usize)length_line_size >= sizeof(length_line)) return E_BAD_DATA;
            if((usize)length_line_size > limit - output.size()) return E_DATA_TOO_BIG;
            append_bytes(output, length_line, (usize)length_line_size);
        }
        if((close_connection ? sizeof("connection: close\r\n\r\n") - 1 : 2) > limit - output.size())
            return E_DATA_TOO_BIG;
        if(close_connection) append_text(output, "connection: close\r\n");
        append_text(output, "\r\n");

        bool head_request = request_method == Name("HEAD");
        if(!head_request && !response_has_no_content(response.status_code))
        {
            if(response.body.size() > limit - output.size()) return E_DATA_TOO_BIG;
            append_bytes(output, response.body.data(), response.body.size());
        }
        return ok;
    }

    void make_error_response(u16 status, bool close_connection, Vector<u8>& output)
    {
        const c8* phrase = reason_phrase(status);
        String body;
        c8 status_text[16];
        int status_size = snprintf(status_text, sizeof(status_text), "%u ", (u32)status);
        if(status_size > 0) body.append(status_text, (usize)status_size);
        body.append(phrase);
        body.push_back('\n');
        Response response;
        response.status_code = status;
        response.headers.push_back({Name("content-type"), String("text/plain; charset=utf-8")});
        response.body = Blob(body.data(), body.size());
        RV result = serialize_response(response, Name(), close_connection, output, USIZE_MAX);
        (void)result;
    }

    static bool method_omits_zero_content_length(const Name& method)
    {
        return method == Name("GET") || method == Name("HEAD") ||
            method == Name("DELETE") || method == Name("OPTIONS") || method == Name("TRACE");
    }

    bool serialize_request(const ClientRequest& request, const String& authority, Vector<u8>& output)
    {
        if(!is_valid_token((const u8*)request.method.c_str(), request.method.size()) ||
            request.method == Name("CONNECT") || request.target.empty() || request.target[0] != '/') return false;
        for(usize i = 0; i < request.target.size(); ++i)
        {
            u8 ch = request.target[i];
            if(ch == '%')
            {
                u64 escape;
                if(request.target.size() - i < 3 ||
                    !parse_hex_size((const u8*)request.target.data() + i + 1, 2, escape)) return false;
                i += 2;
            }
            else if(!ch || ch >= 127 || !(is_token_char(ch) || strchr(":/?@(),;=", ch)) ||
                ch == '#' || ch == '^' || ch == '`' || ch == '|') return false;
        }
        append_bytes(output, request.method.c_str(), request.method.size());
        append_text(output, " ");
        append_bytes(output, request.target.data(), request.target.size());
        append_text(output, " HTTP/1.1\r\nhost: ");
        append_bytes(output, authority.data(), authority.size());
        append_text(output, "\r\n");
        for(const Header& field : request.headers)
        {
            if(is_response_control_header(field.name) || name_equal_ignore_case(field.name, "host") ||
                name_equal_ignore_case(field.name, "upgrade") ||
                !is_valid_token((const u8*)field.name.c_str(), field.name.size()) ||
                !validate_field_value((const u8*)field.value.data(), field.value.size())) return false;
            append_bytes(output, field.name.c_str(), field.name.size());
            append_text(output, ": ");
            append_bytes(output, field.value.data(), field.value.size());
            append_text(output, "\r\n");
        }
        if(request.body.size() || !method_omits_zero_content_length(request.method))
        {
            c8 length[64];
            snprintf(length, sizeof(length), "content-length: %llu\r\n", (unsigned long long)request.body.size());
            append_text(output, length);
        }
        append_text(output, "\r\n");
        return true;
    }
}
