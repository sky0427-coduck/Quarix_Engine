#pragma once
#include "js_value.h"
#include "js_env.h"
#include "../parser/js_ast.h"
#include <vector>
#include <string>
#include <memory>

// ============================================================
// Quarix JS Runtime - Interpreter (Tree-walking)
//
// 지원 범위 (MVP):
//  - 변수(var/let/const), 함수 선언/표현식/화살표, 클로저
//  - 클래스(생성자/메서드/get·set/static/private-#field/상속·super)
//  - 제어문(if/while/do-while/for/for-in/for-of/switch/try-catch-finally)
//  - 구조분해, spread/rest, 템플릿 리터럴, 옵셔널 체이닝, nullish
//  - 내장: console, Math, JSON, Array/String/Object 메서드 일부
//
// 의도적으로 단순화한 부분 (정직하게 명시):
//  - generator(yield)는 진짜 코루틴이 아니라 즉시-완료 스텁
//  - async/await는 진짜 이벤트 루프가 아니라 동기적으로 즉시 처리
//    (Promise는 "이미 해결된 값의 래퍼"로만 동작)
//  - TDZ(let/const 임시 사각지대)는 구현 안 함 - 조기 접근해도 에러 안 남
// ============================================================

namespace Quarix::JS {

struct RuntimeError { std::string message; uint32_t line=0, col=0; };

class Interpreter {
public:
    Interpreter();

    // 스크립트 하나를 전역 스코프에서 실행. 실행 중 잡히지 않은 예외는
    // errors 목록에 쌓이고 실행은 중단되되 인터프리터 자체는 재사용 가능.
    void execute(AstPtr program);

    const std::vector<RuntimeError>& errors() const { return m_errors; }
    bool ok() const { return m_errors.empty(); }

    EnvPtr globalEnv() const { return m_global; }
    JSObjectPtr globalObject() const { return m_globalObj; }

    // 콘솔 출력 훅 (Exortus가 개발자 도구에 연결할 수 있도록)
    std::function<void(const std::string&)> onConsoleLog;

    // ---- 값 조작 (DOM 브릿지 등 외부에서도 사용) ----
    Value evalExpr(AstNode* node, EnvPtr env);
    void  execStmt(AstNode* node, EnvPtr env);
    void  execBlockBody(const AstList& body, EnvPtr env);
    Value callFunction(const JSObjectPtr& fn, Value thisVal, std::vector<Value> args);
    Value getMember(const Value& objVal, const std::string& key, bool optional=false);
    void  setMember(const Value& objVal, const std::string& key, Value val);
    void  throwTypeError(const std::string& msg);
    void  throwError(const std::string& kind, const std::string& msg);
    std::vector<Value> iterableToVector(const Value& v);

private:
    EnvPtr      m_global;
    JSObjectPtr m_globalObj;
    JSObjectPtr m_objectProto;
    JSObjectPtr m_arrayProto;
    JSObjectPtr m_functionProto;
    std::vector<AstPtr> m_keepAlive; // 클로저가 참조하는 AST 수명 보장
    std::vector<RuntimeError> m_errors;

    void setupGlobals();
    void installConsole();
    void installMath();
    void installJSON();
    void installObjectCtor();

    void hoist(const AstList& body, EnvPtr env);
    void collectVarNames(AstNode* stmt, std::vector<std::string>& out);
    void bindPattern(AstNode* pattern, Value value, EnvPtr env, const std::string& declKind);
    void assignToTarget(AstNode* target, Value value, EnvPtr env);
    void destructure(AstNode* target, Value value, EnvPtr env, bool isDeclare, const std::string& declKind);
    std::string m_pendingLabel; // LabeledStmt -> 바로 다음 루프에 라벨 전달

    Value evalBinary(const std::string& op, const Value& l, const Value& r);
    Value evalUnary(const std::string& op, AstNode* argNode, EnvPtr env, bool prefix);
    Value evalUpdate(const std::string& op, AstNode* argNode, EnvPtr env, bool prefix);
    Value evalCall(AstNode* node, EnvPtr env);
    Value evalNew(AstNode* node, EnvPtr env);
    Value evalMember(AstNode* node, EnvPtr env, Value* outThis=nullptr);
    Value evalTemplateLiteral(AstNode* node, EnvPtr env);
    Value evalClass(AstNode* node, EnvPtr env);
    Value evalArray(AstNode* node, EnvPtr env);
    Value evalObject(AstNode* node, EnvPtr env);
    Value makeClosure(AstNode* fnNode, EnvPtr env, JSObjectPtr homeObject=nullptr);

    std::vector<Value> evalArguments(const AstList& args, EnvPtr env);

    Value getStringMember(const std::string& s, const std::string& key);
    Value getArrayMethod(const JSObjectPtr& arr, const std::string& key);
};

} // namespace Quarix::JS
