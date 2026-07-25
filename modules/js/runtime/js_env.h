#pragma once
#include "js_value.h"
#include <unordered_map>
#include <memory>
#include <string>

// ============================================================
// Quarix JS Runtime - Environment (렉시컬 스코프 체인)
// var/let/const 바인딩 + 부모 스코프 탐색
// ============================================================

namespace Quarix::JS {

struct Environment : public std::enable_shared_from_this<Environment> {
    struct Binding { Value value; bool isConst=false; bool initialized=true; };

    std::shared_ptr<Environment> parent;
    std::unordered_map<std::string, Binding> vars;
    bool isFunctionScope = false; // var는 이 스코프까지 뚫고 올라가 선언됨

    explicit Environment(std::shared_ptr<Environment> p=nullptr, bool isFn=false)
        : parent(std::move(p)), isFunctionScope(isFn) {}

    // let/const/함수 파라미터 등 "현재 스코프"에 새로 선언
    void declare(const std::string& name, Value v, bool isConst=false) {
        vars[name] = Binding{ std::move(v), isConst, true };
    }

    // var는 가장 가까운 함수 스코프(또는 전역)에 선언되어야 함
    Environment* nearestFunctionScope() {
        Environment* e = this;
        while (e->parent && !e->isFunctionScope) e = e->parent.get();
        return e;
    }
    void declareVar(const std::string& name, Value v) {
        Environment* target = nearestFunctionScope();
        auto it = target->vars.find(name);
        if (it == target->vars.end()) target->vars[name] = Binding{ std::move(v), false, true };
        else if (!v.isUndefined()) it->second.value = std::move(v);
    }

    Binding* find(const std::string& name) {
        for (Environment* e = this; e; e = e->parent.get()) {
            auto it = e->vars.find(name);
            if (it != e->vars.end()) return &it->second;
        }
        return nullptr;
    }

    bool assign(const std::string& name, Value v) {
        if (auto* b = find(name)) {
            if (b->isConst) return false; // 호출측에서 TypeError로 처리
            b->value = std::move(v);
            return true;
        }
        return false;
    }

    bool has(const std::string& name) { return find(name) != nullptr; }
};

using EnvPtr = std::shared_ptr<Environment>;

} // namespace Quarix::JS
