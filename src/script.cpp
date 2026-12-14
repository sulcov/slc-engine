#include "script.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace slc {

const char* typeName(Type t) {
    switch (t) {
        case Type::Nil:      return "nil";
        case Type::Bool:     return "boolean";
        case Type::Number:   return "number";
        case Type::String:   return "string";
        case Type::List:     return "list";
        case Type::Map:      return "map";
        case Type::Function:
        case Type::Native:   return "function";
        case Type::Object:   return "object";
        case Type::Vector:   return "vector";
        case Type::Color:    return "color";
        case Type::Event:    return "event";
        case Type::Handle:   return "handle";
    }
    return "?";
}

std::string formatNumber(double n) {
    if (std::isnan(n)) return "nan";
    if (std::isinf(n)) return n > 0 ? "inf" : "-inf";
    if (n == std::floor(n) && std::fabs(n) < 1e15) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%lld", (long long)n);
        return buf;
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.10g", n);
    return buf;
}

bool equals(const Value& a, const Value& b) {
    if (a.t != b.t) return false;
    switch (a.t) {
        case Type::Nil:      return true;
        case Type::Bool:     return a.b == b.b;
        case Type::Number:   return a.n == b.n;
        case Type::String:   return a.s == b.s;
        case Type::List:     return a.list == b.list;
        case Type::Map:      return a.map == b.map;
        case Type::Function: return a.fn == b.fn;
        case Type::Native:   return a.native == b.native;
        case Type::Object:   return a.id == b.id;
        case Type::Vector:
        case Type::Color:    return a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z;
        case Type::Event:
        case Type::Handle:   return a.id == b.id && a.s == b.s;
    }
    return false;
}

// ================================================================ lexer

namespace {

enum class Tk { Number, String, Name, Op, End };

struct Token {
    Tk k;
    std::string s;
    double n = 0;
    int line = 1;
};

const char* KEYWORDS[] = {"and", "break", "continue", "do", "else", "elseif", "end", "false", "for", "function",
                          "if", "in", "local", "nil", "not", "or", "return", "then", "true", "while"};

bool isKeyword(const std::string& s) {
    for (const char* k : KEYWORDS) if (s == k) return true;
    return false;
}

std::vector<Token> lex(const std::string& src) {
    std::vector<Token> out;
    size_t i = 0, n = src.size();
    int line = 1;
    auto err = [&](const std::string& m) { throw ScriptError{m, line}; };
    while (i < n) {
        char c = src[i];
        if (c == '\n') { ++line; ++i; continue; }
        if (std::isspace((unsigned char)c)) { ++i; continue; }
        // comments: -- to the end of the line, or --[[ ... ]]
        if (c == '-' && i + 1 < n && src[i + 1] == '-') {
            if (src.compare(i, 4, "--[[") == 0) {
                size_t e = src.find("]]", i + 4);
                if (e == std::string::npos) err("unfinished comment --[[ (missing ]])");
                for (size_t k = i; k < e; ++k) if (src[k] == '\n') ++line;
                i = e + 2;
            } else {
                while (i < n && src[i] != '\n') ++i;
            }
            continue;
        }
        if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < n && std::isdigit((unsigned char)src[i + 1]))) {
            size_t st = i;
            if (c == '0' && i + 1 < n && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
                i += 2;
                while (i < n && std::isxdigit((unsigned char)src[i])) ++i;
                out.push_back({Tk::Number, src.substr(st, i - st), (double)std::strtoll(src.c_str() + st, nullptr, 16), line});
                continue;
            }
            while (i < n && (std::isdigit((unsigned char)src[i]) || src[i] == '.')) ++i;
            if (i < n && (src[i] == 'e' || src[i] == 'E')) {
                ++i;
                if (i < n && (src[i] == '+' || src[i] == '-')) ++i;
                while (i < n && std::isdigit((unsigned char)src[i])) ++i;
            }
            std::string t = src.substr(st, i - st);
            char* end = nullptr;
            double v = std::strtod(t.c_str(), &end);
            if (*end) err("malformed number '" + t + "'");
            out.push_back({Tk::Number, t, v, line});
            continue;
        }
        if (std::isalpha((unsigned char)c) || c == '_') {
            size_t st = i;
            while (i < n && (std::isalnum((unsigned char)src[i]) || src[i] == '_')) ++i;
            out.push_back({Tk::Name, src.substr(st, i - st), 0, line});
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = c;
            ++i;
            std::string s;
            while (true) {
                if (i >= n || src[i] == '\n') err("unfinished string (missing " + std::string(1, q) + ")");
                char d = src[i++];
                if (d == q) break;
                if (d == '\\' && i < n) {
                    char e = src[i++];
                    switch (e) {
                        case 'n': s += '\n'; break;
                        case 't': s += '\t'; break;
                        case '\\': s += '\\'; break;
                        case '"': s += '"'; break;
                        case '\'': s += '\''; break;
                        default: s += '\\'; s += e; break;
                    }
                } else {
                    s += d;
                }
            }
            out.push_back({Tk::String, s, 0, line});
            continue;
        }
        // operators, longest first
        static const char* ops[] = {"...", "==", "!=", "~=", "<=", ">=", "..", "+=", "-=", "*=", "/=",
                                    "+", "-", "*", "/", "%", "^", "#", "<", ">", "=", "(", ")", "[", "]",
                                    "{", "}", ",", ".", ":", ";"};
        bool found = false;
        for (const char* op : ops) {
            size_t len = std::char_traits<char>::length(op);
            if (src.compare(i, len, op) == 0) {
                out.push_back({Tk::Op, op, 0, line});
                i += len;
                found = true;
                break;
            }
        }
        if (!found) err(std::string("unexpected character '") + c + "'");
    }
    out.push_back({Tk::End, "<end of script>", 0, line});
    return out;
}

// ================================================================ parser

class Parser {
public:
    explicit Parser(std::vector<Token> t) : toks(std::move(t)) {}

    NodeP program() {
        NodeP b = block();
        if (cur().k != Tk::End) fail("unexpected '" + cur().s + "'");
        return b;
    }

private:
    std::vector<Token> toks;
    size_t p = 0;

    const Token& cur() const { return toks[p]; }
    const Token& peek(int k = 1) const { return toks[std::min(p + k, toks.size() - 1)]; }
    bool isOp(const char* s) const { return cur().k == Tk::Op && cur().s == s; }
    bool isKw(const char* s) const { return cur().k == Tk::Name && cur().s == s; }
    [[noreturn]] void fail(const std::string& m) const { throw ScriptError{m, cur().line}; }
    void expectOp(const char* s) {
        if (!isOp(s)) fail(std::string("expected '") + s + "' but found '" + cur().s + "'");
        ++p;
    }
    void expectKw(const char* s, const char* context = nullptr) {
        if (!isKw(s)) {
            std::string m = std::string("expected '") + s + "'";
            if (context) m += std::string(" ") + context;
            m += " but found '" + cur().s + "'";
            fail(m);
        }
        ++p;
    }
    std::string name() {
        if (cur().k != Tk::Name || isKeyword(cur().s)) fail("expected a name but found '" + cur().s + "'");
        return toks[p++].s;
    }
    NodeP mk(N t, int line) {
        auto n = std::make_shared<Node>();
        n->type = t;
        n->line = line;
        return n;
    }

    bool blockEnd() const {
        return cur().k == Tk::End || isKw("end") || isKw("else") || isKw("elseif");
    }

    NodeP block() {
        NodeP b = mk(N::Block, cur().line);
        while (!blockEnd()) {
            if (isOp(";")) { ++p; continue; }
            b->kids.push_back(statement());
        }
        return b;
    }

    NodeP funcBody(int line, bool method, const std::string& fname) {
        NodeP f = mk(N::Func, line);
        f->str = fname;
        if (method) f->names.push_back("self");
        expectOp("(");
        if (!isOp(")")) {
            while (true) {
                f->names.push_back(name());
                if (isOp(",")) { ++p; continue; }
                break;
            }
        }
        expectOp(")");
        f->kids.push_back(block());
        expectKw("end", ("to close 'function' at line " + std::to_string(line)).c_str());
        return f;
    }

    NodeP statement() {
        int line = cur().line;
        if (isKw("local")) {
            ++p;
            if (isKw("function")) {
                ++p;
                NodeP n = mk(N::LocalFunc, line);
                n->str = name();
                n->kids.push_back(funcBody(line, false, n->str));
                return n;
            }
            NodeP n = mk(N::Local, line);
            n->names.push_back(name());
            while (isOp(",")) { ++p; n->names.push_back(name()); }
            if (isOp("=")) {
                ++p;
                n->kids.push_back(expr());
                while (isOp(",")) { ++p; n->kids.push_back(expr()); }
            }
            return n;
        }
        if (isKw("function")) {
            ++p;
            NodeP target = mk(N::Var, line);
            target->str = name();
            std::string full = target->str;
            bool method = false;
            while (isOp(".") || isOp(":")) {
                bool colon = isOp(":");
                ++p;
                NodeP f = mk(N::Field, line);
                f->kids.push_back(target);
                f->str = name();
                full += (colon ? ":" : ".") + f->str;
                target = f;
                if (colon) { method = true; break; }
            }
            NodeP n = mk(N::FuncDecl, line);
            n->kids.push_back(target);
            n->kids.push_back(funcBody(line, method, full));
            return n;
        }
        if (isKw("if")) {
            ++p;
            NodeP n = mk(N::If, line);
            n->kids.push_back(expr());
            expectKw("then", "after the 'if' condition");
            n->kids.push_back(block());
            while (isKw("elseif")) {
                ++p;
                n->kids.push_back(expr());
                expectKw("then", "after the 'elseif' condition");
                n->kids.push_back(block());
            }
            if (isKw("else")) {
                ++p;
                n->kids.push_back(block());
            }
            expectKw("end", ("to close 'if' at line " + std::to_string(line)).c_str());
            return n;
        }
        if (isKw("while")) {
            ++p;
            NodeP n = mk(N::While, line);
            n->kids.push_back(expr());
            expectKw("do", "after the 'while' condition");
            n->kids.push_back(block());
            expectKw("end", ("to close 'while' at line " + std::to_string(line)).c_str());
            return n;
        }
        if (isKw("for")) {
            ++p;
            std::string v1 = name();
            if (isOp("=")) {
                ++p;
                NodeP n = mk(N::NumFor, line);
                n->names.push_back(v1);
                n->kids.push_back(expr());
                expectOp(",");
                n->kids.push_back(expr());
                if (isOp(",")) { ++p; n->kids.push_back(expr()); }
                else { NodeP one = mk(N::Number, line); one->num = 1; n->kids.push_back(one); }
                expectKw("do", "in the 'for' loop");
                n->kids.push_back(block());
                expectKw("end", ("to close 'for' at line " + std::to_string(line)).c_str());
                return n;
            }
            NodeP n = mk(N::ForIn, line);
            n->names.push_back(v1);
            if (isOp(",")) { ++p; n->names.push_back(name()); }
            expectKw("in", "in the 'for' loop (use 'for i = 1, 10 do' or 'for item in list do')");
            n->kids.push_back(expr());
            expectKw("do", "in the 'for' loop");
            n->kids.push_back(block());
            expectKw("end", ("to close 'for' at line " + std::to_string(line)).c_str());
            return n;
        }
        if (isKw("return")) {
            ++p;
            NodeP n = mk(N::Return, line);
            if (!blockEnd() && !isOp(";")) n->kids.push_back(expr());
            return n;
        }
        if (isKw("break")) { ++p; return mk(N::Break, line); }
        if (isKw("continue")) { ++p; return mk(N::Continue, line); }
        if (isKw("do")) {
            ++p;
            NodeP n = mk(N::Do, line);
            n->kids.push_back(block());
            expectKw("end", ("to close 'do' at line " + std::to_string(line)).c_str());
            return n;
        }

        // assignment or call
        NodeP e = suffixed();
        if (isOp("=") || isOp(",")) {
            NodeP n = mk(N::Assign, line);
            n->kids.push_back(e);
            while (isOp(",")) { ++p; n->kids.push_back(suffixed()); }
            size_t targets = n->kids.size();
            for (size_t i = 0; i < targets; ++i) checkTarget(*n->kids[i]);
            expectOp("=");
            n->num = (double)targets;
            n->kids.push_back(expr());
            while (isOp(",")) { ++p; n->kids.push_back(expr()); }
            return n;
        }
        if (isOp("+=") || isOp("-=") || isOp("*=") || isOp("/=")) {
            NodeP n = mk(N::OpAssign, line);
            n->str = cur().s.substr(0, 1);
            ++p;
            checkTarget(*e);
            n->kids.push_back(e);
            n->kids.push_back(expr());
            return n;
        }
        if (e->type != N::Call && e->type != N::Method) {
            if (e->type == N::Var && !blockEnd())
                fail("unexpected '" + cur().s + "' after '" + e->str + "' (did you mean '" + e->str + " = ...'?)");
            fail("this line does nothing (expected an assignment or a function call)");
        }
        NodeP n = mk(N::ExprStmt, line);
        n->kids.push_back(e);
        return n;
    }

    void checkTarget(const Node& t) const {
        if (t.type != N::Var && t.type != N::Field && t.type != N::Index)
            throw ScriptError{"can't assign to this (only to variables, fields and list items)", t.line};
    }

    // ---- expressions (precedence climbing)
    static int leftPrio(const std::string& op) {
        if (op == "or") return 1;
        if (op == "and") return 2;
        if (op == "<" || op == ">" || op == "<=" || op == ">=" || op == "==" || op == "!=" || op == "~=") return 3;
        if (op == "..") return 9;
        if (op == "+" || op == "-") return 10;
        if (op == "*" || op == "/" || op == "%") return 11;
        if (op == "^") return 14;
        return 0;
    }
    static int rightPrio(const std::string& op) {
        if (op == "..") return 8;   // right associative
        if (op == "^") return 13;
        return leftPrio(op);
    }
    static constexpr int UNARY = 12;

    std::string binOp() const {
        if (cur().k == Tk::Op && leftPrio(cur().s)) return cur().s;
        if (isKw("and")) return "and";
        if (isKw("or")) return "or";
        return "";
    }

    NodeP expr(int limit = 0) {
        NodeP left;
        int line = cur().line;
        if (isKw("not") || isOp("-") || isOp("#")) {
            std::string op = cur().s;
            ++p;
            left = mk(N::Unary, line);
            left->str = op;
            left->kids.push_back(expr(UNARY));
        } else {
            left = simple();
        }
        while (true) {
            std::string op = binOp();
            if (op.empty() || leftPrio(op) <= limit) break;
            int ol = cur().line;
            ++p;
            NodeP right = expr(rightPrio(op));
            NodeP b = mk(op == "and" ? N::And : (op == "or" ? N::Or : N::Binary), ol);
            b->str = op == "~=" ? "!=" : op;
            b->kids.push_back(left);
            b->kids.push_back(right);
            left = b;
        }
        return left;
    }

    NodeP simple() {
        int line = cur().line;
        const Token& t = cur();
        if (t.k == Tk::Number) { ++p; NodeP n = mk(N::Number, line); n->num = t.n; return n; }
        if (t.k == Tk::String) { ++p; NodeP n = mk(N::String, line); n->str = t.s; return n; }
        if (isKw("nil")) { ++p; return mk(N::Nil, line); }
        if (isKw("true")) { ++p; return mk(N::True, line); }
        if (isKw("false")) { ++p; return mk(N::False, line); }
        if (isKw("function")) { ++p; return funcBody(line, false, "anonymous function"); }
        if (isOp("[")) {
            ++p;
            NodeP n = mk(N::ListLit, line);
            while (!isOp("]")) {
                n->kids.push_back(expr());
                if (isOp(",") || isOp(";")) { ++p; continue; }
                if (!isOp("]")) fail("expected ',' or ']' in the list but found '" + cur().s + "'");
            }
            ++p;
            return n;
        }
        if (isOp("{")) {
            ++p;
            NodeP n = mk(N::MapLit, line);
            while (!isOp("}")) {
                NodeP key;
                if (isOp("[")) {
                    ++p;
                    key = expr();
                    expectOp("]");
                } else if (cur().k == Tk::Name && !isKeyword(cur().s) && peek().k == Tk::Op && peek().s == "=") {
                    key = mk(N::String, cur().line);
                    key->str = cur().s;
                    ++p;
                } else if (cur().k == Tk::String && peek().k == Tk::Op && peek().s == "=") {
                    key = mk(N::String, cur().line);
                    key->str = cur().s;
                    ++p;
                } else {
                    fail("expected 'name = value' in the map but found '" + cur().s + "' (lists use [ ])");
                }
                expectOp("=");
                n->kids.push_back(key);
                n->kids.push_back(expr());
                if (isOp(",") || isOp(";")) { ++p; continue; }
                if (!isOp("}")) fail("expected ',' or '}' in the map but found '" + cur().s + "'");
            }
            ++p;
            return n;
        }
        return suffixed();
    }

    NodeP primary() {
        int line = cur().line;
        if (cur().k == Tk::Name && !isKeyword(cur().s)) {
            NodeP n = mk(N::Var, line);
            n->str = name();
            return n;
        }
        if (isOp("(")) {
            ++p;
            NodeP e = expr();
            expectOp(")");
            return e;
        }
        if (cur().k == Tk::End) fail("the script ends too early (an 'end' or a value is missing)");
        fail("unexpected '" + cur().s + "'");
    }

    void args(Node& call) {
        expectOp("(");
        if (!isOp(")")) {
            while (true) {
                call.kids.push_back(expr());
                if (isOp(",")) { ++p; continue; }
                break;
            }
        }
        expectOp(")");
    }

    NodeP suffixed() {
        NodeP e = primary();
        while (true) {
            int line = cur().line;
            if (isOp(".")) {
                ++p;
                NodeP f = mk(N::Field, line);
                f->kids.push_back(e);
                f->str = name();
                e = f;
            } else if (isOp("[")) {
                ++p;
                NodeP f = mk(N::Index, line);
                f->kids.push_back(e);
                f->kids.push_back(expr());
                expectOp("]");
                e = f;
            } else if (isOp(":")) {
                ++p;
                NodeP m = mk(N::Method, line);
                m->str = name();
                m->kids.push_back(e);
                args(*m);
                e = m;
            } else if (isOp("(")) {
                NodeP c = mk(N::Call, line);
                c->kids.push_back(e);
                args(*c);
                e = c;
            } else {
                break;
            }
        }
        return e;
    }
};

} // namespace

NodeP parse(const std::string& source) {
    Parser ps(lex(source));
    return ps.program();
}

// ================================================================ interpreter

Interp::Interp(Host* host, const std::string& name) : host_(host), scriptName(name) {
    globals = std::make_shared<Env>();
    installBuiltins();
}

void Interp::error(const std::string& msg, int line) { throw ScriptError{msg, line}; }

void Interp::step(int line) {
    if (++steps > stepLimit) error("the script ran too long and was stopped (is there an endless loop?)", line);
}

bool Interp::run(const std::string& source) {
    steps = 0;
    depth = 0;
    try {
        program = parse(source);
        Value ret;
        execBlock(*program, globals, ret);
        lastResult = ret;
        return true;
    } catch (const ScriptError& e) {
        host_->output(scriptName + ":" + std::to_string(e.line) + ": " + e.msg, true);
        return false;
    }
}

Value Interp::callSafe(const Value& fn, std::vector<Value> args) {
    steps = 0;
    depth = 0;
    try {
        return call(fn, args, 0);
    } catch (const ScriptError& e) {
        host_->output(scriptName + ":" + std::to_string(e.line) + ": " + e.msg, true);
        return Value();
    }
}

std::string Interp::toString(const Value& v) {
    switch (v.t) {
        case Type::Nil:      return "nil";
        case Type::Bool:     return v.b ? "true" : "false";
        case Type::Number:   return formatNumber(v.n);
        case Type::String:   return v.s;
        case Type::List: {
            std::string s = "[";
            for (size_t i = 0; i < v.list->size(); ++i) {
                if (i) s += ", ";
                if (i >= 20) { s += "..."; break; }
                const Value& e = (*v.list)[i];
                s += e.t == Type::String ? "\"" + e.s + "\"" : (e.t == Type::List || e.t == Type::Map ? typeName(e.t) : toString(e));
            }
            return s + "]";
        }
        case Type::Map: {
            std::string s = "{";
            int i = 0;
            for (auto& kv : *v.map) {
                if (i) s += ", ";
                if (++i > 20) { s += "..."; break; }
                const Value& e = kv.second;
                s += kv.first + " = " + (e.t == Type::String ? "\"" + e.s + "\"" : (e.t == Type::List || e.t == Type::Map ? typeName(e.t) : toString(e)));
            }
            return s + "}";
        }
        case Type::Function: return "function " + v.fn->name;
        case Type::Native:   return "function " + v.native->name;
        case Type::Object:   return host_->objectName(v.id);
        case Type::Vector:   return "Vector(" + formatNumber(v.v.x) + ", " + formatNumber(v.v.y) + ", " + formatNumber(v.v.z) + ")";
        case Type::Color:    return "Color(" + formatNumber(v.v.x) + ", " + formatNumber(v.v.y) + ", " + formatNumber(v.v.z) + ")";
        case Type::Event:    return "event " + v.s;
        case Type::Handle:   return v.s;
    }
    return "?";
}

Value Interp::call(const Value& f, std::vector<Value>& args, int line) {
    if (f.t == Type::Native) return f.native->fn(*this, args, line);
    if (f.t != Type::Function) error(std::string("attempt to call a ") + typeName(f.t) + " value", line);
    if (++depth > 200) { depth = 0; error("too many nested calls (a function keeps calling itself?)", line); }
    auto env = std::make_shared<Env>();
    env->parent = f.fn->closure;
    const Node& def = *f.fn->def;
    for (size_t i = 0; i < def.names.size(); ++i) env->vars[def.names[i]] = i < args.size() ? args[i] : Value();
    Value ret;
    try {
        execBlock(*def.kids[0], env, ret);
    } catch (...) {
        --depth;
        throw;
    }
    --depth;
    return ret;
}

Interp::Flow Interp::execBlock(const Node& b, const std::shared_ptr<Env>& env, Value& ret) {
    for (const NodeP& s : b.kids) {
        Flow f = exec(*s, env, ret);
        if (f != Flow::Normal) return f;
    }
    return Flow::Normal;
}

void Interp::assign(const Node& t, const Value& v, const std::shared_ptr<Env>& env) {
    if (t.type == N::Var) {
        if (Value* slot = env->lookup(t.str)) *slot = v;
        else globals->vars[t.str] = v;
    } else if (t.type == N::Field) {
        setField(eval(*t.kids[0], env), t.str, v, t.line);
    } else if (t.type == N::Index) {
        Value obj = eval(*t.kids[0], env);
        setIndex(obj, eval(*t.kids[1], env), v, t.line);
    }
}

Interp::Flow Interp::exec(const Node& n, const std::shared_ptr<Env>& env, Value& ret) {
    step(n.line);
    switch (n.type) {
        case N::Local: {
            if (n.names.size() == 1 && n.kids.size() == 1) {
                Value v = eval(*n.kids[0], env);
                env->vars[n.names[0]] = std::move(v);
                return Flow::Normal;
            }
            std::vector<Value> vals;
            for (const NodeP& e : n.kids) vals.push_back(eval(*e, env));
            for (size_t i = 0; i < n.names.size(); ++i) env->vars[n.names[i]] = i < vals.size() ? vals[i] : Value();
            return Flow::Normal;
        }
        case N::LocalFunc: {
            env->vars[n.str] = Value();
            Value f = eval(*n.kids[0], env);  // the closure sees itself (recursion)
            env->vars[n.str] = f;
            return Flow::Normal;
        }
        case N::FuncDecl: {
            Value f = eval(*n.kids[1], env);
            assign(*n.kids[0], f, env);
            return Flow::Normal;
        }
        case N::Assign: {
            size_t targets = (size_t)n.num;
            if (targets == 1 && n.kids.size() == 2) {
                assign(*n.kids[0], eval(*n.kids[1], env), env);
                return Flow::Normal;
            }
            std::vector<Value> vals;
            for (size_t i = targets; i < n.kids.size(); ++i) vals.push_back(eval(*n.kids[i], env));
            for (size_t i = 0; i < targets; ++i) assign(*n.kids[i], i < vals.size() ? vals[i] : Value(), env);
            return Flow::Normal;
        }
        case N::OpAssign: {
            Value cur = eval(*n.kids[0], env);
            Value r = binary(n.str, cur, eval(*n.kids[1], env), n.line);
            assign(*n.kids[0], r, env);
            return Flow::Normal;
        }
        case N::ExprStmt:
            eval(*n.kids[0], env);
            return Flow::Normal;
        case N::If: {
            size_t i = 0;
            for (; i + 1 < n.kids.size(); i += 2) {
                if (eval(*n.kids[i], env).truthy()) {
                    auto inner = std::make_shared<Env>();
                    inner->parent = env;
                    return execBlock(*n.kids[i + 1], inner, ret);
                }
            }
            if (i < n.kids.size()) {  // else
                auto inner = std::make_shared<Env>();
                inner->parent = env;
                return execBlock(*n.kids[i], inner, ret);
            }
            return Flow::Normal;
        }
        case N::While: {
            while (eval(*n.kids[0], env).truthy()) {
                step(n.line);
                auto inner = std::make_shared<Env>();
                inner->parent = env;
                Flow f = execBlock(*n.kids[1], inner, ret);
                if (f == Flow::Break) break;
                if (f == Flow::Return) return f;
            }
            return Flow::Normal;
        }
        case N::NumFor: {
            Value a = eval(*n.kids[0], env), b = eval(*n.kids[1], env), c = eval(*n.kids[2], env);
            if (a.t != Type::Number || b.t != Type::Number || c.t != Type::Number)
                error("'for' needs numbers: for i = start, stop[, step]", n.line);
            if (c.n == 0) error("the 'for' step can't be 0", n.line);
            for (double i = a.n; c.n > 0 ? i <= b.n : i >= b.n; i += c.n) {
                step(n.line);
                auto inner = std::make_shared<Env>();
                inner->parent = env;
                inner->vars[n.names[0]] = Value::number(i);
                Flow f = execBlock(*n.kids[3], inner, ret);
                if (f == Flow::Break) break;
                if (f == Flow::Return) return f;
            }
            return Flow::Normal;
        }
        case N::ForIn: {
            Value it = eval(*n.kids[0], env);
            bool two = n.names.size() > 1;
            auto body = [&](const Value& k, const Value& v) {
                step(n.line);
                auto inner = std::make_shared<Env>();
                inner->parent = env;
                if (two) { inner->vars[n.names[0]] = k; inner->vars[n.names[1]] = v; }
                else inner->vars[n.names[0]] = it.t == Type::Map ? k : v;
                return execBlock(*n.kids[1], inner, ret);
            };
            if (it.t == Type::List) {
                auto list = it.list;  // keep it alive even if the variable changes
                for (size_t i = 0; i < list->size(); ++i) {
                    Flow f = body(Value::number((double)i + 1), (*list)[i]);
                    if (f == Flow::Break) break;
                    if (f == Flow::Return) return f;
                }
            } else if (it.t == Type::Map) {
                auto map = it.map;
                std::vector<std::string> keys;
                for (auto& kv : *map) keys.push_back(kv.first);
                for (const std::string& k : keys) {
                    auto f2 = map->find(k);
                    if (f2 == map->end()) continue;
                    Flow f = body(Value::string(k), f2->second);
                    if (f == Flow::Break) break;
                    if (f == Flow::Return) return f;
                }
            } else if (it.t == Type::String) {
                std::string s = it.s;
                for (size_t i = 0; i < s.size(); ++i) {
                    Flow f = body(Value::number((double)i + 1), Value::string(std::string(1, s[i])));
                    if (f == Flow::Break) break;
                    if (f == Flow::Return) return f;
                }
            } else if (it.t == Type::Object) {
                error("can't loop over an object directly - use 'for child in obj:GetChildren() do'", n.line);
            } else {
                error(std::string("can't loop over a ") + typeName(it.t) + " value (use a list, a map or a string)", n.line);
            }
            return Flow::Normal;
        }
        case N::Return:
            ret = n.kids.empty() ? Value() : eval(*n.kids[0], env);
            return Flow::Return;
        case N::Break:    return Flow::Break;
        case N::Continue: return Flow::Continue;
        case N::Do: {
            auto inner = std::make_shared<Env>();
            inner->parent = env;
            return execBlock(*n.kids[0], inner, ret);
        }
        case N::Block:
            return execBlock(n, env, ret);
        default:
            eval(n, env);
            return Flow::Normal;
    }
}

static double num(Interp& in, const Value& v, const char* what, int line) {
    if (v.t != Type::Number) in.error(std::string("attempt to ") + what + " a " + typeName(v.t) + " value", line);
    return v.n;
}

Value Interp::binary(const std::string& op, const Value& a, const Value& b, int line) {
    if (op == "==") return Value::boolean(equals(a, b));
    if (op == "!=") return Value::boolean(!equals(a, b));
    if (op == "..") {
        if (a.isNil() || b.isNil()) error("attempt to join (..) a nil value", line);
        return Value::string(toString(a) + toString(b));
    }
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        int c;
        if (a.t == Type::Number && b.t == Type::Number) c = a.n < b.n ? -1 : (a.n > b.n ? 1 : 0);
        else if (a.t == Type::String && b.t == Type::String) c = a.s.compare(b.s);
        else error(std::string("attempt to compare ") + typeName(a.t) + " with " + typeName(b.t), line);
        if (op == "<") return Value::boolean(c < 0);
        if (op == ">") return Value::boolean(c > 0);
        if (op == "<=") return Value::boolean(c <= 0);
        return Value::boolean(c >= 0);
    }
    // vector math
    bool va = a.t == Type::Vector || a.t == Type::Color, vb = b.t == Type::Vector || b.t == Type::Color;
    if (va || vb) {
        Type rt = va ? a.t : b.t;
        auto mkv = [&](const vec3& r) { return rt == Type::Color ? Value::color(r) : Value::vector(r); };
        if (va && vb) {
            if (op == "+") return mkv(a.v + b.v);
            if (op == "-") return mkv(a.v - b.v);
            if (op == "*") return mkv(a.v * b.v);
            if (op == "/") return mkv({a.v.x / b.v.x, a.v.y / b.v.y, a.v.z / b.v.z});
        } else if (va && b.t == Type::Number) {
            if (op == "*") return mkv(a.v * (float)b.n);
            if (op == "/") return mkv(a.v * (float)(1.0 / b.n));
        } else if (vb && a.t == Type::Number) {
            if (op == "*") return mkv(b.v * (float)a.n);
        }
        error(std::string("attempt to use '") + op + "' on " + typeName(a.t) + " and " + typeName(b.t), line);
    }
    if (op == "+" && (a.t == Type::String || b.t == Type::String))
        error("use '..' to join text, for example \"score: \" .. score", line);
    double x = num(*this, a, "do math on", line), y = num(*this, b, "do math on", line);
    if (op == "+") return Value::number(x + y);
    if (op == "-") return Value::number(x - y);
    if (op == "*") return Value::number(x * y);
    if (op == "/") return Value::number(x / y);
    if (op == "%") return Value::number(y == 0 ? NAN : x - std::floor(x / y) * y);
    if (op == "^") return Value::number(std::pow(x, y));
    error("unknown operator " + op, line);
}

Value Interp::eval(const Node& n, const std::shared_ptr<Env>& env) {
    switch (n.type) {
        case N::Nil:    return Value();
        case N::True:   return Value::boolean(true);
        case N::False:  return Value::boolean(false);
        case N::Number: return Value::number(n.num);
        case N::String: return Value::string(n.str);
        case N::Var: {
            Value* v = env->lookup(n.str);
            if (!v) error("'" + n.str + "' is not defined (a typo, or a variable used before it was set?)", n.line);
            return *v;
        }
        case N::Field: return getField(eval(*n.kids[0], env), n.str, n.line);
        case N::Index: {
            Value obj = eval(*n.kids[0], env);
            return getIndex(obj, eval(*n.kids[1], env), n.line);
        }
        case N::Call: {
            Value f = eval(*n.kids[0], env);
            std::vector<Value> args;
            args.reserve(n.kids.size() - 1);
            for (size_t i = 1; i < n.kids.size(); ++i) args.push_back(eval(*n.kids[i], env));
            if (f.t != Type::Function && f.t != Type::Native) {
                std::string what = n.kids[0]->type == N::Var ? "'" + n.kids[0]->str + "'" : "this";
                error(what + " is a " + typeName(f.t) + ", not a function", n.line);
            }
            return call(f, args, n.line);
        }
        case N::Method: {
            Value obj = eval(*n.kids[0], env);
            std::vector<Value> args;
            args.reserve(n.kids.size() - 1);
            for (size_t i = 1; i < n.kids.size(); ++i) args.push_back(eval(*n.kids[i], env));
            return callMethod(obj, n.str, args, n.line);
        }
        case N::Func: {
            Value v;
            v.t = Type::Function;
            v.fn = std::make_shared<Function>();
            v.fn->def = std::shared_ptr<Node>(program, const_cast<Node*>(&n));  // shares ownership of the tree
            v.fn->closure = env;
            v.fn->name = n.str;
            return v;
        }
        case N::Unary: {
            Value v = eval(*n.kids[0], env);
            if (n.str == "not") return Value::boolean(!v.truthy());
            if (n.str == "-") {
                if (v.t == Type::Vector) return Value::vector(-v.v);
                return Value::number(-num(*this, v, "negate", n.line));
            }
            // #
            if (v.t == Type::String) return Value::number((double)v.s.size());
            if (v.t == Type::List) return Value::number((double)v.list->size());
            if (v.t == Type::Map) return Value::number((double)v.map->size());
            error(std::string("attempt to get the length (#) of a ") + typeName(v.t) + " value", n.line);
        }
        case N::And: {
            Value a = eval(*n.kids[0], env);
            return a.truthy() ? eval(*n.kids[1], env) : a;
        }
        case N::Or: {
            Value a = eval(*n.kids[0], env);
            return a.truthy() ? a : eval(*n.kids[1], env);
        }
        case N::Binary: {
            Value a = eval(*n.kids[0], env);
            Value b = eval(*n.kids[1], env);
            return binary(n.str, a, b, n.line);
        }
        case N::ListLit: {
            Value l = Value::newList();
            for (const NodeP& e : n.kids) l.list->push_back(eval(*e, env));
            return l;
        }
        case N::MapLit: {
            Value m = Value::newMap();
            for (size_t i = 0; i + 1 < n.kids.size(); i += 2) {
                Value k = eval(*n.kids[i], env);
                if (k.t != Type::String && k.t != Type::Number) error("map keys must be text or numbers", n.line);
                (*m.map)[toString(k)] = eval(*n.kids[i + 1], env);
            }
            return m;
        }
        default:
            error("internal error: unexpected node", n.line);
    }
}

// ---------------------------------------------------------------- fields, indexing and methods

Value Interp::getField(const Value& obj, const std::string& name, int line) {
    switch (obj.t) {
        case Type::Map: {
            auto it = obj.map->find(name);
            return it != obj.map->end() ? it->second : Value();
        }
        case Type::Object: return host_->getProp(*this, obj.id, name, line);
        case Type::Vector:
            if (name == "X") return Value::number(obj.v.x);
            if (name == "Y") return Value::number(obj.v.y);
            if (name == "Z") return Value::number(obj.v.z);
            if (name == "Magnitude") return Value::number(length(obj.v));
            if (name == "Unit") return Value::vector(normalize(obj.v));
            error("'" + name + "' is not a property of a vector (use X, Y, Z, Magnitude or Unit)", line);
        case Type::Color:
            if (name == "R") return Value::number(obj.v.x);
            if (name == "G") return Value::number(obj.v.y);
            if (name == "B") return Value::number(obj.v.z);
            error("'" + name + "' is not a property of a color (use R, G or B)", line);
        case Type::Nil:
            error("attempt to read '" + name + "' of nil (the object doesn't exist?)", line);
        default:
            error(std::string("attempt to read '") + name + "' of a " + typeName(obj.t) + " value", line);
    }
}

void Interp::setField(const Value& obj, const std::string& name, const Value& v, int line) {
    switch (obj.t) {
        case Type::Map:
            if (v.isNil()) obj.map->erase(name);
            else (*obj.map)[name] = v;
            return;
        case Type::Object: host_->setProp(*this, obj.id, name, v, line); return;
        case Type::Vector:
        case Type::Color:
            error("vectors and colors can't be changed - make a new one, e.g. part.Position = Vector(x, y, z)", line);
        case Type::Nil:
            error("attempt to set '" + name + "' of nil (the object doesn't exist?)", line);
        default:
            error(std::string("attempt to set '") + name + "' of a " + typeName(obj.t) + " value", line);
    }
}

Value Interp::getIndex(const Value& obj, const Value& key, int line) {
    if (obj.t == Type::List) {
        if (key.t != Type::Number) error("list positions must be numbers (lists start at 1)", line);
        long long i = (long long)key.n;
        if (i < 1 || i > (long long)obj.list->size()) return Value();
        return (*obj.list)[(size_t)i - 1];
    }
    if (obj.t == Type::Map) {
        auto it = obj.map->find(toString(key));
        return it != obj.map->end() ? it->second : Value();
    }
    if (obj.t == Type::String && key.t == Type::Number) {
        long long i = (long long)key.n;
        if (i < 1 || i > (long long)obj.s.size()) return Value();
        return Value::string(obj.s.substr((size_t)i - 1, 1));
    }
    if (obj.t == Type::Object && key.t == Type::String) return host_->getProp(*this, obj.id, key.s, line);
    error(std::string("attempt to index a ") + typeName(obj.t) + " value", line);
}

void Interp::setIndex(const Value& obj, const Value& key, const Value& v, int line) {
    if (obj.t == Type::List) {
        if (key.t != Type::Number) error("list positions must be numbers (lists start at 1)", line);
        long long i = (long long)key.n;
        long long size = (long long)obj.list->size();
        if (i >= 1 && i <= size) (*obj.list)[(size_t)i - 1] = v;
        else if (i == size + 1) obj.list->push_back(v);
        else error("list position " + std::to_string(i) + " is out of range (the list has " + std::to_string(size) + " items)", line);
        return;
    }
    if (obj.t == Type::Map) { setField(obj, toString(key), v, line); return; }
    if (obj.t == Type::Object && key.t == Type::String) { host_->setProp(*this, obj.id, key.s, v, line); return; }
    error(std::string("attempt to index a ") + typeName(obj.t) + " value", line);
}

static void argc(Interp& in, const std::vector<Value>& a, size_t n, const std::string& fn, int line) {
    if (a.size() < n) in.error(fn + " needs " + std::to_string(n) + " argument" + (n == 1 ? "" : "s"), line);
}

static std::string str(Interp& in, const Value& v, const std::string& fn, int line) {
    if (v.t != Type::String) in.error(fn + " expects text but got a " + typeName(v.t), line);
    return v.s;
}

static double numArg(Interp& in, const Value& v, const std::string& fn, int line) {
    if (v.t != Type::Number) in.error(fn + " expects a number but got a " + typeName(v.t), line);
    return v.n;
}

Value Interp::callMethod(const Value& obj, const std::string& m, std::vector<Value>& a, int line) {
    switch (obj.t) {
        case Type::Object: return host_->callMethod(*this, obj.id, m, a, line);
        case Type::Event:  return host_->eventMethod(*this, obj, m, a, line);
        case Type::Handle: return host_->handleMethod(*this, obj, m, a, line);
        case Type::String: {
            const std::string& s = obj.s;
            if (m == "upper" || m == "lower") {
                std::string r = s;
                for (char& c : r) c = (char)(m == "upper" ? std::toupper((unsigned char)c) : std::tolower((unsigned char)c));
                return Value::string(r);
            }
            if (m == "len") return Value::number((double)s.size());
            if (m == "sub") {
                argc(*this, a, 1, "sub", line);
                long long n = (long long)s.size();
                long long i = (long long)numArg(*this, a[0], "sub", line);
                long long j = a.size() > 1 ? (long long)numArg(*this, a[1], "sub", line) : n;
                if (i < 0) i = n + i + 1;
                if (j < 0) j = n + j + 1;
                if (i < 1) i = 1;
                if (j > n) j = n;
                return Value::string(i > j ? "" : s.substr((size_t)i - 1, (size_t)(j - i + 1)));
            }
            if (m == "find") {
                argc(*this, a, 1, "find", line);
                size_t p = s.find(str(*this, a[0], "find", line));
                return p == std::string::npos ? Value() : Value::number((double)p + 1);
            }
            if (m == "split") {
                std::string sep = a.empty() ? " " : str(*this, a[0], "split", line);
                Value l = Value::newList();
                if (sep.empty()) { for (char c : s) l.list->push_back(Value::string(std::string(1, c))); return l; }
                size_t st = 0;
                while (true) {
                    size_t p = s.find(sep, st);
                    l.list->push_back(Value::string(s.substr(st, p == std::string::npos ? std::string::npos : p - st)));
                    if (p == std::string::npos) break;
                    st = p + sep.size();
                }
                return l;
            }
            if (m == "trim") {
                size_t b = s.find_first_not_of(" \t\r\n");
                if (b == std::string::npos) return Value::string("");
                return Value::string(s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1));
            }
            if (m == "rep") {
                argc(*this, a, 1, "rep", line);
                std::string r;
                int n = (int)numArg(*this, a[0], "rep", line);
                for (int i = 0; i < n && r.size() < 1000000; ++i) r += s;
                return Value::string(r);
            }
            if (m == "startsWith") { argc(*this, a, 1, m, line); std::string x = str(*this, a[0], m, line); return Value::boolean(s.compare(0, x.size(), x) == 0); }
            if (m == "endsWith") {
                argc(*this, a, 1, m, line);
                std::string x = str(*this, a[0], m, line);
                return Value::boolean(s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0);
            }
            error("text has no method '" + m + "' (try upper, lower, sub, find, split, trim, rep, startsWith, endsWith, len)", line);
        }
        case Type::List: {
            List& l = *obj.list;
            if (m == "push") { argc(*this, a, 1, m, line); l.push_back(a[0]); return Value(); }
            if (m == "pop") { if (l.empty()) return Value(); Value v = l.back(); l.pop_back(); return v; }
            if (m == "insert") {
                argc(*this, a, 2, m, line);
                long long i = (long long)numArg(*this, a[0], m, line);
                if (i < 1 || i > (long long)l.size() + 1) error("insert position out of range", line);
                l.insert(l.begin() + (i - 1), a[1]);
                return Value();
            }
            if (m == "remove") {
                argc(*this, a, 1, m, line);
                long long i = (long long)numArg(*this, a[0], m, line);
                if (i < 1 || i > (long long)l.size()) return Value();
                Value v = l[(size_t)i - 1];
                l.erase(l.begin() + (i - 1));
                return v;
            }
            if (m == "find" || m == "contains") {
                argc(*this, a, 1, m, line);
                for (size_t i = 0; i < l.size(); ++i)
                    if (equals(l[i], a[0])) return m == "find" ? Value::number((double)i + 1) : Value::boolean(true);
                return m == "find" ? Value() : Value::boolean(false);
            }
            if (m == "join") {
                std::string sep = a.empty() ? ", " : str(*this, a[0], m, line);
                std::string r;
                for (size_t i = 0; i < l.size(); ++i) r += (i ? sep : "") + toString(l[i]);
                return Value::string(r);
            }
            if (m == "sort") {
                bool nums = std::all_of(l.begin(), l.end(), [](const Value& v) { return v.t == Type::Number; });
                bool strs = std::all_of(l.begin(), l.end(), [](const Value& v) { return v.t == Type::String; });
                if (!nums && !strs) error("sort works on lists of only numbers or only text", line);
                std::sort(l.begin(), l.end(), [&](const Value& x, const Value& y) { return nums ? x.n < y.n : x.s < y.s; });
                return Value();
            }
            if (m == "clear") { l.clear(); return Value(); }
            if (m == "copy") { Value c = Value::newList(); *c.list = l; return c; }
            error("a list has no method '" + m + "' (try push, pop, insert, remove, find, contains, join, sort, clear, copy)", line);
        }
        case Type::Map: {
            Map& mp = *obj.map;
            auto it = mp.find(m);
            if (it != mp.end() && (it->second.t == Type::Function || it->second.t == Type::Native)) {
                std::vector<Value> args{obj};
                args.insert(args.end(), a.begin(), a.end());
                return call(it->second, args, line);
            }
            if (m == "keys" || m == "values") {
                Value l = Value::newList();
                for (auto& kv : mp) l.list->push_back(m == "keys" ? Value::string(kv.first) : kv.second);
                return l;
            }
            if (m == "has") { argc(*this, a, 1, m, line); return Value::boolean(mp.count(toString(a[0])) > 0); }
            if (m == "remove") { argc(*this, a, 1, m, line); mp.erase(toString(a[0])); return Value(); }
            error("the map has no function '" + m + "'", line);
        }
        case Type::Vector: {
            if (m == "Dot") { argc(*this, a, 1, m, line); return Value::number(dot(obj.v, a[0].v)); }
            if (m == "Cross") { argc(*this, a, 1, m, line); return Value::vector(cross(obj.v, a[0].v)); }
            if (m == "Lerp") {
                argc(*this, a, 2, m, line);
                float t = (float)numArg(*this, a[1], m, line);
                return Value::vector(obj.v + (a[0].v - obj.v) * t);
            }
            error("a vector has no method '" + m + "' (try Dot, Cross, Lerp)", line);
        }
        case Type::Nil:
            error("attempt to call '" + m + "' on nil (the object doesn't exist?)", line);
        default:
            error(std::string("a ") + typeName(obj.t) + " value has no method '" + m + "'", line);
    }
}

// ---------------------------------------------------------------- built-in functions

void Interp::installBuiltins() {
    auto def = [&](const std::string& name, std::function<Value(Interp&, std::vector<Value>&, int)> f) {
        globals->vars[name] = Value::nativeFn(name, std::move(f));
    };
    def("print", [](Interp& in, std::vector<Value>& a, int) {
        std::string s;
        for (size_t i = 0; i < a.size(); ++i) s += (i ? " " : "") + in.toString(a[i]);
        in.host()->output(s, false);
        return Value();
    });
    def("tostring", [](Interp& in, std::vector<Value>& a, int) { return Value::string(a.empty() ? "nil" : in.toString(a[0])); });
    def("tonumber", [](Interp&, std::vector<Value>& a, int) {
        if (a.empty()) return Value();
        if (a[0].t == Type::Number) return a[0];
        if (a[0].t != Type::String) return Value();
        char* end = nullptr;
        double v = std::strtod(a[0].s.c_str(), &end);
        return (end == a[0].s.c_str() || *end) ? Value() : Value::number(v);
    });
    def("type", [](Interp&, std::vector<Value>& a, int) { return Value::string(typeName(a.empty() ? Type::Nil : a[0].t)); });
    def("error", [](Interp& in, std::vector<Value>& a, int line) -> Value {
        in.error(a.empty() ? "error" : in.toString(a[0]), line);
    });
    // try(fn, ...): runs fn; an error doesn't stop the script. Returns {ok = true, value = ...} or {ok = false, error = "..."}
    def("try", [](Interp& in, std::vector<Value>& a, int line) {
        if (a.empty() || (a[0].t != Type::Function && a[0].t != Type::Native)) in.error("use: try(function() ... end)", line);
        std::vector<Value> args(a.begin() + 1, a.end());
        Value r = Value::newMap();
        int keepDepth = in.depth;
        try {
            Value v = in.call(a[0], args, line);
            (*r.map)["ok"] = Value::boolean(true);
            (*r.map)["value"] = v;
        } catch (const ScriptError& e) {
            if (e.msg.find("ran too long") != std::string::npos) throw;   // an endless loop still stops the script
            in.depth = keepDepth;
            (*r.map)["ok"] = Value::boolean(false);
            (*r.map)["error"] = Value::string("line " + std::to_string(e.line) + ": " + e.msg);
        }
        return r;
    });
    def("Vector", [](Interp& in, std::vector<Value>& a, int line) {
        vec3 v;
        for (size_t i = 0; i < a.size() && i < 3; ++i) (&v.x)[i] = (float)numArg(in, a[i], "Vector", line);
        return Value::vector(v);
    });
    def("Color", [](Interp& in, std::vector<Value>& a, int line) {
        vec3 v;
        for (size_t i = 0; i < a.size() && i < 3; ++i) (&v.x)[i] = (float)numArg(in, a[i], "Color", line);
        return Value::color(v);
    });
    def("rgb", [](Interp& in, std::vector<Value>& a, int line) {
        vec3 v;
        for (size_t i = 0; i < a.size() && i < 3; ++i) (&v.x)[i] = (float)(numArg(in, a[i], "rgb", line) / 255.0);
        return Value::color(v);
    });

    Value math = Value::newMap();
    auto mdef = [&](const std::string& name, std::function<Value(Interp&, std::vector<Value>&, int)> f) {
        (*math.map)[name] = Value::nativeFn("math." + name, std::move(f));
    };
    auto unary = [&](const char* name, double (*f)(double)) {
        std::string n = name;
        mdef(n, [n, f](Interp& in, std::vector<Value>& a, int line) {
            argc(in, a, 1, "math." + n, line);
            return Value::number(f(numArg(in, a[0], "math." + n, line)));
        });
    };
    unary("floor", [](double x) { return std::floor(x); });
    unary("ceil", [](double x) { return std::ceil(x); });
    unary("abs", [](double x) { return std::fabs(x); });
    unary("sqrt", [](double x) { return std::sqrt(x); });
    unary("sin", [](double x) { return std::sin(x); });
    unary("cos", [](double x) { return std::cos(x); });
    unary("tan", [](double x) { return std::tan(x); });
    unary("round", [](double x) { return std::round(x); });
    unary("rad", [](double x) { return x * 3.14159265358979 / 180.0; });
    unary("deg", [](double x) { return x * 180.0 / 3.14159265358979; });
    unary("asin", [](double x) { return std::asin(x < -1 ? -1 : (x > 1 ? 1 : x)); });
    unary("acos", [](double x) { return std::acos(x < -1 ? -1 : (x > 1 ? 1 : x)); });
    unary("exp", [](double x) { return std::exp(x); });
    mdef("log", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 1, "math.log", line);
        double x = numArg(in, a[0], "math.log", line);
        if (a.size() >= 2) return Value::number(std::log(x) / std::log(numArg(in, a[1], "math.log", line)));
        return Value::number(std::log(x));
    });
    mdef("pow", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 2, "math.pow", line);
        return Value::number(std::pow(numArg(in, a[0], "math.pow", line), numArg(in, a[1], "math.pow", line)));
    });
    unary("sign", [](double x) { return x > 0 ? 1.0 : (x < 0 ? -1.0 : 0.0); });
    mdef("atan", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 1, "math.atan", line);
        if (a.size() >= 2) return Value::number(std::atan2(numArg(in, a[0], "math.atan", line), numArg(in, a[1], "math.atan", line)));
        return Value::number(std::atan(numArg(in, a[0], "math.atan", line)));
    });
    mdef("atan2", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 2, "math.atan2", line);
        return Value::number(std::atan2(numArg(in, a[0], "math.atan2", line), numArg(in, a[1], "math.atan2", line)));
    });
    mdef("min", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 1, "math.min", line);
        double r = numArg(in, a[0], "math.min", line);
        for (size_t i = 1; i < a.size(); ++i) r = std::fmin(r, numArg(in, a[i], "math.min", line));
        return Value::number(r);
    });
    mdef("max", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 1, "math.max", line);
        double r = numArg(in, a[0], "math.max", line);
        for (size_t i = 1; i < a.size(); ++i) r = std::fmax(r, numArg(in, a[i], "math.max", line));
        return Value::number(r);
    });
    mdef("clamp", [](Interp& in, std::vector<Value>& a, int line) {
        argc(in, a, 3, "math.clamp", line);
        double x = numArg(in, a[0], "math.clamp", line), lo = numArg(in, a[1], "math.clamp", line), hi = numArg(in, a[2], "math.clamp", line);
        return Value::number(x < lo ? lo : (x > hi ? hi : x));
    });
    mdef("random", [](Interp& in, std::vector<Value>& a, int line) {
        static std::mt19937 rng(std::random_device{}());
        if (a.empty()) return Value::number(std::uniform_real_distribution<double>(0.0, 1.0)(rng));
        long long lo = 1, hi;
        if (a.size() == 1) hi = (long long)numArg(in, a[0], "math.random", line);
        else { lo = (long long)numArg(in, a[0], "math.random", line); hi = (long long)numArg(in, a[1], "math.random", line); }
        if (hi < lo) in.error("math.random: the maximum is smaller than the minimum", line);
        return Value::number((double)std::uniform_int_distribution<long long>(lo, hi)(rng));
    });
    (*math.map)["pi"] = Value::number(3.14159265358979);
    (*math.map)["huge"] = Value::number(HUGE_VAL);
    globals->vars["math"] = math;
}

} // namespace slc
