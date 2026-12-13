// SLC Engine - the SLC scripting language: values, parser and interpreter
//
// SLC is a small dynamic language made for the engine. It looks like this:
//
//   local speed = 5
//   function greet(name)
//       print("Hello, " .. name)
//   end
//   for i = 1, 3 do greet("player " .. i) end
//
// This file knows nothing about scenes or objects. The engine plugs in through
// slc::Host (see scriptapi.h), which handles object properties, methods and events.
#pragma once
#include "kmath.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace slc {

struct Value;
struct Node;
struct Env;
class Interp;

using List = std::vector<Value>;
using Map = std::map<std::string, Value>;

enum class Type { Nil, Bool, Number, String, List, Map, Function, Native, Object, Vector, Color, Event, Handle };

struct Function {
    std::shared_ptr<Node> def;   // the function node (parameters + body)
    std::shared_ptr<Env>  closure;
    std::string name;
};

struct NativeFn {
    std::string name;
    std::function<Value(Interp&, std::vector<Value>&, int line)> fn;
};

struct Value {
    Type t = Type::Nil;
    bool b = false;
    double n = 0;
    vec3 v;                       // Vector / Color
    int id = 0;                   // Object id, Event owner, Handle id
    std::string s;                // String, Event name, Handle kind
    std::shared_ptr<List> list;
    std::shared_ptr<Map> map;
    std::shared_ptr<Function> fn;
    std::shared_ptr<NativeFn> native;

    static Value nil() { return Value(); }
    static Value boolean(bool x) { Value r; r.t = Type::Bool; r.b = x; return r; }
    static Value number(double x) { Value r; r.t = Type::Number; r.n = x; return r; }
    static Value string(const std::string& x) { Value r; r.t = Type::String; r.s = x; return r; }
    static Value object(int id) { Value r; r.t = Type::Object; r.id = id; return r; }
    static Value vector(const vec3& x) { Value r; r.t = Type::Vector; r.v = x; return r; }
    static Value color(const vec3& x) { Value r; r.t = Type::Color; r.v = x; return r; }
    static Value event(int owner, const std::string& name) { Value r; r.t = Type::Event; r.id = owner; r.s = name; return r; }
    static Value handle(int id, const std::string& kind) { Value r; r.t = Type::Handle; r.id = id; r.s = kind; return r; }
    static Value newList() { Value r; r.t = Type::List; r.list = std::make_shared<List>(); return r; }
    static Value newMap() { Value r; r.t = Type::Map; r.map = std::make_shared<Map>(); return r; }
    static Value nativeFn(const std::string& name, std::function<Value(Interp&, std::vector<Value>&, int)> f) {
        Value r; r.t = Type::Native; r.native = std::make_shared<NativeFn>(NativeFn{name, std::move(f)}); return r;
    }

    bool truthy() const { return !(t == Type::Nil || (t == Type::Bool && !b)); }
    bool isNil() const { return t == Type::Nil; }
};

const char* typeName(Type t);   // "nil", "number", ... as returned by type()

struct ScriptError {
    std::string msg;
    int line = 0;
};

// ---------------------------------------------------------------- syntax tree

enum class N {
    // expressions
    Nil, True, False, Number, String, Var, Field, Index, Call, Method, Func, Binary, Unary, And, Or, ListLit, MapLit,
    // statements
    Block, Local, LocalFunc, Assign, OpAssign, ExprStmt, If, While, NumFor, ForIn, Return, Break, Continue, FuncDecl, Do
};

struct Node {
    N type;
    int line = 0;
    double num = 0;
    std::string str;                         // name, operator or string value
    std::vector<std::shared_ptr<Node>> kids;
    std::vector<std::string> names;          // parameters, local names, loop variables
};
using NodeP = std::shared_ptr<Node>;

// Parses source code. Throws ScriptError with the line number on a syntax error.
NodeP parse(const std::string& source);

// ---------------------------------------------------------------- interpreter

// What the engine provides to scripts.
struct Host {
    virtual ~Host() = default;
    virtual void output(const std::string& text, bool error) = 0;
    virtual Value getProp(Interp& in, int id, const std::string& name, int line) = 0;
    virtual void setProp(Interp& in, int id, const std::string& name, const Value& v, int line) = 0;
    virtual Value callMethod(Interp& in, int id, const std::string& name, std::vector<Value>& args, int line) = 0;
    virtual Value eventMethod(Interp& in, const Value& ev, const std::string& name, std::vector<Value>& args, int line) = 0;
    virtual Value handleMethod(Interp& in, const Value& h, const std::string& name, std::vector<Value>& args, int line) = 0;
    virtual std::string objectName(int id) = 0;
};

struct Env {
    std::map<std::string, Value> vars;
    std::shared_ptr<Env> parent;
    Value* lookup(const std::string& name) {
        for (Env* e = this; e; e = e->parent.get()) {
            auto it = e->vars.find(name);
            if (it != e->vars.end()) return &it->second;
        }
        return nullptr;
    }
};

class Interp {
public:
    Interp(Host* host, const std::string& scriptName);

    // Runs a whole script (its top level). Errors are reported to the host; returns false on error.
    bool run(const std::string& source);
    const Value& result() const { return lastResult; }   // what the code's top level returned
    // Calls a function value (e.g. an event handler). Errors are reported to the host.
    Value callSafe(const Value& fn, std::vector<Value> args);

    // used by the engine binding
    Value call(const Value& fn, std::vector<Value>& args, int line);
    [[noreturn]] void error(const std::string& msg, int line);
    std::string toString(const Value& v);
    void setGlobal(const std::string& name, const Value& v) { globals->vars[name] = v; }
    Host* host() { return host_; }
    const std::string& name() const { return scriptName; }

    long long stepLimit = 5000000;   // per run / callback, protects against endless loops

private:
    Value lastResult;
    enum class Flow { Normal, Break, Continue, Return };
    Flow exec(const Node& n, const std::shared_ptr<Env>& env, Value& ret);
    Flow execBlock(const Node& n, const std::shared_ptr<Env>& env, Value& ret);
    Value eval(const Node& n, const std::shared_ptr<Env>& env);
    Value binary(const std::string& op, const Value& a, const Value& b, int line);
    Value getField(const Value& obj, const std::string& name, int line);
    void  setField(const Value& obj, const std::string& name, const Value& v, int line);
    Value getIndex(const Value& obj, const Value& key, int line);
    void  setIndex(const Value& obj, const Value& key, const Value& v, int line);
    Value callMethod(const Value& obj, const std::string& name, std::vector<Value>& args, int line);
    void  assign(const Node& target, const Value& v, const std::shared_ptr<Env>& env);
    void  step(int line);
    void  installBuiltins();

    Host* host_;
    std::string scriptName;
    std::shared_ptr<Env> globals;
    NodeP program;
    long long steps = 0;
    int depth = 0;
};

bool equals(const Value& a, const Value& b);
std::string formatNumber(double n);

} // namespace slc
