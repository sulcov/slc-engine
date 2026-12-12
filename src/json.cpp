#include "json.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace json {

static const Value g_null;

const Value* Value::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : obj) if (kv.first == key) return &kv.second;
    return nullptr;
}

Value* Value::find(const std::string& key) {
    if (type != Type::Object) return nullptr;
    for (auto& kv : obj) if (kv.first == key) return &kv.second;
    return nullptr;
}

Value& Value::operator[](const std::string& key) {
    if (type == Type::Null) type = Type::Object;
    if (Value* v = find(key)) return *v;
    obj.push_back({key, Value()});
    return obj.back().second;
}

const Value& Value::get(const std::string& key) const {
    const Value* v = find(key);
    return v ? *v : g_null;
}

void Value::remove(const std::string& key) {
    for (size_t i = 0; i < obj.size(); ++i)
        if (obj[i].first == key) { obj.erase(obj.begin() + (long)i); return; }
}

// ---------------------------------------------------------------- reading

namespace {
struct Parser {
    const std::string& t;
    size_t i = 0;
    int depth = 0;

    [[noreturn]] void fail(const std::string& what) {
        throw std::runtime_error("JSON: " + what + " at character " + std::to_string(i));
    }
    void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) ++i; }
    bool lit(const char* w) {
        size_t n = std::char_traits<char>::length(w);
        if (t.compare(i, n, w) == 0) { i += n; return true; }
        return false;
    }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
        }
    }
    unsigned hex4() {
        if (i + 4 > t.size()) fail("bad \\u escape");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = t[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else fail("bad \\u escape");
        }
        return v;
    }
    std::string string() {
        if (t[i] != '"') fail("expected a string");
        ++i;
        std::string out;
        while (true) {
            if (i >= t.size()) fail("unfinished string");
            char c = t[i++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (i >= t.size()) fail("unfinished string");
            char e = t[i++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && t.compare(i, 2, "\\u") == 0) {
                        i += 2;
                        unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, cp);
                    break;
                }
                default: fail("bad escape");
            }
        }
        return out;
    }
    Value value() {
        ws();
        if (i >= t.size()) fail("unexpected end");
        if (++depth > 200) fail("too deeply nested");
        Value v;
        char c = t[i];
        if (c == '{') {
            v = Value::object();
            ++i;
            ws();
            if (i < t.size() && t[i] == '}') { ++i; --depth; return v; }
            while (true) {
                ws();
                std::string k = string();
                ws();
                if (i >= t.size() || t[i] != ':') fail("expected ':'");
                ++i;
                v.obj.push_back({k, value()});
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == '}') { ++i; break; }
                fail("expected ',' or '}'");
            }
        } else if (c == '[') {
            v = Value::array();
            ++i;
            ws();
            if (i < t.size() && t[i] == ']') { ++i; --depth; return v; }
            while (true) {
                v.arr.push_back(value());
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == ']') { ++i; break; }
                fail("expected ',' or ']'");
            }
        } else if (c == '"') {
            v = Value(string());
        } else if (lit("true")) {
            v = Value(true);
        } else if (lit("false")) {
            v = Value(false);
        } else if (lit("null")) {
            v = Value();
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = t.c_str() + i;
            char* end = nullptr;
            double d = std::strtod(start, &end);
            if (end == start) fail("bad number");
            i += (size_t)(end - start);
            v = Value(d);
        } else {
            fail(std::string("unexpected '") + c + "'");
        }
        --depth;
        return v;
    }
};
} // namespace

Value parse(const std::string& text) {
    Parser p{text};
    Value v = p.value();
    p.ws();
    if (p.i != text.size()) p.fail("extra text after the value");
    return v;
}

bool tryParse(const std::string& text, Value& out, std::string* error) {
    try {
        out = parse(text);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

// ---------------------------------------------------------------- writing

static void writeString(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            case '\b': o += "\\b"; break;
            case '\f': o += "\\f"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    o += buf;
                } else {
                    o += (char)c;  // UTF-8 passes through
                }
        }
    }
    o += '"';
}

static void write(std::string& o, const Value& v, int indent, int level) {
    auto nl = [&](int lv) {
        if (indent < 0) return;
        o += '\n';
        o.append((size_t)(indent * lv), ' ');
    };
    switch (v.type) {
        case Value::Type::Null: o += "null"; break;
        case Value::Type::Bool: o += v.b ? "true" : "false"; break;
        case Value::Type::Number: {
            if (!std::isfinite(v.n)) { o += "null"; break; }
            char buf[32];
            if (v.n == std::floor(v.n) && std::fabs(v.n) < 1e15) std::snprintf(buf, sizeof(buf), "%.0f", v.n);
            else std::snprintf(buf, sizeof(buf), "%.9g", v.n);
            o += buf;
            break;
        }
        case Value::Type::String: writeString(o, v.s); break;
        case Value::Type::Array:
            o += '[';
            for (size_t k = 0; k < v.arr.size(); ++k) {
                if (k) o += ',';
                nl(level + 1);
                write(o, v.arr[k], indent, level + 1);
            }
            if (!v.arr.empty()) nl(level);
            o += ']';
            break;
        case Value::Type::Object:
            o += '{';
            for (size_t k = 0; k < v.obj.size(); ++k) {
                if (k) o += ',';
                nl(level + 1);
                writeString(o, v.obj[k].first);
                o += indent < 0 ? ":" : ": ";
                write(o, v.obj[k].second, indent, level + 1);
            }
            if (!v.obj.empty()) nl(level);
            o += '}';
            break;
    }
}

std::string dump(const Value& v, int indent) {
    std::string o;
    write(o, v, indent, 0);
    return o;
}

} // namespace json
