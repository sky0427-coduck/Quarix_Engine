#include "js_value.h"
#include <cmath>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>

namespace Quarix::JS {

static bool isAllDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!std::isdigit((unsigned char)c)) return false;
    return true;
}
static std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\n\r\f\v");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\n\r\f\v");
    return s.substr(a, b - a + 1);
}

std::string numberToString(double d) {
    if (std::isnan(d)) return "NaN";
    if (std::isinf(d)) return d > 0 ? "Infinity" : "-Infinity";
    if (d == 0) return "0";
    if (d == (double)(int64_t)d && std::fabs(d) < 1e15) {
        char buf[32]; snprintf(buf, sizeof(buf), "%lld", (long long)d);
        return buf;
    }
    std::ostringstream oss;
    oss << std::setprecision(15) << d;
    return oss.str();
}

bool Value::isCallable() const { return type == ValueType::Object && obj && obj->isCallableObj(); }

bool Value::toBoolean() const {
    switch (type) {
    case ValueType::Undefined: case ValueType::Null: return false;
    case ValueType::Boolean:   return b;
    case ValueType::Number:    return n != 0.0 && !std::isnan(n);
    case ValueType::String:    return !s.empty();
    case ValueType::Object:    return true;
    }
    return false;
}

double Value::toNumber() const {
    switch (type) {
    case ValueType::Undefined: return std::nan("");
    case ValueType::Null:      return 0.0;
    case ValueType::Boolean:   return b ? 1.0 : 0.0;
    case ValueType::Number:    return n;
    case ValueType::String: {
        std::string t = trimStr(s);
        if (t.empty()) return 0.0;
        try {
            size_t pos;
            double v = std::stod(t, &pos);
            if (pos == t.size()) return v;
        } catch (...) {}
        return std::nan("");
    }
    case ValueType::Object:
        if (obj && obj->kind == ObjectKind::Array) {
            if (obj->elements.empty()) return 0.0;
            if (obj->elements.size() == 1) return obj->elements[0].toNumber();
        }
        return std::nan("");
    }
    return std::nan("");
}

std::string Value::toString() const {
    switch (type) {
    case ValueType::Undefined: return "undefined";
    case ValueType::Null:      return "null";
    case ValueType::Boolean:   return b ? "true" : "false";
    case ValueType::Number:    return numberToString(n);
    case ValueType::String:    return s;
    case ValueType::Object: {
        if (!obj) return "null";
        if (obj->kind == ObjectKind::Array) {
            std::string out;
            for (size_t i = 0; i < obj->elements.size(); ++i) {
                if (i) out += ",";
                auto& e = obj->elements[i];
                if (!e.isNullish()) out += e.toString();
            }
            return out;
        }
        if (obj->isCallableObj())
            return "function " + (obj->fn ? obj->fn->name : obj->nativeName) + "() { [native code] }";
        return "[object " + obj->className + "]";
    }
    }
    return "";
}

std::string Value::typeOf() const {
    switch (type) {
    case ValueType::Undefined: return "undefined";
    case ValueType::Null:      return "object";
    case ValueType::Boolean:   return "boolean";
    case ValueType::Number:    return "number";
    case ValueType::String:    return "string";
    case ValueType::Object:    return (obj && obj->isCallableObj()) ? "function" : "object";
    }
    return "undefined";
}

bool Value::strictEquals(const Value& o) const {
    if (type != o.type) return false;
    switch (type) {
    case ValueType::Undefined: case ValueType::Null: return true;
    case ValueType::Boolean: return b == o.b;
    case ValueType::Number:  return n == o.n;
    case ValueType::String:  return s == o.s;
    case ValueType::Object:  return obj.get() == o.obj.get();
    }
    return false;
}

bool Value::looseEquals(const Value& o) const {
    if (type == o.type) return strictEquals(o);
    if (isNullish() && o.isNullish()) return true;
    if (isNullish() || o.isNullish()) return false;
    if (type == ValueType::Number && o.type == ValueType::String) return n == o.toNumber();
    if (type == ValueType::String && o.type == ValueType::Number) return toNumber() == o.n;
    if (type == ValueType::Boolean) return Value::number(b ? 1.0 : 0.0).looseEquals(o);
    if (o.type == ValueType::Boolean) return looseEquals(Value::number(o.b ? 1.0 : 0.0));
    if (type == ValueType::Object && (o.type == ValueType::Number || o.type == ValueType::String))
        return Value::str(toString()).looseEquals(o);
    if (o.type == ValueType::Object && (type == ValueType::Number || type == ValueType::String))
        return o.looseEquals(*this);
    return false;
}

// ------------------------------------------------------------
// JSObject
// ------------------------------------------------------------
void JSObject::setOwn(const std::string& key, Value v, bool isConst) {
    auto it = props.find(key);
    if (it == props.end()) {
        keyOrder.push_back(key);
        props[key] = PropertySlot{ std::move(v), true, isConst };
    } else {
        it->second.value = std::move(v);
    }
}

bool JSObject::deleteOwn(const std::string& key) {
    auto it = props.find(key);
    if (it == props.end()) return false;
    props.erase(it);
    keyOrder.erase(std::remove(keyOrder.begin(), keyOrder.end(), key), keyOrder.end());
    return true;
}

Value JSObject::get(const std::string& key) {
    if (kind == ObjectKind::Array) {
        if (key == "length") return Value::number((double)elements.size());
        if (isAllDigits(key)) {
            size_t idx = (size_t)std::stoul(key);
            if (idx < elements.size()) return elements[idx];
            return Value::undef();
        }
    }
    if (kind == ObjectKind::Function || kind == ObjectKind::NativeFunction) {
        if (key == "name") return Value::str(fn ? fn->name : nativeName);
    }
    for (JSObject* o = this; o; o = o->prototype.get()) {
        auto it = o->props.find(key);
        if (it != o->props.end()) return it->second.value;
    }
    return Value::undef();
}

void JSObject::set(const std::string& key, Value v) {
    if (kind == ObjectKind::Array) {
        if (key == "length") {
            size_t newLen = (size_t)std::max(0.0, v.toNumber());
            elements.resize(newLen);
            return;
        }
        if (isAllDigits(key)) {
            size_t idx = (size_t)std::stoul(key);
            if (idx >= elements.size()) elements.resize(idx + 1);
            elements[idx] = std::move(v);
            return;
        }
    }
    setOwn(key, std::move(v));
}

bool JSObject::has(const std::string& key) {
    if (kind == ObjectKind::Array) {
        if (key == "length") return true;
        if (isAllDigits(key)) return (size_t)std::stoul(key) < elements.size();
    }
    for (JSObject* o = this; o; o = o->prototype.get())
        if (o->props.count(key)) return true;
    return false;
}

} // namespace Quarix::JS
