// SLC Engine - a small JSON reader and writer (for the MCP server and settings files)
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;   // keeps the order of keys

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool v) : type(Type::Bool), b(v) {}
    Value(int v) : type(Type::Number), n(v) {}
    Value(long long v) : type(Type::Number), n((double)v) {}
    Value(double v) : type(Type::Number), n(v) {}
    Value(float v) : type(Type::Number), n(v) {}
    Value(const char* v) : type(Type::String), s(v) {}
    Value(const std::string& v) : type(Type::String), s(v) {}

    static Value array() { Value v; v.type = Type::Array; return v; }
    static Value object() { Value v; v.type = Type::Object; return v; }

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    // objects
    const Value* find(const std::string& key) const;
    Value* find(const std::string& key);
    Value& operator[](const std::string& key);           // adds the key if missing (turns null into an object)
    const Value& get(const std::string& key) const;      // null if missing
    bool has(const std::string& key) const { return find(key) != nullptr; }
    void remove(const std::string& key);
    // arrays
    void push(const Value& v) { if (type == Type::Null) type = Type::Array; arr.push_back(v); }
    size_t size() const { return type == Type::Array ? arr.size() : type == Type::Object ? obj.size() : 0; }

    std::string str(const std::string& fallback = "") const { return type == Type::String ? s : fallback; }
    double num(double fallback = 0) const { return type == Type::Number ? n : fallback; }
    bool boolean(bool fallback = false) const { return type == Type::Bool ? b : fallback; }
};

// Throws std::runtime_error with the position on bad input.
Value parse(const std::string& text);
bool tryParse(const std::string& text, Value& out, std::string* error = nullptr);

// compact (one line) or indented with `indent` spaces
std::string dump(const Value& v, int indent = -1);

} // namespace json
