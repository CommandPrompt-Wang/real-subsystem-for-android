// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "json.h"

#include <cstdio>

namespace {

void appendUtf8(std::string* out, unsigned int codePoint)
{
    if (codePoint < 0x80) {
        out->push_back(static_cast<char>(codePoint));
    } else if (codePoint < 0x800) {
        out->push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
        out->push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else if (codePoint < 0x10000) {
        out->push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
        out->push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
        out->push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(const std::string& text) : m_text(text) {}

    bool parseObject(std::map<std::string, std::string>* fields, std::string* error)
    {
        skipSpace();
        if (!consume('{')) {
            return fail("expect '{'", error);
        }
        skipSpace();
        if (consume('}')) {
            return expectEnd(error);
        }
        for (;;) {
            skipSpace();
            std::string key;
            if (!parseString(&key, error)) {
                return false;
            }
            skipSpace();
            if (!consume(':')) {
                return fail("expect ':'", error);
            }
            skipSpace();
            std::string value;
            if (!parseString(&value, error)) {
                return false;
            }
            (*fields)[key] = value;
            skipSpace();
            if (consume(',')) {
                continue;
            }
            if (consume('}')) {
                return expectEnd(error);
            }
            return fail("expect ',' or '}'", error);
        }
    }

private:
    bool consume(char expected)
    {
        if (m_pos < m_text.size() && m_text[m_pos] == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    void skipSpace()
    {
        while (m_pos < m_text.size()) {
            const char c = m_text[m_pos];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
                break;
            }
            ++m_pos;
        }
    }

    bool fail(const char* reason, std::string* error)
    {
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer), "%s at byte %zu", reason, m_pos);
        *error = buffer;
        return false;
    }

    bool expectEnd(std::string* error)
    {
        skipSpace();
        if (m_pos != m_text.size()) {
            return fail("trailing characters", error);
        }
        return true;
    }

    bool parseString(std::string* out, std::string* error)
    {
        if (!consume('"')) {
            return fail("expect string", error);
        }
        out->clear();
        while (m_pos < m_text.size()) {
            const char c = m_text[m_pos++];
            if (c == '"') {
                return true;
            }
            if (c != '\\') {
                out->push_back(c);
                continue;
            }
            if (m_pos >= m_text.size()) {
                break;
            }
            const char escape = m_text[m_pos++];
            switch (escape) {
            case '"':
            case '\\':
            case '/':
                out->push_back(escape);
                break;
            case 'b':
                out->push_back('\b');
                break;
            case 'f':
                out->push_back('\f');
                break;
            case 'n':
                out->push_back('\n');
                break;
            case 'r':
                out->push_back('\r');
                break;
            case 't':
                out->push_back('\t');
                break;
            case 'u': {
                unsigned int code = 0;
                if (!parseHex4(&code)) {
                    return fail("bad \\u escape", error);
                }
                if (code >= 0xD800 && code <= 0xDBFF) {
                    unsigned int low = 0;
                    if (!consume('\\') || !consume('u') || !parseHex4(&low) || low < 0xDC00 ||
                        low > 0xDFFF) {
                        return fail("lone high surrogate", error);
                    }
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                }
                appendUtf8(out, code);
                break;
            }
            default:
                return fail("unknown escape", error);
            }
        }
        return fail("unterminated string", error);
    }

    bool parseHex4(unsigned int* out)
    {
        if (m_pos + 4 > m_text.size()) {
            return false;
        }
        unsigned int value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = m_text[m_pos++];
            unsigned int digit = 0;
            if (c >= '0' && c <= '9') {
                digit = static_cast<unsigned int>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = static_cast<unsigned int>(c - 'a') + 10;
            } else if (c >= 'A' && c <= 'F') {
                digit = static_cast<unsigned int>(c - 'A') + 10;
            } else {
                return false;
            }
            value = (value << 4) | digit;
        }
        *out = value;
        return true;
    }

    const std::string& m_text;
    size_t m_pos = 0;
};

}  // namespace

bool parseJsonObject(const std::string& text, std::map<std::string, std::string>* fields,
                     std::string* error)
{
    Parser parser(text);
    return parser.parseObject(fields, error);
}
