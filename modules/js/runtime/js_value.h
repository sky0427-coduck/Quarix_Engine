#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <functional>
#include <cstdint>

// ============================================================
// Quarix JS Runtime - Value 표현
//
// Value  : 원시값(undefined/null/boolean/number/string)은 값 타입,
//          object/array/function은 JSObject를 shared_ptr로 참조
//          (JS의 "객체는 참조로 취급" 의미론을 그대로 반영)
// ============================================================

namespace Quarix::HTML { class Node; }

namespace Quarix::JS {

class Interpreter;
class JSObject;
using JSObjectPtr = std::shared_ptr<JSObject>;

enum class ValueType { Undefined, Null, Boolean, Number, String, Object };

struct Value {
    ValueType   type = ValueType::Undefined;
    bool        b = false;
    double      n = 0.0;
    std::string s;
    JSObjectPtr obj;

    Value() = default;

    static Value undef()                { return Value(); }
    static Value null()                 { Value v; v.type=ValueType::Null; return v; }
    static Value boolean(bool x)        { Value v; v.type=ValueType::Boolean; v.b=x; return v; }
    static Value number(double x)       { Value v; v.type=ValueType::Number; v.n=x; return v; }
    static Value str(std::string x)     { Value v; v.type=ValueType::String; v.s=std::move(x); return v; }
    static Value object(JSObjectPtr o)  { Value v; v.type=ValueType::Object; v.obj=std::move(o); return v; }

    bool isUndefined() const { return type==ValueType::Undefined; }
    bool isNull()      const { return type==ValueType::Null; }
    bool isNullish()   const { return isUndefined()||isNull(); }
    bool isObject()    const { return type==ValueType::Object; }
    bool isString()    const { return type==ValueType::String; }
    bool isNumber()    const { return type==ValueType::Number; }
    bool isBoolean()   const { return type==ValueType::Boolean; }
    bool isCallable()  const;

    bool        toBoolean() const;
    double      toNumber()  const;
    std::string toString()  const;
    std::string typeOf()    const;

    bool strictEquals(const Value& o) const;
    bool looseEquals(const Value& o)  const;
};

std::string numberToString(double d);

// ------------------------------------------------------------
// JSObject: plain object / array / function / native function /
//           DOM element wrapper 를 하나의 타입으로 표현
// ------------------------------------------------------------
enum class ObjectKind { Plain, Array, Function, NativeFunction, Error, DomNode, DomDocument, DomClassList, DomStyle };

struct Environment; // fwd (js_env.h)

struct PropertySlot {
    Value value;
    bool  writable = true;
    bool  isConst  = false;
};

class JSObject : public std::enable_shared_from_this<JSObject> {
public:
    ObjectKind kind = ObjectKind::Plain;
    JSObjectPtr prototype; // [[Prototype]]
    std::string className = "Object"; // toString용 / instanceof 표시용

    // ---- 일반 프로퍼티 저장 (삽입 순서 보존) ----
    std::vector<std::string> keyOrder;
    std::unordered_map<std::string, PropertySlot> props;

    bool hasOwn(const std::string& key) const { return props.count(key) != 0; }
    void setOwn(const std::string& key, Value v, bool isConst=false);
    bool deleteOwn(const std::string& key);

    // 프로토타입 체인을 따라가는 get/set
    Value get(const std::string& key);
    void  set(const std::string& key, Value v);
    bool  has(const std::string& key);

    // ---- Array ----
    std::vector<Value> elements;

    // ---- Function (사용자 정의 함수: closure + AST 포인터) ----
    struct FunctionData {
        void*  paramsPtr = nullptr; // AstList* (js_ast.h 순환 include 회피용 void*)
        void*  bodyPtr   = nullptr; // AstNode*
        std::shared_ptr<Environment> closure;
        bool   isArrow     = false;
        bool   isAsync     = false;
        bool   isGenerator = false;
        bool   hasBoundThis= false;
        Value  boundThis;
        JSObjectPtr homeObject;  // super.foo() 참조용 (클래스 메서드일 때만) - 부모 프로토타입 탐색 시작점
        JSObjectPtr superCtor;   // super(...) 호출용 (생성자일 때만) - 부모 클래스 생성자
        std::string name;
    };
    std::unique_ptr<FunctionData> fn;

    // ---- 접근자 프로퍼티 (get/set) ----
    std::unordered_map<std::string, JSObjectPtr> getters;
    std::unordered_map<std::string, JSObjectPtr> setters;

    // ---- Native Function (C++ 로 구현된 builtin) ----
    using NativeFn = std::function<Value(Interpreter&, Value thisVal, std::vector<Value>&)>;
    NativeFn native;
    std::string nativeName;

    // ---- DOM 연결 (dom_bridge에서 사용) ----
    Quarix::HTML::Node* domNode = nullptr;

    bool isCallableObj() const { return kind==ObjectKind::Function || kind==ObjectKind::NativeFunction; }
};

inline JSObjectPtr makePlainObject(JSObjectPtr proto=nullptr) {
    auto o = std::make_shared<JSObject>();
    o->kind = ObjectKind::Plain;
    o->prototype = std::move(proto);
    return o;
}
inline JSObjectPtr makeArrayObject(std::vector<Value> elems={}) {
    auto o = std::make_shared<JSObject>();
    o->kind = ObjectKind::Array;
    o->className = "Array";
    o->elements = std::move(elems);
    return o;
}
inline JSObjectPtr makeNativeFunction(const std::string& name, JSObject::NativeFn fn) {
    auto o = std::make_shared<JSObject>();
    o->kind = ObjectKind::NativeFunction;
    o->className = "Function";
    o->nativeName = name;
    o->native = std::move(fn);
    return o;
}

// JS 예외/제어흐름 신호 (C++ exception으로 구현)
struct ThrowSignal   { Value value; };
struct ReturnSignal  { Value value; };
struct BreakSignal   { std::string label; };
struct ContinueSignal{ std::string label; };

} // namespace Quarix::JS
