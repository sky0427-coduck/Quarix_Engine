#include "js_interpreter.h"
#include <cmath>
#include <cctype>
#include <algorithm>
#include <limits>
#include <cstdlib>
#include <cstdio>

namespace Quarix::JS {

// ------------------------------------------------------------
// 지역 헬퍼
// ------------------------------------------------------------
static bool isNumericKeyLocal(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!std::isdigit((unsigned char)c)) return false;
    return true;
}

static void collectNamesFromPattern(AstNode* pat, std::vector<std::string>& out) {
    if (!pat) return;
    switch (pat->kind) {
    case NodeKind::Identifier: out.push_back(pat->as<IdentData>().name); break;
    case NodeKind::ArrayPattern:
        for (auto& e : pat->as<ArrayPatternData>().elements) collectNamesFromPattern(e.get(), out);
        break;
    case NodeKind::ObjectPattern:
        for (auto& p : pat->as<ObjectPatternData>().properties) {
            if (p->kind == NodeKind::RestElement) collectNamesFromPattern(p->as<RestElemData>().arg.get(), out);
            else collectNamesFromPattern(p->as<PropertyData>().value.get(), out);
        }
        break;
    case NodeKind::AssignPattern: collectNamesFromPattern(pat->as<AssignPatternData>().left.get(), out); break;
    case NodeKind::RestElement: collectNamesFromPattern(pat->as<RestElemData>().arg.get(), out); break;
    default: break;
    }
}

static std::string jsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default:   out += c; break;
        }
    }
    return out;
}

static void jsonStringifyValue(const Value& v, std::string& out, int indent, int depth) {
    auto pad = [&](int d) { if (indent > 0) out += std::string((size_t)(indent * d), ' '); };
    switch (v.type) {
    case ValueType::Undefined: out += "null"; break;
    case ValueType::Null:      out += "null"; break;
    case ValueType::Boolean:   out += v.b ? "true" : "false"; break;
    case ValueType::Number:    out += std::isfinite(v.n) ? numberToString(v.n) : "null"; break;
    case ValueType::String:    out += "\"" + jsonEscape(v.s) + "\""; break;
    case ValueType::Object:
        if (!v.obj) { out += "null"; break; }
        if (v.obj->isCallableObj()) { out += "null"; break; }
        if (v.obj->kind == ObjectKind::Array) {
            out += "[";
            bool any = !v.obj->elements.empty();
            if (indent > 0 && any) out += "\n";
            for (size_t i = 0; i < v.obj->elements.size(); ++i) {
                pad(depth + 1);
                jsonStringifyValue(v.obj->elements[i], out, indent, depth + 1);
                if (i + 1 < v.obj->elements.size()) out += ",";
                if (indent > 0) out += "\n";
            }
            if (indent > 0 && any) pad(depth);
            out += "]";
        } else {
            out += "{";
            bool first = true;
            for (auto& k : v.obj->keyOrder) {
                auto it = v.obj->props.find(k);
                if (it == v.obj->props.end()) continue;
                const Value& fv = it->second.value;
                if (fv.isUndefined() || (fv.isObject() && fv.obj && fv.obj->isCallableObj())) continue;
                if (!first) out += ",";
                if (indent > 0) out += "\n";
                pad(depth + 1);
                out += "\"" + jsonEscape(k) + "\":";
                if (indent > 0) out += " ";
                jsonStringifyValue(fv, out, indent, depth + 1);
                first = false;
            }
            if (indent > 0 && !first) { out += "\n"; pad(depth); }
            out += "}";
        }
        break;
    }
}

static void jsonSkipWs(const std::string& s, size_t& i) {
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
}
static Value jsonParseValue(const std::string& s, size_t& i) {
    jsonSkipWs(s, i);
    if (i >= s.size()) return Value::undef();
    char c = s[i];
    if (c == '"') {
        i++; std::string out;
        while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\' && i + 1 < s.size()) {
                i++; char e = s[i];
                if (e == 'n') out += '\n'; else if (e == 't') out += '\t';
                else if (e == 'r') out += '\r'; else out += e;
                i++;
            } else out += s[i++];
        }
        if (i < s.size()) i++;
        return Value::str(out);
    }
    if (c == '{') {
        i++; auto obj = makePlainObject(); jsonSkipWs(s, i);
        if (i < s.size() && s[i] == '}') { i++; return Value::object(obj); }
        while (i < s.size()) {
            jsonSkipWs(s, i);
            Value key = jsonParseValue(s, i);
            jsonSkipWs(s, i); if (i < s.size() && s[i] == ':') i++;
            Value val = jsonParseValue(s, i);
            obj->setOwn(key.toString(), val);
            jsonSkipWs(s, i);
            if (i < s.size() && s[i] == ',') { i++; continue; }
            if (i < s.size() && s[i] == '}') { i++; break; }
            break;
        }
        return Value::object(obj);
    }
    if (c == '[') {
        i++; std::vector<Value> elems; jsonSkipWs(s, i);
        if (i < s.size() && s[i] == ']') { i++; return Value::object(makeArrayObject(elems)); }
        while (i < s.size()) {
            elems.push_back(jsonParseValue(s, i));
            jsonSkipWs(s, i);
            if (i < s.size() && s[i] == ',') { i++; continue; }
            if (i < s.size() && s[i] == ']') { i++; break; }
            break;
        }
        return Value::object(makeArrayObject(elems));
    }
    if (s.compare(i, 4, "true") == 0)  { i += 4; return Value::boolean(true); }
    if (s.compare(i, 5, "false") == 0) { i += 5; return Value::boolean(false); }
    if (s.compare(i, 4, "null") == 0)  { i += 4; return Value::null(); }
    size_t start = i;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) i++;
    while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i]=='.' || s[i]=='e' || s[i]=='E' || s[i]=='+' || s[i]=='-')) i++;
    if (i > start) { try { return Value::number(std::stod(s.substr(start, i - start))); } catch (...) { return Value::undef(); } }
    i++; return Value::undef();
}

// ------------------------------------------------------------
// 생성자 / 전역 설치
// ------------------------------------------------------------
Interpreter::Interpreter() {
    m_global = std::make_shared<Environment>(nullptr, true);
    m_objectProto   = std::make_shared<JSObject>();
    m_arrayProto    = std::make_shared<JSObject>();
    m_functionProto = std::make_shared<JSObject>();
    m_globalObj = makePlainObject(m_objectProto);
    m_global->declare("this", Value::object(m_globalObj));
    m_global->declare("globalThis", Value::object(m_globalObj));
    m_global->declare("undefined", Value::undef(), true);
    m_global->declare("NaN", Value::number(std::nan("")), true);
    m_global->declare("Infinity", Value::number(std::numeric_limits<double>::infinity()), true);
    setupGlobals();
}

void Interpreter::installConsole() {
    auto console = makePlainObject();
    auto logFn = [](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        std::string line;
        for (size_t i = 0; i < args.size(); ++i) { if (i) line += " "; line += args[i].toString(); }
        if (interp.onConsoleLog) interp.onConsoleLog(line); else printf("%s\n", line.c_str());
        return Value::undef();
    };
    console->setOwn("log",   Value::object(makeNativeFunction("log", logFn)));
    console->setOwn("warn",  Value::object(makeNativeFunction("warn", logFn)));
    console->setOwn("error", Value::object(makeNativeFunction("error", logFn)));
    console->setOwn("info",  Value::object(makeNativeFunction("info", logFn)));
    console->setOwn("debug", Value::object(makeNativeFunction("debug", logFn)));
    m_global->declare("console", Value::object(console));
}

void Interpreter::installMath() {
    auto math = makePlainObject();
    math->setOwn("PI", Value::number(3.14159265358979323846));
    math->setOwn("E",  Value::number(2.71828182845904523536));
    auto un = [&](const char* name, double(*fn)(double)) {
        math->setOwn(name, Value::object(makeNativeFunction(name, [fn](Interpreter&, Value, std::vector<Value>& args) -> Value {
            return Value::number(fn(args.empty() ? 0.0 : args[0].toNumber()));
        })));
    };
    un("abs", std::fabs); un("floor", std::floor); un("ceil", std::ceil);
    un("round", [](double x) { return std::floor(x + 0.5); });
    un("sqrt", std::sqrt); un("sin", std::sin); un("cos", std::cos); un("tan", std::tan);
    un("log", std::log); un("log2", std::log2); un("log10", std::log10); un("exp", std::exp);
    un("trunc", std::trunc);
    un("sign", [](double x) { return x > 0 ? 1.0 : (x < 0 ? -1.0 : x); });
    math->setOwn("pow", Value::object(makeNativeFunction("pow", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::number(std::pow(args.size() > 0 ? args[0].toNumber() : 0, args.size() > 1 ? args[1].toNumber() : 0));
    })));
    math->setOwn("max", Value::object(makeNativeFunction("max", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::number(-std::numeric_limits<double>::infinity());
        double m = args[0].toNumber(); for (auto& a : args) m = std::max(m, a.toNumber()); return Value::number(m);
    })));
    math->setOwn("min", Value::object(makeNativeFunction("min", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::number(std::numeric_limits<double>::infinity());
        double m = args[0].toNumber(); for (auto& a : args) m = std::min(m, a.toNumber()); return Value::number(m);
    })));
    math->setOwn("random", Value::object(makeNativeFunction("random", [](Interpreter&, Value, std::vector<Value>&) -> Value {
        return Value::number((double)std::rand() / ((double)RAND_MAX + 1.0));
    })));
    m_global->declare("Math", Value::object(math));
}

void Interpreter::installJSON() {
    auto json = makePlainObject();
    json->setOwn("stringify", Value::object(makeNativeFunction("stringify", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::undef();
        int indent = 0;
        if (args.size() > 2) { if (args[2].isNumber()) indent = (int)args[2].n; else if (args[2].isString()) indent = (int)args[2].s.size(); }
        std::string out; jsonStringifyValue(args[0], out, indent, 0);
        return Value::str(out);
    })));
    json->setOwn("parse", Value::object(makeNativeFunction("parse", [](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::undef();
        std::string s = args[0].toString(); size_t pos = 0;
        try { return jsonParseValue(s, pos); }
        catch (...) { interp.throwError("SyntaxError", "Unexpected token in JSON"); return Value::undef(); }
    })));
    m_global->declare("JSON", Value::object(json));
}

void Interpreter::installObjectCtor() {
    auto objectCtor = makeNativeFunction("Object", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isObject()) return args[0];
        return Value::object(makePlainObject());
    });
    objectCtor->setOwn("keys", Value::object(makeNativeFunction("keys", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out;
        if (!args.empty() && args[0].isObject() && args[0].obj) {
            if (args[0].obj->kind == ObjectKind::Array) for (size_t i = 0; i < args[0].obj->elements.size(); ++i) out.push_back(Value::str(std::to_string(i)));
            else for (auto& k : args[0].obj->keyOrder) out.push_back(Value::str(k));
        }
        return Value::object(makeArrayObject(out));
    })));
    objectCtor->setOwn("values", Value::object(makeNativeFunction("values", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out;
        if (!args.empty() && args[0].isObject() && args[0].obj) {
            if (args[0].obj->kind == ObjectKind::Array) out = args[0].obj->elements;
            else for (auto& k : args[0].obj->keyOrder) out.push_back(args[0].obj->props.at(k).value);
        }
        return Value::object(makeArrayObject(out));
    })));
    objectCtor->setOwn("entries", Value::object(makeNativeFunction("entries", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out;
        if (!args.empty() && args[0].isObject() && args[0].obj) {
            if (args[0].obj->kind == ObjectKind::Array) {
                for (size_t i = 0; i < args[0].obj->elements.size(); ++i)
                    out.push_back(Value::object(makeArrayObject({ Value::str(std::to_string(i)), args[0].obj->elements[i] })));
            } else {
                for (auto& k : args[0].obj->keyOrder)
                    out.push_back(Value::object(makeArrayObject({ Value::str(k), args[0].obj->props.at(k).value })));
            }
        }
        return Value::object(makeArrayObject(out));
    })));
    objectCtor->setOwn("assign", Value::object(makeNativeFunction("assign", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty() || !args[0].isObject()) return args.empty() ? Value::undef() : args[0];
        auto target = args[0].obj;
        for (size_t i = 1; i < args.size(); ++i)
            if (args[i].isObject() && args[i].obj)
                for (auto& k : args[i].obj->keyOrder) target->setOwn(k, args[i].obj->get(k));
        return args[0];
    })));
    objectCtor->setOwn("freeze", Value::object(makeNativeFunction("freeze", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return args.empty() ? Value::undef() : args[0];
    })));
    objectCtor->setOwn("create", Value::object(makeNativeFunction("create", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        JSObjectPtr proto = (!args.empty() && args[0].isObject()) ? args[0].obj : nullptr;
        return Value::object(makePlainObject(proto));
    })));
    objectCtor->setOwn("getPrototypeOf", Value::object(makeNativeFunction("getPrototypeOf", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isObject() && args[0].obj && args[0].obj->prototype) return Value::object(args[0].obj->prototype);
        return Value::null();
    })));
    m_global->declare("Object", Value::object(objectCtor));
}

void Interpreter::setupGlobals() {
    installConsole();
    installMath();
    installJSON();
    installObjectCtor();

    auto arrayCtor = makeNativeFunction("Array", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.size() == 1 && args[0].isNumber()) return Value::object(makeArrayObject(std::vector<Value>((size_t)args[0].n)));
        return Value::object(makeArrayObject(args));
    });
    arrayCtor->setOwn("isArray", Value::object(makeNativeFunction("isArray", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::boolean(!args.empty() && args[0].isObject() && args[0].obj && args[0].obj->kind == ObjectKind::Array);
    })));
    arrayCtor->setOwn("from", Value::object(makeNativeFunction("from", [](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::object(makeArrayObject());
        auto items = interp.iterableToVector(args[0]);
        if (args.size() > 1 && args[1].isCallable()) {
            std::vector<Value> out;
            for (size_t i = 0; i < items.size(); ++i) {
                std::vector<Value> cargs{ items[i], Value::number((double)i) };
                out.push_back(interp.callFunction(args[1].obj, Value::undef(), cargs));
            }
            return Value::object(makeArrayObject(out));
        }
        return Value::object(makeArrayObject(items));
    })));
    arrayCtor->setOwn("of", Value::object(makeNativeFunction("of", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::object(makeArrayObject(args));
    })));
    m_global->declare("Array", Value::object(arrayCtor));

    m_global->declare("setTimeout", Value::object(makeNativeFunction("setTimeout", [](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isCallable()) { std::vector<Value> cargs; interp.callFunction(args[0].obj, Value::undef(), cargs); }
        return Value::number(0);
    })));
    m_global->declare("clearTimeout", Value::object(makeNativeFunction("clearTimeout", [](Interpreter&, Value, std::vector<Value>&) -> Value { return Value::undef(); })));

    m_global->declare("String", Value::object(makeNativeFunction("String", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::str(args.empty() ? "" : args[0].toString());
    })));
    m_global->declare("Number", Value::object(makeNativeFunction("Number", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::number(args.empty() ? 0.0 : args[0].toNumber());
    })));
    m_global->declare("Boolean", Value::object(makeNativeFunction("Boolean", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::boolean(!args.empty() && args[0].toBoolean());
    })));
    m_global->declare("isNaN", Value::object(makeNativeFunction("isNaN", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::boolean(args.empty() || std::isnan(args[0].toNumber()));
    })));
    m_global->declare("parseInt", Value::object(makeNativeFunction("parseInt", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::number(std::nan(""));
        std::string s = args[0].toString(); int base = args.size() > 1 ? (int)args[1].toNumber() : 10; if (base == 0) base = 10;
        size_t i = 0; while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
        try { size_t pos; long long v = std::stoll(s.substr(i), &pos, base); if (pos == 0) return Value::number(std::nan("")); return Value::number((double)v); }
        catch (...) { return Value::number(std::nan("")); }
    })));
    m_global->declare("parseFloat", Value::object(makeNativeFunction("parseFloat", [](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::number(std::nan(""));
        try { size_t pos; double v = std::stod(args[0].toString(), &pos); if (pos == 0) return Value::number(std::nan("")); return Value::number(v); }
        catch (...) { return Value::number(std::nan("")); }
    })));

    // Error 계열 생성자 (Error/TypeError/RangeError/SyntaxError/ReferenceError)
    auto objectProto = m_objectProto;
    auto makeErrorCtor = [this, objectProto](const std::string& name) {
        auto ctor = makeNativeFunction(name, [name](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
            std::string msg = args.empty() ? "" : args[0].toString();
            JSObjectPtr target = (thisVal.isObject() && thisVal.obj) ? thisVal.obj : makePlainObject();
            target->kind = ObjectKind::Error;
            target->setOwn("name", Value::str(name));
            target->setOwn("message", Value::str(msg));
            return (thisVal.isObject() && thisVal.obj) ? Value::undef() : Value::object(target);
        });
        auto proto = makePlainObject(objectProto);
        proto->setOwn("name", Value::str(name));
        proto->setOwn("toString", Value::object(makeNativeFunction("toString", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
            std::string n = "Error", msg;
            if (thisVal.isObject() && thisVal.obj) { n = thisVal.obj->get("name").toString(); msg = thisVal.obj->get("message").toString(); }
            return Value::str(msg.empty() ? n : n + ": " + msg);
        })));
        ctor->setOwn("prototype", Value::object(proto));
        m_global->declare(name, Value::object(ctor));
    };
    makeErrorCtor("Error");
    makeErrorCtor("TypeError");
    makeErrorCtor("RangeError");
    makeErrorCtor("SyntaxError");
    makeErrorCtor("ReferenceError");
}

// ------------------------------------------------------------
// 오류 처리
// ------------------------------------------------------------
void Interpreter::throwError(const std::string& kind, const std::string& msg) {
    auto errObj = makePlainObject();
    errObj->kind = ObjectKind::Error;
    errObj->className = kind;
    errObj->setOwn("name", Value::str(kind));
    errObj->setOwn("message", Value::str(msg));
    throw ThrowSignal{ Value::object(errObj) };
}
void Interpreter::throwTypeError(const std::string& msg) { throwError("TypeError", msg); }

// ------------------------------------------------------------
// 실행 진입점
// ------------------------------------------------------------
void Interpreter::execute(AstPtr program) {
    AstNode* root = program.get();
    m_keepAlive.push_back(std::move(program));
    try {
        auto& d = root->as<ProgramData>();
        execBlockBody(d.body, m_global);
    } catch (ThrowSignal& ts) {
        std::string msg = (ts.value.isObject() && ts.value.obj) ? ts.value.obj->get("message").toString() : ts.value.toString();
        m_errors.push_back({ "Uncaught: " + msg, 0, 0 });
    } catch (ReturnSignal&) {
    } catch (BreakSignal&) {
    } catch (ContinueSignal&) {
    }
}

// ------------------------------------------------------------
// 호이스팅
// ------------------------------------------------------------
void Interpreter::collectVarNames(AstNode* stmt, std::vector<std::string>& out) {
    if (!stmt) return;
    switch (stmt->kind) {
    case NodeKind::VarDecl: {
        auto& d = stmt->as<VarDeclData>();
        if (d.kind == "var") for (auto& decl : d.declarators) collectNamesFromPattern(decl.id.get(), out);
        break;
    }
    case NodeKind::BlockStmt: for (auto& s : stmt->as<BlockStmtData>().body) collectVarNames(s.get(), out); break;
    case NodeKind::IfStmt: { auto& d = stmt->as<IfStmtData>(); collectVarNames(d.cons.get(), out); collectVarNames(d.alt.get(), out); break; }
    case NodeKind::WhileStmt: collectVarNames(stmt->as<WhileStmtData>().body.get(), out); break;
    case NodeKind::DoWhileStmt: collectVarNames(stmt->as<DoWhileData>().body.get(), out); break;
    case NodeKind::ForStmt: {
        auto& d = stmt->as<ForStmtData>();
        if (d.init && d.init->kind == NodeKind::VarDecl) collectVarNames(d.init.get(), out);
        collectVarNames(d.body.get(), out);
        break;
    }
    case NodeKind::ForInStmt: case NodeKind::ForOfStmt: {
        auto& d = stmt->as<ForInOfData>();
        if (d.left->kind == NodeKind::VarDecl) collectVarNames(d.left.get(), out);
        collectVarNames(d.body.get(), out);
        break;
    }
    case NodeKind::TryStmt: {
        auto& d = stmt->as<TryStmtData>();
        collectVarNames(d.block.get(), out);
        if (d.handler) collectVarNames(d.handler->as<CatchClauseData>().body.get(), out);
        if (d.finalizer) collectVarNames(d.finalizer.get(), out);
        break;
    }
    case NodeKind::SwitchStmt: {
        auto& d = stmt->as<SwitchStmtData>();
        for (auto& c : d.cases) for (auto& s : c->as<SwitchCaseData>().consequent) collectVarNames(s.get(), out);
        break;
    }
    case NodeKind::LabeledStmt: collectVarNames(stmt->as<LabeledStmtData>().body.get(), out); break;
    default: break;
    }
}

void Interpreter::hoist(const AstList& body, EnvPtr env) {
    std::vector<std::string> varNames;
    for (auto& stmt : body) collectVarNames(stmt.get(), varNames);
    Environment* target = env->nearestFunctionScope();
    for (auto& name : varNames) if (!target->vars.count(name)) target->vars[name] = Environment::Binding{ Value::undef(), false, true };

    for (auto& stmt : body) {
        if (stmt->kind == NodeKind::FunctionDecl) {
            auto& fd = stmt->as<FunctionData>();
            if (fd.id) env->declare(fd.id->as<IdentData>().name, makeClosure(stmt.get(), env));
        }
    }
}

void Interpreter::execBlockBody(const AstList& body, EnvPtr env) {
    hoist(body, env);
    for (auto& stmt : body) execStmt(stmt.get(), env);
}

// ------------------------------------------------------------
// 구조분해 / 대입
// ------------------------------------------------------------
void Interpreter::bindPattern(AstNode* pattern, Value value, EnvPtr env, const std::string& declKind) {
    destructure(pattern, std::move(value), env, true, declKind);
}
void Interpreter::assignToTarget(AstNode* target, Value value, EnvPtr env) {
    destructure(target, std::move(value), env, false, "");
}

void Interpreter::destructure(AstNode* target, Value value, EnvPtr env, bool isDeclare, const std::string& declKind) {
    if (!target) return;
    switch (target->kind) {
    case NodeKind::Identifier: {
        auto& name = target->as<IdentData>().name;
        if (isDeclare) {
            if (declKind == "var") env->declareVar(name, value);
            else env->declare(name, value, declKind == "const");
        } else {
            if (!env->assign(name, value)) m_global->declare(name, value);
        }
        break;
    }
    case NodeKind::MemberExpr: {
        auto& md = target->as<MemberExprData>();
        Value objVal = evalExpr(md.object.get(), env);
        std::string key = md.computed ? evalExpr(md.property.get(), env).toString() : md.property->as<IdentData>().name;
        setMember(objVal, key, value);
        break;
    }
    case NodeKind::ArrayPattern: case NodeKind::ArrayExpr: {
        auto& elems = (target->kind == NodeKind::ArrayPattern) ? target->as<ArrayPatternData>().elements : target->as<ArrayExprData>().elements;
        auto items = iterableToVector(value);
        size_t idx = 0;
        for (auto& el : elems) {
            if (!el) { idx++; continue; }
            if (el->kind == NodeKind::RestElement || el->kind == NodeKind::SpreadExpr) {
                std::vector<Value> rest;
                for (size_t j = idx; j < items.size(); ++j) rest.push_back(items[j]);
                AstNode* inner = (el->kind == NodeKind::RestElement) ? el->as<RestElemData>().arg.get() : el->as<SpreadExprData>().arg.get();
                destructure(inner, Value::object(makeArrayObject(rest)), env, isDeclare, declKind);
                idx = items.size();
                continue;
            }
            Value v = (idx < items.size()) ? items[idx] : Value::undef();
            if (el->kind == NodeKind::AssignPattern) {
                auto& apd = el->as<AssignPatternData>();
                if (v.isUndefined()) v = evalExpr(apd.right.get(), env);
                destructure(apd.left.get(), v, env, isDeclare, declKind);
            } else {
                destructure(el.get(), v, env, isDeclare, declKind);
            }
            idx++;
        }
        break;
    }
    case NodeKind::ObjectPattern: case NodeKind::ObjectExpr: {
        auto& props = (target->kind == NodeKind::ObjectPattern) ? target->as<ObjectPatternData>().properties : target->as<ObjectExprData>().properties;
        std::vector<std::string> usedKeys;
        for (auto& p : props) {
            if (p->kind == NodeKind::RestElement) {
                auto rest = makePlainObject(m_objectProto);
                if (value.isObject() && value.obj)
                    for (auto& k : value.obj->keyOrder)
                        if (std::find(usedKeys.begin(), usedKeys.end(), k) == usedKeys.end())
                            rest->setOwn(k, value.obj->get(k));
                destructure(p->as<RestElemData>().arg.get(), Value::object(rest), env, isDeclare, declKind);
                continue;
            }
            auto& pd = p->as<PropertyData>();
            std::string key = pd.computed ? evalExpr(pd.key.get(), env).toString()
                             : (pd.key->kind == NodeKind::Identifier ? pd.key->as<IdentData>().name : pd.key->as<LiteralData>().strVal);
            usedKeys.push_back(key);
            Value v = getMember(value, key);
            AstNode* valTarget = pd.value.get();
            if (valTarget && valTarget->kind == NodeKind::AssignPattern) {
                auto& apd = valTarget->as<AssignPatternData>();
                if (v.isUndefined()) v = evalExpr(apd.right.get(), env);
                destructure(apd.left.get(), v, env, isDeclare, declKind);
            } else {
                destructure(valTarget, v, env, isDeclare, declKind);
            }
        }
        break;
    }
    case NodeKind::AssignPattern: {
        auto& apd = target->as<AssignPatternData>();
        Value v = value.isUndefined() ? evalExpr(apd.right.get(), env) : value;
        destructure(apd.left.get(), v, env, isDeclare, declKind);
        break;
    }
    default: break;
    }
}

// ------------------------------------------------------------
// 문(Statement) 실행
// ------------------------------------------------------------
void Interpreter::execStmt(AstNode* node, EnvPtr env) {
    if (!node) return;
    switch (node->kind) {
    case NodeKind::EmptyStmt: case NodeKind::DebuggerStmt: break;
    case NodeKind::ExprStmt: evalExpr(node->as<ExprStmtData>().expr.get(), env); break;
    case NodeKind::BlockStmt: {
        EnvPtr blockEnv = std::make_shared<Environment>(env);
        execBlockBody(node->as<BlockStmtData>().body, blockEnv);
        break;
    }
    case NodeKind::VarDecl: {
        auto& d = node->as<VarDeclData>();
        for (auto& decl : d.declarators) {
            Value v = decl.init ? evalExpr(decl.init.get(), env) : Value::undef();
            bindPattern(decl.id.get(), v, env, d.kind);
        }
        break;
    }
    case NodeKind::FunctionDecl: {
        auto& d = node->as<FunctionData>();
        if (d.id) {
            std::string name = d.id->as<IdentData>().name;
            Value fnVal = makeClosure(node, env);
            if (!env->has(name)) env->declare(name, fnVal); else env->assign(name, fnVal);
        }
        break;
    }
    case NodeKind::ClassDecl: {
        Value cls = evalClass(node, env);
        auto& d = node->as<ClassData>();
        if (d.id) env->declare(d.id->as<IdentData>().name, cls);
        break;
    }
    case NodeKind::ImportDecl: break;
    case NodeKind::ExportDecl: {
        auto& d = node->as<ExportDeclData>();
        if (d.declaration) execStmt(d.declaration.get(), env);
        break;
    }
    case NodeKind::IfStmt: {
        auto& d = node->as<IfStmtData>();
        if (evalExpr(d.test.get(), env).toBoolean()) execStmt(d.cons.get(), env);
        else if (d.alt) execStmt(d.alt.get(), env);
        break;
    }
    case NodeKind::WhileStmt: {
        std::string label = m_pendingLabel; m_pendingLabel.clear();
        auto& d = node->as<WhileStmtData>();
        while (evalExpr(d.test.get(), env).toBoolean()) {
            try { if (d.body) execStmt(d.body.get(), env); }
            catch (BreakSignal& bs) { if (bs.label.empty() || bs.label == label) break; throw; }
            catch (ContinueSignal& cs) { if (!(cs.label.empty() || cs.label == label)) throw; }
        }
        break;
    }
    case NodeKind::DoWhileStmt: {
        std::string label = m_pendingLabel; m_pendingLabel.clear();
        auto& d = node->as<DoWhileData>();
        do {
            try { if (d.body) execStmt(d.body.get(), env); }
            catch (BreakSignal& bs) { if (bs.label.empty() || bs.label == label) break; throw; }
            catch (ContinueSignal& cs) { if (!(cs.label.empty() || cs.label == label)) throw; }
        } while (evalExpr(d.test.get(), env).toBoolean());
        break;
    }
    case NodeKind::ForStmt: {
        std::string label = m_pendingLabel; m_pendingLabel.clear();
        auto& d = node->as<ForStmtData>();
        EnvPtr loopEnv = std::make_shared<Environment>(env);
        if (d.init) { if (d.init->kind == NodeKind::VarDecl) execStmt(d.init.get(), loopEnv); else evalExpr(d.init.get(), loopEnv); }
        while (true) {
            if (d.test && !evalExpr(d.test.get(), loopEnv).toBoolean()) break;
            try { if (d.body) execStmt(d.body.get(), loopEnv); }
            catch (BreakSignal& bs) { if (bs.label.empty() || bs.label == label) break; throw; }
            catch (ContinueSignal& cs) { if (!(cs.label.empty() || cs.label == label)) throw; }
            if (d.update) evalExpr(d.update.get(), loopEnv);
        }
        break;
    }
    case NodeKind::ForInStmt: case NodeKind::ForOfStmt: {
        std::string label = m_pendingLabel; m_pendingLabel.clear();
        auto& d = node->as<ForInOfData>();
        bool isOf = (node->kind == NodeKind::ForOfStmt);
        Value rightVal = evalExpr(d.right.get(), env);
        std::vector<Value> items;
        std::vector<std::string> keys;
        if (isOf) items = iterableToVector(rightVal);
        else if (rightVal.isObject() && rightVal.obj) {
            if (rightVal.obj->kind == ObjectKind::Array) for (size_t i = 0; i < rightVal.obj->elements.size(); ++i) keys.push_back(std::to_string(i));
            else for (JSObject* o = rightVal.obj.get(); o; o = o->prototype.get()) for (auto& k : o->keyOrder) keys.push_back(k);
        }
        size_t count = isOf ? items.size() : keys.size();
        for (size_t i = 0; i < count; ++i) {
            EnvPtr iterEnv = std::make_shared<Environment>(env);
            Value cur = isOf ? items[i] : Value::str(keys[i]);
            if (d.left->kind == NodeKind::VarDecl) {
                auto& vd = d.left->as<VarDeclData>();
                bindPattern(vd.declarators[0].id.get(), cur, iterEnv, vd.kind);
            } else {
                assignToTarget(d.left.get(), cur, iterEnv);
            }
            try { if (d.body) execStmt(d.body.get(), iterEnv); }
            catch (BreakSignal& bs) { if (bs.label.empty() || bs.label == label) break; throw; }
            catch (ContinueSignal& cs) { if (!(cs.label.empty() || cs.label == label)) throw; }
        }
        break;
    }
    case NodeKind::ReturnStmt: {
        auto& d = node->as<ReturnStmtData>();
        throw ReturnSignal{ d.arg ? evalExpr(d.arg.get(), env) : Value::undef() };
    }
    case NodeKind::ThrowStmt: {
        auto& d = node->as<ThrowStmtData>();
        throw ThrowSignal{ evalExpr(d.arg.get(), env) };
    }
    case NodeKind::BreakStmt:    throw BreakSignal{ node->as<BreakStmtData>().label };
    case NodeKind::ContinueStmt: throw ContinueSignal{ node->as<ContinueStmtData>().label };
    case NodeKind::TryStmt: {
        auto& d = node->as<TryStmtData>();
        auto runFinally = [&]() { if (d.finalizer) execStmt(d.finalizer.get(), env); };
        try {
            try {
                execStmt(d.block.get(), env);
            } catch (ThrowSignal& ts) {
                if (d.handler) {
                    auto& cc = d.handler->as<CatchClauseData>();
                    EnvPtr catchEnv = std::make_shared<Environment>(env);
                    if (cc.param) bindPattern(cc.param.get(), ts.value, catchEnv, "let");
                    execStmt(cc.body.get(), catchEnv);
                } else throw;
            }
        } catch (...) { runFinally(); throw; }
        runFinally();
        break;
    }
    case NodeKind::SwitchStmt: {
        auto& d = node->as<SwitchStmtData>();
        Value disc = evalExpr(d.discriminant.get(), env);
        EnvPtr swEnv = std::make_shared<Environment>(env);
        int matchIdx = -1;
        for (size_t i = 0; i < d.cases.size(); ++i) {
            auto& sc = d.cases[i]->as<SwitchCaseData>();
            if (sc.test && evalExpr(sc.test.get(), swEnv).strictEquals(disc)) { matchIdx = (int)i; break; }
        }
        if (matchIdx == -1)
            for (size_t i = 0; i < d.cases.size(); ++i)
                if (!d.cases[i]->as<SwitchCaseData>().test) { matchIdx = (int)i; break; }
        if (matchIdx >= 0) {
            try {
                for (size_t i = (size_t)matchIdx; i < d.cases.size(); ++i)
                    for (auto& stmt : d.cases[i]->as<SwitchCaseData>().consequent) execStmt(stmt.get(), swEnv);
            } catch (BreakSignal& bs) { if (!bs.label.empty()) throw; }
        }
        break;
    }
    case NodeKind::LabeledStmt: {
        auto& d = node->as<LabeledStmtData>();
        bool bodyIsLoop = d.body && (d.body->kind == NodeKind::ForStmt || d.body->kind == NodeKind::WhileStmt ||
                                      d.body->kind == NodeKind::DoWhileStmt || d.body->kind == NodeKind::ForInStmt ||
                                      d.body->kind == NodeKind::ForOfStmt);
        if (bodyIsLoop) { m_pendingLabel = d.label; execStmt(d.body.get(), env); }
        else { try { execStmt(d.body.get(), env); } catch (BreakSignal& bs) { if (bs.label != d.label) throw; } }
        break;
    }
    case NodeKind::WithStmt: {
        auto& d = node->as<WithStmtData>();
        Value obj = evalExpr(d.object.get(), env);
        EnvPtr withEnv = std::make_shared<Environment>(env);
        if (obj.isObject() && obj.obj) for (auto& k : obj.obj->keyOrder) withEnv->declare(k, obj.obj->get(k));
        execStmt(d.body.get(), withEnv);
        break;
    }
    default: evalExpr(node, env); break;
    }
}

// ------------------------------------------------------------
// 식(Expression) 평가
// ------------------------------------------------------------
Value Interpreter::evalExpr(AstNode* node, EnvPtr env) {
    if (!node) return Value::undef();
    switch (node->kind) {
    case NodeKind::Literal: {
        auto& d = node->as<LiteralData>();
        switch (d.litKind) {
        case LiteralData::LitKind::Null:   return Value::null();
        case LiteralData::LitKind::Bool:   return Value::boolean(d.boolVal);
        case LiteralData::LitKind::Number: return Value::number(d.numVal);
        case LiteralData::LitKind::String: return Value::str(d.strVal);
        case LiteralData::LitKind::BigInt: {
            std::string raw = d.strVal; if (!raw.empty() && raw.back() == 'n') raw.pop_back();
            double v = 0;
            try {
                if (raw.size() > 2 && raw[0] == '0' && (raw[1] == 'x' || raw[1] == 'X')) v = (double)std::stoull(raw.substr(2), nullptr, 16);
                else if (raw.size() > 2 && raw[0] == '0' && (raw[1] == 'o' || raw[1] == 'O')) v = (double)std::stoull(raw.substr(2), nullptr, 8);
                else if (raw.size() > 2 && raw[0] == '0' && (raw[1] == 'b' || raw[1] == 'B')) v = (double)std::stoull(raw.substr(2), nullptr, 2);
                else v = std::stod(raw);
            } catch (...) {}
            return Value::number(v);
        }
        case LiteralData::LitKind::Regex: {
            auto o = makePlainObject(); o->className = "RegExp";
            std::string sv = d.strVal; size_t slash = sv.rfind('/');
            o->setOwn("source", Value::str(slash != std::string::npos ? sv.substr(0, slash) : sv));
            o->setOwn("flags",  Value::str(slash != std::string::npos ? sv.substr(slash + 1) : ""));
            return Value::object(o);
        }
        }
        return Value::undef();
    }
    case NodeKind::Identifier: {
        auto& name = node->as<IdentData>().name;
        if (auto* b = env->find(name)) return b->value;
        throwError("ReferenceError", name + " is not defined");
        return Value::undef();
    }
    case NodeKind::This: { auto* b = env->find("this"); return b ? b->value : Value::undef(); }
    case NodeKind::Super: return Value::undef();
    case NodeKind::TemplateLiteral: return evalTemplateLiteral(node, env);
    case NodeKind::ArrayExpr:  return evalArray(node, env);
    case NodeKind::ObjectExpr: return evalObject(node, env);
    case NodeKind::FunctionExpr: case NodeKind::ArrowExpr: return makeClosure(node, env);
    case NodeKind::ClassExpr: return evalClass(node, env);
    case NodeKind::UnaryExpr: { auto& d = node->as<UnaryExprData>(); return evalUnary(d.op, d.arg.get(), env, d.prefix); }
    case NodeKind::BinaryExpr: {
        auto& d = node->as<BinaryExprData>();
        Value l = evalExpr(d.left.get(), env), r = evalExpr(d.right.get(), env);
        return evalBinary(d.op, l, r);
    }
    case NodeKind::LogicalExpr: {
        auto& d = node->as<LogicalExprData>();
        Value l = evalExpr(d.left.get(), env);
        if (d.op == "&&") return l.toBoolean() ? evalExpr(d.right.get(), env) : l;
        if (d.op == "||") return l.toBoolean() ? l : evalExpr(d.right.get(), env);
        return l.isNullish() ? evalExpr(d.right.get(), env) : l;
    }
    case NodeKind::UpdateExpr: { auto& d = node->as<UpdateExprData>(); return evalUpdate(d.op, d.arg.get(), env, d.prefix); }
    case NodeKind::AssignExpr: {
        auto& d = node->as<AssignExprData>();
        if (d.op == "=") { Value rv = evalExpr(d.right.get(), env); assignToTarget(d.left.get(), rv, env); return rv; }
        Value curVal;
        if (d.left->kind == NodeKind::Identifier) { auto* b = env->find(d.left->as<IdentData>().name); curVal = b ? b->value : Value::undef(); }
        else curVal = evalMember(d.left.get(), env);
        if (d.op == "&&=" || d.op == "||=" || d.op == "??=") {
            bool doAssign = (d.op == "&&=") ? curVal.toBoolean() : (d.op == "||=") ? !curVal.toBoolean() : curVal.isNullish();
            if (!doAssign) return curVal;
            Value rv = evalExpr(d.right.get(), env);
            assignToTarget(d.left.get(), rv, env);
            return rv;
        }
        std::string baseOp = d.op.substr(0, d.op.size() - 1);
        Value rv = evalExpr(d.right.get(), env);
        Value nv = evalBinary(baseOp, curVal, rv);
        assignToTarget(d.left.get(), nv, env);
        return nv;
    }
    case NodeKind::ConditionalExpr: {
        auto& d = node->as<ConditionalData>();
        return evalExpr(d.test.get(), env).toBoolean() ? evalExpr(d.cons.get(), env) : evalExpr(d.alt.get(), env);
    }
    case NodeKind::CallExpr: return evalCall(node, env);
    case NodeKind::NewExpr:  return evalNew(node, env);
    case NodeKind::MemberExpr: return evalMember(node, env);
    case NodeKind::TaggedTemplateExpr: {
        auto& d = node->as<TaggedTemplateData>();
        Value thisVal = Value::undef(), tagFn;
        if (d.tag->kind == NodeKind::MemberExpr) tagFn = evalMember(d.tag.get(), env, &thisVal);
        else tagFn = evalExpr(d.tag.get(), env);
        auto& tl = d.quasi->as<TemplateLiteralData>();
        std::vector<Value> strings, raw;
        for (auto& q : tl.quasis) { auto& qd = q->as<TemplateElementData>(); strings.push_back(Value::str(qd.cooked)); raw.push_back(Value::str(qd.raw)); }
        auto stringsArr = makeArrayObject(strings);
        stringsArr->setOwn("raw", Value::object(makeArrayObject(raw)));
        std::vector<Value> args; args.push_back(Value::object(stringsArr));
        for (auto& e : tl.expressions) args.push_back(evalExpr(e.get(), env));
        if (!tagFn.isCallable()) throwTypeError("Tagged template value is not a function");
        return callFunction(tagFn.obj, thisVal, args);
    }
    case NodeKind::SequenceExpr: {
        Value last;
        for (auto& e : node->as<SequenceExprData>().exprs) last = evalExpr(e.get(), env);
        return last;
    }
    case NodeKind::SpreadExpr: return evalExpr(node->as<SpreadExprData>().arg.get(), env);
    case NodeKind::YieldExpr: {
        auto& d = node->as<YieldExprData>();
        return d.arg ? evalExpr(d.arg.get(), env) : Value::undef();
    }
    case NodeKind::AwaitExpr: {
        Value v = evalExpr(node->as<AwaitExprData>().arg.get(), env);
        if (v.isObject() && v.obj && v.obj->className == "Promise") return v.obj->get("__value__");
        return v;
    }
    case NodeKind::MetaProperty: {
        auto& d = node->as<MetaPropData>();
        if (d.meta == "new" && d.prop == "target") { auto* b = env->find("__newTarget__"); return b ? b->value : Value::undef(); }
        if (d.meta == "import" && d.prop == "meta") { auto o = makePlainObject(); o->setOwn("url", Value::str("about:quarix")); return Value::object(o); }
        return Value::undef();
    }
    case NodeKind::ImportExpr: return Value::object(makePlainObject());
    default: return Value::undef();
    }
}

Value Interpreter::evalUnary(const std::string& op, AstNode* argNode, EnvPtr env, bool) {
    if (op == "typeof") {
        if (argNode->kind == NodeKind::Identifier) {
            auto* b = env->find(argNode->as<IdentData>().name);
            return Value::str(b ? b->value.typeOf() : "undefined");
        }
        return Value::str(evalExpr(argNode, env).typeOf());
    }
    if (op == "delete") {
        if (argNode->kind == NodeKind::MemberExpr) {
            auto& md = argNode->as<MemberExprData>();
            Value objVal = evalExpr(md.object.get(), env);
            std::string key = md.computed ? evalExpr(md.property.get(), env).toString() : md.property->as<IdentData>().name;
            if (objVal.isObject() && objVal.obj) {
                if (objVal.obj->kind == ObjectKind::Array && isNumericKeyLocal(key)) {
                    size_t idx = (size_t)std::stoul(key);
                    if (idx < objVal.obj->elements.size()) objVal.obj->elements[idx] = Value::undef();
                    return Value::boolean(true);
                }
                return Value::boolean(objVal.obj->deleteOwn(key));
            }
        }
        return Value::boolean(true);
    }
    Value v = evalExpr(argNode, env);
    if (op == "!") return Value::boolean(!v.toBoolean());
    if (op == "-") return Value::number(-v.toNumber());
    if (op == "+") return Value::number(v.toNumber());
    if (op == "~") return Value::number((double)(~(int32_t)v.toNumber()));
    if (op == "void") return Value::undef();
    return Value::undef();
}

Value Interpreter::evalUpdate(const std::string& op, AstNode* argNode, EnvPtr env, bool prefix) {
    Value oldVal = (argNode->kind == NodeKind::MemberExpr) ? evalMember(argNode, env) : evalExpr(argNode, env);
    double n = oldVal.toNumber();
    Value newVal = Value::number(op == "++" ? n + 1 : n - 1);
    assignToTarget(argNode, newVal, env);
    return prefix ? newVal : Value::number(n);
}

Value Interpreter::evalBinary(const std::string& op, const Value& l, const Value& r) {
    if (op == "+") {
        if (l.type == ValueType::String || r.type == ValueType::String) return Value::str(l.toString() + r.toString());
        if ((l.type == ValueType::Number || l.type == ValueType::Boolean || l.isNullish()) &&
            (r.type == ValueType::Number || r.type == ValueType::Boolean || r.isNullish()))
            return Value::number(l.toNumber() + r.toNumber());
        return Value::str(l.toString() + r.toString());
    }
    if (op == "-") return Value::number(l.toNumber() - r.toNumber());
    if (op == "*") return Value::number(l.toNumber() * r.toNumber());
    if (op == "/") return Value::number(l.toNumber() / r.toNumber());
    if (op == "%") return Value::number(std::fmod(l.toNumber(), r.toNumber()));
    if (op == "**") return Value::number(std::pow(l.toNumber(), r.toNumber()));
    if (op == "==") return Value::boolean(l.looseEquals(r));
    if (op == "!=") return Value::boolean(!l.looseEquals(r));
    if (op == "===") return Value::boolean(l.strictEquals(r));
    if (op == "!==") return Value::boolean(!l.strictEquals(r));
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        if (l.type == ValueType::String && r.type == ValueType::String) {
            if (op == "<") return Value::boolean(l.s < r.s);
            if (op == ">") return Value::boolean(l.s > r.s);
            if (op == "<=") return Value::boolean(l.s <= r.s);
            return Value::boolean(l.s >= r.s);
        }
        double a = l.toNumber(), b = r.toNumber();
        if (op == "<") return Value::boolean(a < b);
        if (op == ">") return Value::boolean(a > b);
        if (op == "<=") return Value::boolean(a <= b);
        return Value::boolean(a >= b);
    }
    if (op == "&") return Value::number((double)((int32_t)l.toNumber() & (int32_t)r.toNumber()));
    if (op == "|") return Value::number((double)((int32_t)l.toNumber() | (int32_t)r.toNumber()));
    if (op == "^") return Value::number((double)((int32_t)l.toNumber() ^ (int32_t)r.toNumber()));
    if (op == "<<") return Value::number((double)((int32_t)l.toNumber() << ((int32_t)r.toNumber() & 31)));
    if (op == ">>") return Value::number((double)((int32_t)l.toNumber() >> ((int32_t)r.toNumber() & 31)));
    if (op == ">>>") return Value::number((double)((uint32_t)(int32_t)l.toNumber() >> ((int32_t)r.toNumber() & 31)));
    if (op == "in") return Value::boolean(r.isObject() && r.obj && r.obj->has(l.toString()));
    if (op == "instanceof") {
        if (!r.isCallable() || !l.isObject() || !l.obj) return Value::boolean(false);
        Value protoVal = r.obj->get("prototype");
        if (!protoVal.isObject()) return Value::boolean(false);
        for (JSObject* p = l.obj->prototype.get(); p; p = p->prototype.get()) if (p == protoVal.obj.get()) return Value::boolean(true);
        return Value::boolean(false);
    }
    return Value::undef();
}

Value Interpreter::evalTemplateLiteral(AstNode* node, EnvPtr env) {
    auto& d = node->as<TemplateLiteralData>();
    std::string result;
    for (size_t i = 0; i < d.quasis.size(); ++i) {
        result += d.quasis[i]->as<TemplateElementData>().cooked;
        if (i < d.expressions.size()) result += evalExpr(d.expressions[i].get(), env).toString();
    }
    return Value::str(result);
}

Value Interpreter::evalArray(AstNode* node, EnvPtr env) {
    auto& d = node->as<ArrayExprData>();
    std::vector<Value> out;
    for (auto& el : d.elements) {
        if (!el) { out.push_back(Value::undef()); continue; }
        if (el->kind == NodeKind::SpreadExpr) {
            auto items = iterableToVector(evalExpr(el->as<SpreadExprData>().arg.get(), env));
            for (auto& it2 : items) out.push_back(it2);
        } else out.push_back(evalExpr(el.get(), env));
    }
    return Value::object(makeArrayObject(std::move(out)));
}

Value Interpreter::evalObject(AstNode* node, EnvPtr env) {
    auto& d = node->as<ObjectExprData>();
    auto obj = makePlainObject(m_objectProto);
    for (auto& p : d.properties) {
        auto& pd = p->as<PropertyData>();
        if (pd.spread) {
            Value sv = evalExpr(pd.value->as<SpreadExprData>().arg.get(), env);
            if (sv.isObject() && sv.obj) {
                if (sv.obj->kind == ObjectKind::Array) for (size_t i = 0; i < sv.obj->elements.size(); ++i) obj->setOwn(std::to_string(i), sv.obj->elements[i]);
                else for (auto& k : sv.obj->keyOrder) obj->setOwn(k, sv.obj->get(k));
            }
            continue;
        }
        std::string key = pd.computed ? evalExpr(pd.key.get(), env).toString()
                         : (pd.key->kind == NodeKind::Identifier ? pd.key->as<IdentData>().name : pd.key->as<LiteralData>().strVal);
        if (pd.kind == "get" || pd.kind == "set") {
            Value fnVal = makeClosure(pd.value.get(), env, obj);
            if (pd.kind == "get") obj->getters[key] = fnVal.obj; else obj->setters[key] = fnVal.obj;
            continue;
        }
        obj->setOwn(key, evalExpr(pd.value.get(), env));
    }
    return Value::object(obj);
}

Value Interpreter::makeClosure(AstNode* fnNode, EnvPtr env, JSObjectPtr homeObject) {
    auto& d = fnNode->as<FunctionData>();
    auto obj = std::make_shared<JSObject>();
    obj->kind = ObjectKind::Function;
    obj->className = "Function";
    obj->prototype = m_functionProto;
    obj->fn = std::make_unique<JSObject::FunctionData>();
    obj->fn->paramsPtr = (void*)&d.params;
    obj->fn->bodyPtr   = (void*)d.body.get();
    obj->fn->closure   = env;
    obj->fn->isArrow   = (fnNode->kind == NodeKind::ArrowExpr);
    obj->fn->isAsync   = d.isAsync;
    obj->fn->isGenerator = d.isGenerator;
    obj->fn->homeObject = homeObject;
    obj->fn->name = d.id ? d.id->as<IdentData>().name : "";
    if (!obj->fn->isArrow) {
        auto proto = makePlainObject(m_objectProto);
        proto->setOwn("constructor", Value::object(obj));
        obj->setOwn("prototype", Value::object(proto));
    }
    return Value::object(obj);
}

Value Interpreter::evalClass(AstNode* node, EnvPtr env) {
    auto& d = node->as<ClassData>();
    JSObjectPtr superCtor, protoOfSuper;
    if (d.superClass) {
        Value sv = evalExpr(d.superClass.get(), env);
        if (sv.isCallable()) {
            superCtor = sv.obj;
            Value spv = superCtor->get("prototype");
            if (spv.isObject()) protoOfSuper = spv.obj;
        }
    }
    auto proto = makePlainObject(protoOfSuper ? protoOfSuper : m_objectProto);
    auto ctor = std::make_shared<JSObject>();
    ctor->className = "Function";
    ctor->prototype = superCtor ? superCtor : m_functionProto;
    ctor->fn = std::make_unique<JSObject::FunctionData>();
    ctor->fn->closure = env;
    ctor->fn->name = d.id ? d.id->as<IdentData>().name : "";
    ctor->fn->superCtor = superCtor;
    ctor->setOwn("prototype", Value::object(proto));
    proto->setOwn("constructor", Value::object(ctor));

    std::vector<AstNode*> instanceFields;
    AstNode* ctorNode = nullptr;
    auto& body = d.body->as<ClassBodyData>().members;
    for (auto& m : body) {
        if (m->kind == NodeKind::MethodDef) {
            auto& md = m->as<MethodDefData>();
            std::string key = md.computed ? evalExpr(md.key.get(), env).toString()
                             : (md.key->kind == NodeKind::Identifier ? md.key->as<IdentData>().name : md.key->as<LiteralData>().strVal);
            if (md.kind == "constructor") { ctorNode = md.value.get(); continue; }
            JSObjectPtr target = md.isStatic ? ctor : proto;
            Value fnVal = makeClosure(md.value.get(), env, target);
            if (md.kind == "get") target->getters[key] = fnVal.obj;
            else if (md.kind == "set") target->setters[key] = fnVal.obj;
            else target->setOwn(key, fnVal);
        } else if (m->kind == NodeKind::PropertyDef) {
            auto& pd = m->as<PropertyDefData>();
            if (pd.isStatic) {
                std::string key = pd.computed ? evalExpr(pd.key.get(), env).toString()
                                 : (pd.key->kind == NodeKind::Identifier ? pd.key->as<IdentData>().name : pd.key->as<LiteralData>().strVal);
                ctor->setOwn(key, pd.value ? evalExpr(pd.value.get(), env) : Value::undef());
            } else {
                instanceFields.push_back(m.get());
            }
        }
    }
    if (ctorNode) {
        ctor->kind = ObjectKind::Function;
        auto& fd = ctorNode->as<FunctionData>();
        ctor->fn->paramsPtr = (void*)&fd.params;
        ctor->fn->bodyPtr   = (void*)fd.body.get();
        ctor->fn->homeObject = proto;
    } else if (superCtor) {
        ctor->kind = ObjectKind::NativeFunction;
        ctor->native = [superCtor](Interpreter& interp, Value thisVal, std::vector<Value>& args) -> Value {
            interp.callFunction(superCtor, thisVal, args);
            return Value::undef();
        };
    } else {
        ctor->kind = ObjectKind::Function;
        static AstList emptyParams;
        m_keepAlive.push_back(makeNode(NodeKind::BlockStmt, BlockStmtData{}));
        ctor->fn->paramsPtr = (void*)&emptyParams;
        ctor->fn->bodyPtr   = (void*)m_keepAlive.back().get();
        ctor->fn->homeObject = proto;
    }

    auto fieldInitFn = makeNativeFunction("__fieldInit__", [this, instanceFields, env](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        for (auto* f : instanceFields) {
            auto& pd = f->as<PropertyDefData>();
            std::string key = pd.computed ? this->evalExpr(pd.key.get(), env).toString()
                             : (pd.key->kind == NodeKind::Identifier ? pd.key->as<IdentData>().name : pd.key->as<LiteralData>().strVal);
            EnvPtr fieldEnv = std::make_shared<Environment>(env);
            fieldEnv->declare("this", thisVal);
            Value v = pd.value ? this->evalExpr(pd.value.get(), fieldEnv) : Value::undef();
            if (thisVal.isObject() && thisVal.obj) thisVal.obj->setOwn(key, v);
        }
        return Value::undef();
    });
    ctor->setOwn("__fieldInit__", Value::object(fieldInitFn));
    return Value::object(ctor);
}

Value Interpreter::evalMember(AstNode* node, EnvPtr env, Value* outThis) {
    auto& d = node->as<MemberExprData>();
    if (d.object->kind == NodeKind::Super) {
        auto* homeB = env->find("__homeObject__");
        JSObjectPtr parentProto = (homeB && homeB->value.isObject() && homeB->value.obj) ? homeB->value.obj->prototype : nullptr;
        std::string key = d.computed ? evalExpr(d.property.get(), env).toString() : d.property->as<IdentData>().name;
        if (outThis) { auto* tb = env->find("this"); *outThis = tb ? tb->value : Value::undef(); }
        return parentProto ? parentProto->get(key) : Value::undef();
    }
    Value objVal = evalExpr(d.object.get(), env);
    if (outThis) *outThis = objVal;
    if (objVal.isNullish()) return Value::undef();
    std::string key = d.computed ? evalExpr(d.property.get(), env).toString() : d.property->as<IdentData>().name;
    return getMember(objVal, key);
}

std::vector<Value> Interpreter::evalArguments(const AstList& args, EnvPtr env) {
    std::vector<Value> out;
    for (auto& a : args) {
        if (a->kind == NodeKind::SpreadExpr) {
            auto items = iterableToVector(evalExpr(a->as<SpreadExprData>().arg.get(), env));
            for (auto& it2 : items) out.push_back(it2);
        } else out.push_back(evalExpr(a.get(), env));
    }
    return out;
}

Value Interpreter::evalCall(AstNode* node, EnvPtr env) {
    auto& d = node->as<CallExprData>();
    if (d.callee->kind == NodeKind::Super) {
        auto* superB = env->find("__superCtor__");
        auto* thisB  = env->find("this");
        if (!superB || !superB->value.isCallable()) { throwTypeError("'super' keyword is only valid inside a derived constructor"); }
        Value thisVal = thisB ? thisB->value : Value::undef();
        auto args = evalArguments(d.args, env);
        callFunction(superB->value.obj, thisVal, args);
        return Value::undef();
    }
    Value thisVal = Value::undef(), calleeVal;
    if (d.callee->kind == NodeKind::MemberExpr) calleeVal = evalMember(d.callee.get(), env, &thisVal);
    else calleeVal = evalExpr(d.callee.get(), env);
    if (d.optional && calleeVal.isNullish()) return Value::undef();
    if (!calleeVal.isCallable()) {
        std::string name = "value";
        if (d.callee->kind == NodeKind::Identifier) name = d.callee->as<IdentData>().name;
        else if (d.callee->kind == NodeKind::MemberExpr) {
            auto& md = d.callee->as<MemberExprData>();
            if (!md.computed && md.property->kind == NodeKind::Identifier) name = md.property->as<IdentData>().name;
        }
        throwTypeError(name + " is not a function");
    }
    auto args = evalArguments(d.args, env);
    return callFunction(calleeVal.obj, thisVal, args);
}

Value Interpreter::evalNew(AstNode* node, EnvPtr env) {
    auto& d = node->as<NewExprData>();
    Value ctorVal = evalExpr(d.callee.get(), env);
    if (!ctorVal.isCallable()) throwTypeError("not a constructor");
    auto args = evalArguments(d.args, env);
    JSObjectPtr ctor = ctorVal.obj;
    Value protoVal = ctor->get("prototype");
    auto instance = makePlainObject(protoVal.isObject() ? protoVal.obj : m_objectProto);
    instance->className = ctor->fn ? ctor->fn->name : ctor->nativeName;
    Value thisVal = Value::object(instance);
    Value fieldInit = ctor->get("__fieldInit__");
    if (fieldInit.isCallable()) { std::vector<Value> noArgs; callFunction(fieldInit.obj, thisVal, noArgs); }
    Value result = callFunction(ctor, thisVal, args);
    return result.isObject() ? result : thisVal;
}

// ------------------------------------------------------------
// 함수 호출
// ------------------------------------------------------------
Value Interpreter::callFunction(const JSObjectPtr& fnObj, Value thisVal, std::vector<Value> args) {
    if (!fnObj) { throwTypeError("undefined is not a function"); return Value::undef(); }
    if (fnObj->kind == ObjectKind::NativeFunction) return fnObj->native(*this, thisVal, args);
    if (fnObj->kind != ObjectKind::Function || !fnObj->fn) { throwTypeError("value is not a function"); return Value::undef(); }

    auto& fd = *fnObj->fn;
    EnvPtr callEnv = std::make_shared<Environment>(fd.closure, true);
    if (!fd.isArrow) {
        callEnv->declare("this", fd.hasBoundThis ? fd.boundThis : thisVal);
        if (fd.homeObject) callEnv->declare("__homeObject__", Value::object(fd.homeObject));
        if (fd.superCtor)  callEnv->declare("__superCtor__", Value::object(fd.superCtor));
        callEnv->declare("arguments", Value::object(makeArrayObject(args)));
    }

    auto* params = reinterpret_cast<AstList*>(fd.paramsPtr);
    size_t ai = 0;
    for (size_t i = 0; i < params->size(); ++i) {
        AstNode* p = (*params)[i].get();
        if (p->kind == NodeKind::RestElement) {
            std::vector<Value> rest;
            for (size_t j = ai; j < args.size(); ++j) rest.push_back(args[j]);
            bindPattern(p->as<RestElemData>().arg.get(), Value::object(makeArrayObject(rest)), callEnv, "let");
            ai = args.size();
            continue;
        }
        Value argVal = (ai < args.size()) ? args[ai] : Value::undef();
        if (p->kind == NodeKind::AssignPattern) {
            auto& apd = p->as<AssignPatternData>();
            if (argVal.isUndefined()) argVal = evalExpr(apd.right.get(), callEnv);
            bindPattern(apd.left.get(), argVal, callEnv, "let");
        } else {
            bindPattern(p, argVal, callEnv, "let");
        }
        ai++;
    }

    AstNode* body = reinterpret_cast<AstNode*>(fd.bodyPtr);
    try {
        if (body->kind == NodeKind::BlockStmt) {
            execBlockBody(body->as<BlockStmtData>().body, callEnv);
        } else if (body->kind == NodeKind::ExprStmt) {
            return evalExpr(body->as<ExprStmtData>().expr.get(), callEnv);
        } else {
            execStmt(body, callEnv);
        }
    } catch (ReturnSignal& rs) {
        return rs.value;
    }
    return Value::undef();
}

// ------------------------------------------------------------
// 프로퍼티 접근 (getter/setter, 배열/문자열 메서드 포함)
// ------------------------------------------------------------
Value Interpreter::getMember(const Value& objVal, const std::string& key, bool) {
    if (objVal.isNullish()) return Value::undef();
    if (objVal.isString()) return getStringMember(objVal.s, key);
    if (!objVal.isObject() || !objVal.obj) return Value::undef();
    auto& o = objVal.obj;
    for (JSObject* p = o.get(); p; p = p->prototype.get()) {
        auto it = p->getters.find(key);
        if (it != p->getters.end()) { std::vector<Value> noArgs; return callFunction(it->second, objVal, noArgs); }
    }
    if (o->kind == ObjectKind::Array) {
        Value arrMethod = getArrayMethod(o, key);
        if (!arrMethod.isUndefined()) return arrMethod;
    }
    return o->get(key);
}

void Interpreter::setMember(const Value& objVal, const std::string& key, Value val) {
    if (!objVal.isObject() || !objVal.obj) return;
    auto& o = objVal.obj;
    for (JSObject* p = o.get(); p; p = p->prototype.get()) {
        auto it = p->setters.find(key);
        if (it != p->setters.end()) { std::vector<Value> args{ val }; callFunction(it->second, objVal, args); return; }
    }
    o->set(key, std::move(val));
}

std::vector<Value> Interpreter::iterableToVector(const Value& v) {
    if (v.isObject() && v.obj && v.obj->kind == ObjectKind::Array) return v.obj->elements;
    if (v.isString()) {
        std::vector<Value> out;
        const std::string& s = v.s;
        size_t i = 0;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i];
            size_t len = (c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4;
            out.push_back(Value::str(s.substr(i, len)));
            i += len;
        }
        return out;
    }
    if (v.isObject() && v.obj) {
        if (v.obj->has("length")) {
            Value lenVal = v.obj->get("length");
            if (lenVal.isNumber()) {
                size_t len = (size_t)std::max(0.0, lenVal.n);
                std::vector<Value> out;
                for (size_t i = 0; i < len; ++i) out.push_back(v.obj->get(std::to_string(i)));
                return out;
            }
        }
        std::vector<Value> out;
        for (auto& k : v.obj->keyOrder) out.push_back(v.obj->get(k));
        return out;
    }
    throwTypeError("value is not iterable");
    return {};
}

Value Interpreter::getStringMember(const std::string& s, const std::string& key) {
    if (key == "length") {
        size_t len = 0;
        for (size_t i = 0; i < s.size();) { unsigned char c = (unsigned char)s[i]; i += (c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4; len++; }
        return Value::number((double)len);
    }
    if (isNumericKeyLocal(key)) {
        size_t idx = (size_t)std::stoul(key), i = 0, cnt = 0;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i]; size_t len = (c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4;
            if (cnt == idx) return Value::str(s.substr(i, len));
            i += len; cnt++;
        }
        return Value::undef();
    }
    std::string captured = s;
    if (key == "toUpperCase") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>&) -> Value {
        std::string r = captured; for (auto& c : r) c = (char)std::toupper((unsigned char)c); return Value::str(r); }));
    if (key == "toLowerCase") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>&) -> Value {
        std::string r = captured; for (auto& c : r) c = (char)std::tolower((unsigned char)c); return Value::str(r); }));
    if (key == "trim") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>&) -> Value {
        size_t a = captured.find_first_not_of(" \t\n\r\f\v"); if (a == std::string::npos) return Value::str("");
        size_t b = captured.find_last_not_of(" \t\n\r\f\v"); return Value::str(captured.substr(a, b - a + 1)); }));
    if (key == "includes") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        return Value::boolean(captured.find(args.empty() ? "" : args[0].toString()) != std::string::npos); }));
    if (key == "indexOf") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        auto pos = captured.find(args.empty() ? "" : args[0].toString()); return Value::number(pos == std::string::npos ? -1.0 : (double)pos); }));
    if (key == "slice" || key == "substring") return Value::object(makeNativeFunction(key, [captured, key](Interpreter&, Value, std::vector<Value>& args) -> Value {
        long len = (long)captured.size();
        long start = args.size() > 0 ? (long)args[0].toNumber() : 0;
        long end   = args.size() > 1 ? (long)args[1].toNumber() : len;
        if (key == "slice") { if (start < 0) start = std::max(0L, len + start); if (end < 0) end = std::max(0L, len + end); }
        start = std::clamp(start, 0L, len); end = std::clamp(end, 0L, len);
        if (end < start) { if (key == "substring") std::swap(start, end); else return Value::str(""); }
        return Value::str(captured.substr(start, end - start));
    }));
    if (key == "split") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string sep = args.empty() ? "" : args[0].toString();
        std::vector<Value> out;
        if (sep.empty()) { for (char c : captured) out.push_back(Value::str(std::string(1, c))); }
        else {
            size_t pos = 0, found;
            while ((found = captured.find(sep, pos)) != std::string::npos) { out.push_back(Value::str(captured.substr(pos, found - pos))); pos = found + sep.size(); }
            out.push_back(Value::str(captured.substr(pos)));
        }
        return Value::object(makeArrayObject(out));
    }));
    if (key == "replace" || key == "replaceAll") return Value::object(makeNativeFunction(key, [captured, key](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.size() < 2) return Value::str(captured);
        std::string from = args[0].toString(), to = args[1].toString(), result = captured;
        size_t pos = 0; bool all = (key == "replaceAll");
        while ((pos = result.find(from, pos)) != std::string::npos) {
            result.replace(pos, from.size(), to); pos += to.size();
            if (!all || from.empty()) break;
        }
        return Value::str(result);
    }));
    if (key == "charAt") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        long idx = args.empty() ? 0 : (long)args[0].toNumber();
        if (idx < 0 || (size_t)idx >= captured.size()) return Value::str("");
        return Value::str(std::string(1, captured[(size_t)idx]));
    }));
    if (key == "charCodeAt") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        long idx = args.empty() ? 0 : (long)args[0].toNumber();
        if (idx < 0 || (size_t)idx >= captured.size()) return Value::number(std::nan(""));
        return Value::number((double)(unsigned char)captured[(size_t)idx]);
    }));
    if (key == "startsWith") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string p = args.empty() ? "" : args[0].toString();
        return Value::boolean(captured.size() >= p.size() && captured.compare(0, p.size(), p) == 0);
    }));
    if (key == "endsWith") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string p = args.empty() ? "" : args[0].toString();
        return Value::boolean(captured.size() >= p.size() && captured.compare(captured.size() - p.size(), p.size(), p) == 0);
    }));
    if (key == "repeat") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        int cnt = args.empty() ? 0 : (int)args[0].toNumber(); std::string out; for (int i = 0; i < cnt; i++) out += captured; return Value::str(out);
    }));
    if (key == "concat") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string out = captured; for (auto& a : args) out += a.toString(); return Value::str(out);
    }));
    if (key == "padStart" || key == "padEnd") return Value::object(makeNativeFunction(key, [captured, key](Interpreter&, Value, std::vector<Value>& args) -> Value {
        size_t target = args.empty() ? 0 : (size_t)args[0].toNumber();
        std::string padStr = args.size() > 1 ? args[1].toString() : " ", s2 = captured;
        if (padStr.empty()) return Value::str(s2);
        while (s2.size() < target) {
            size_t need = target - s2.size();
            std::string chunk = padStr.size() >= need ? padStr.substr(0, need) : padStr;
            s2 = (key == "padStart") ? (chunk + s2) : (s2 + chunk);
        }
        return Value::str(s2);
    }));
    if (key == "toString") return Value::object(makeNativeFunction(key, [captured](Interpreter&, Value, std::vector<Value>&) -> Value { return Value::str(captured); }));
    return Value::undef();
}

Value Interpreter::getArrayMethod(const JSObjectPtr& self, const std::string& key) {
    if (key == "push") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        for (auto& a : args) self->elements.push_back(a); return Value::number((double)self->elements.size()); }));
    if (key == "pop") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>&) -> Value {
        if (self->elements.empty()) return Value::undef(); Value v = self->elements.back(); self->elements.pop_back(); return v; }));
    if (key == "shift") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>&) -> Value {
        if (self->elements.empty()) return Value::undef(); Value v = self->elements.front(); self->elements.erase(self->elements.begin()); return v; }));
    if (key == "unshift") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        self->elements.insert(self->elements.begin(), args.begin(), args.end()); return Value::number((double)self->elements.size()); }));
    if (key == "slice") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        long len = (long)self->elements.size();
        long start = args.size() > 0 ? (long)args[0].toNumber() : 0, end = args.size() > 1 ? (long)args[1].toNumber() : len;
        if (start < 0) start = std::max(0L, len + start); if (end < 0) end = std::max(0L, len + end);
        start = std::clamp(start, 0L, len); end = std::clamp(end, 0L, len);
        std::vector<Value> out; for (long i = start; i < end; i++) out.push_back(self->elements[i]);
        return Value::object(makeArrayObject(out));
    }));
    if (key == "splice") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        long len = (long)self->elements.size();
        long start = args.size() > 0 ? (long)args[0].toNumber() : 0; if (start < 0) start = std::max(0L, len + start); start = std::min(start, len);
        long delCount = args.size() > 1 ? (long)args[1].toNumber() : (len - start); delCount = std::clamp(delCount, 0L, len - start);
        std::vector<Value> removed(self->elements.begin() + start, self->elements.begin() + start + delCount);
        std::vector<Value> inserts(args.begin() + (long)std::min((size_t)2, args.size()), args.end());
        self->elements.erase(self->elements.begin() + start, self->elements.begin() + start + delCount);
        self->elements.insert(self->elements.begin() + start, inserts.begin(), inserts.end());
        return Value::object(makeArrayObject(removed));
    }));
    if (key == "concat") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out = self->elements;
        for (auto& a : args) { if (a.isObject() && a.obj && a.obj->kind == ObjectKind::Array) for (auto& e : a.obj->elements) out.push_back(e); else out.push_back(a); }
        return Value::object(makeArrayObject(out));
    }));
    if (key == "join") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string sep = args.empty() ? "," : args[0].toString(), out;
        for (size_t i = 0; i < self->elements.size(); ++i) { if (i) out += sep; auto& e = self->elements[i]; if (!e.isNullish()) out += e.toString(); }
        return Value::str(out);
    }));
    if (key == "reverse") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        std::reverse(self->elements.begin(), self->elements.end()); return thisVal; }));
    if (key == "indexOf") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::number(-1);
        for (size_t i = 0; i < self->elements.size(); ++i) if (self->elements[i].strictEquals(args[0])) return Value::number((double)i);
        return Value::number(-1);
    }));
    if (key == "includes") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::boolean(false);
        for (auto& e : self->elements) if (e.strictEquals(args[0])) return Value::boolean(true);
        return Value::boolean(false);
    }));
    if (key == "fill") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        Value v = args.empty() ? Value::undef() : args[0]; for (auto& e : self->elements) e = v; return thisVal; }));
    if (key == "flat") return Value::object(makeNativeFunction(key, [self](Interpreter&, Value, std::vector<Value>&) -> Value {
        std::vector<Value> out;
        for (auto& e : self->elements) { if (e.isObject() && e.obj && e.obj->kind == ObjectKind::Array) for (auto& ie : e.obj->elements) out.push_back(ie); else out.push_back(e); }
        return Value::object(makeArrayObject(out));
    }));
    if (key == "sort") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value thisVal, std::vector<Value>& args) -> Value {
        JSObjectPtr cmp = (!args.empty() && args[0].isCallable()) ? args[0].obj : nullptr;
        std::stable_sort(self->elements.begin(), self->elements.end(), [&](const Value& a, const Value& b) {
            if (cmp) { std::vector<Value> cargs{ a, b }; return interp.callFunction(cmp, Value::undef(), cargs).toNumber() < 0; }
            return a.toString() < b.toString();
        });
        return thisVal;
    }));
    if (key == "forEach") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (args.empty() || !args[0].isCallable()) return Value::undef();
        for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; interp.callFunction(args[0].obj, Value::undef(), cargs); }
        return Value::undef();
    }));
    if (key == "map") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out;
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; out.push_back(interp.callFunction(args[0].obj, Value::undef(), cargs)); }
        return Value::object(makeArrayObject(out));
    }));
    if (key == "filter") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        std::vector<Value> out;
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; if (interp.callFunction(args[0].obj, Value::undef(), cargs).toBoolean()) out.push_back(self->elements[i]); }
        return Value::object(makeArrayObject(out));
    }));
    if (key == "find") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; if (interp.callFunction(args[0].obj, Value::undef(), cargs).toBoolean()) return self->elements[i]; }
        return Value::undef();
    }));
    if (key == "findIndex") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; if (interp.callFunction(args[0].obj, Value::undef(), cargs).toBoolean()) return Value::number((double)i); }
        return Value::number(-1);
    }));
    if (key == "some") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; if (interp.callFunction(args[0].obj, Value::undef(), cargs).toBoolean()) return Value::boolean(true); }
        return Value::boolean(false);
    }));
    if (key == "every") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (!args.empty() && args[0].isCallable()) for (size_t i = 0; i < self->elements.size(); ++i) { std::vector<Value> cargs{ self->elements[i], Value::number((double)i), Value::object(self) }; if (!interp.callFunction(args[0].obj, Value::undef(), cargs).toBoolean()) return Value::boolean(false); }
        return Value::boolean(true);
    }));
    if (key == "reduce") return Value::object(makeNativeFunction(key, [self](Interpreter& interp, Value, std::vector<Value>& args) -> Value {
        if (args.empty() || !args[0].isCallable()) return Value::undef();
        size_t i = 0; Value acc;
        if (args.size() > 1) acc = args[1];
        else { if (self->elements.empty()) interp.throwTypeError("Reduce of empty array with no initial value"); acc = self->elements[0]; i = 1; }
        for (; i < self->elements.size(); ++i) { std::vector<Value> cargs{ acc, self->elements[i], Value::number((double)i), Value::object(self) }; acc = interp.callFunction(args[0].obj, Value::undef(), cargs); }
        return acc;
    }));
    return Value::undef();
}

} // namespace Quarix::JS
