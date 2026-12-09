#pragma once
#include <string>
#include <vector>
#include <map>
#include <cctype>
#include <cstdlib>
#include "md_parser.hpp"

namespace keyveil {

inline std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    out.push_back('"');
    return out;
}

inline std::string JsonEscapeW(const std::wstring& w) {
    return JsonEscape(WideToUtf8(w));
}

// Minimal strict JSON value parser for C++ <-> WebView2 bridge messages
struct JVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<JVal> a;
    std::map<std::string, JVal> o;

    const JVal* get(const std::string& k) const {
        if (type != Obj) return nullptr;
        auto it = o.find(k);
        return it == o.end() ? nullptr : &it->second;
    }
    std::string str(const std::string& k, const std::string& def = "") const {
        const JVal* v = get(k);
        return (v && v->type == Str) ? v->s : def;
    }
    std::wstring wstr(const std::string& k, const std::wstring& def = L"") const {
        const JVal* v = get(k);
        return (v && v->type == Str) ? Utf8ToWide(v->s) : def;
    }
    int num(const std::string& k, int def = 0) const {
        const JVal* v = get(k);
        return (v && v->type == Num) ? (int)v->n : def;
    }
    bool flag(const std::string& k, bool def = false) const {
        const JVal* v = get(k);
        return (v && v->type == Bool) ? v->b : def;
    }
};

class JsonParser {
    const std::string& in_;
    size_t i_ = 0;

    void ws() {
        while (i_ < in_.size() && (unsigned char)in_[i_] <= ' ') ++i_;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out.push_back((char)cp);
        } else if (cp <= 0x7FF) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }

    unsigned hex4() {
        unsigned v = 0;
        for (int k = 0; k < 4 && i_ < in_.size(); ++k) {
            char c = in_[i_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        }
        return v;
    }

    std::string parseStr() {
        std::string out;
        if (i_ >= in_.size() || in_[i_] != '"') return out;
        ++i_;
        while (i_ < in_.size()) {
            char c = in_[i_++];
            if (c == '"') break;
            if (c == '\\' && i_ < in_.size()) {
                char e = in_[i_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned cp = hex4();
                        if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 1 < in_.size() && in_[i_] == '\\' && in_[i_ + 1] == 'u') {
                            i_ += 2;
                            unsigned lo = hex4();
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

public:
    explicit JsonParser(const std::string& s) : in_(s) {}

    JVal parse() {
        ws();
        JVal v;
        if (i_ >= in_.size()) return v;
        char c = in_[i_];
        if (c == '"') {
            v.type = JVal::Str;
            v.s = parseStr();
            return v;
        }
        if (c == '{') {
            v.type = JVal::Obj;
            ++i_;
            ws();
            if (i_ < in_.size() && in_[i_] == '}') { ++i_; return v; }
            while (i_ < in_.size()) {
                ws();
                if (i_ >= in_.size() || in_[i_] != '"') break;
                std::string k = parseStr();
                ws();
                if (i_ < in_.size() && in_[i_] == ':') ++i_;
                v.o[k] = parse();
                ws();
                if (i_ < in_.size() && in_[i_] == ',') { ++i_; continue; }
                if (i_ < in_.size() && in_[i_] == '}') { ++i_; break; }
                break;
            }
            return v;
        }
        if (c == '[') {
            v.type = JVal::Arr;
            ++i_;
            ws();
            if (i_ < in_.size() && in_[i_] == ']') { ++i_; return v; }
            while (i_ < in_.size()) {
                v.a.push_back(parse());
                ws();
                if (i_ < in_.size() && in_[i_] == ',') { ++i_; continue; }
                if (i_ < in_.size() && in_[i_] == ']') { ++i_; break; }
                break;
            }
            return v;
        }
        if (in_.compare(i_, 4, "true") == 0) {
            v.type = JVal::Bool; v.b = true; i_ += 4; return v;
        }
        if (in_.compare(i_, 5, "false") == 0) {
            v.type = JVal::Bool; v.b = false; i_ += 5; return v;
        }
        if (in_.compare(i_, 4, "null") == 0) {
            v.type = JVal::Null; i_ += 4; return v;
        }
        // number
        const char* start = in_.c_str() + i_;
        char* end = nullptr;
        double d = strtod(start, &end);
        if (end && end != start) {
            v.type = JVal::Num;
            v.n = d;
            i_ = (size_t)(end - in_.c_str());
        }
        return v;
    }
};

inline JVal ParseJson(const std::string& s) {
    return JsonParser(s).parse();
}

} // namespace keyveil
