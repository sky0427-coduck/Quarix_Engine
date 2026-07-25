#pragma once
#include "js_interpreter.h"
#include "../../html/dom/node.h"
#include <unordered_map>
#include <memory>
#include <vector>
#include <string>

// ============================================================
// Quarix JS Runtime - DOM Bridge
//
// JS 인터프리터의 순수 값(Value/JSObject)과 실제 Quarix::HTML::Node
// 트리를 연결합니다. document.querySelector 등이 진짜 DOM을 읽고
// 쓰도록 만드는 계층입니다.
//
// 설계 원칙:
//  - js_interpreter.cpp/js_value.cpp 는 DOM을 전혀 모릅니다
//    (순수 JS 엔진으로 독립적으로 재사용 가능하게 유지).
//  - DOM 관련 지식은 전부 이 파일에만 존재합니다.
//  - 엘리먼트 wrapper는 Node* 기준으로 캐싱되어 동일 노드는
//    항상 동일 JS 객체(참조 동등성)를 반환합니다.
// ============================================================

namespace Quarix::JS {

class DomBridge {
public:
    DomBridge(Interpreter& interp, HTML::Document* doc);

    // document / window 전역을 인터프리터에 설치
    void install();

private:
    Interpreter&    m_interp;
    HTML::Document* m_doc;

    JSObjectPtr m_elementProto;
    JSObjectPtr m_documentObj;
    std::unordered_map<HTML::Node*, JSObjectPtr> m_wrappers;
    std::unordered_map<HTML::Node*, JSObjectPtr> m_styleWrappers;
    std::vector<std::unique_ptr<HTML::Node>>      m_detached; // createElement로 만들었지만 아직 트리에 안 붙은 노드

    JSObjectPtr wrapNode(HTML::Node* node);
    Value       wrapNodeValue(HTML::Node* node) { return node ? Value::object(wrapNode(node)) : Value::null(); }
    JSObjectPtr makeStyleObject(HTML::Node* node);
    JSObjectPtr makeClassListObject(HTML::Node* node);
    JSObjectPtr makeNodeListArray(const std::vector<HTML::Node*>& nodes);

    void setupElementPrototype();
    void setupDocumentObject();

    std::vector<HTML::Node*> querySelectorAll(HTML::Node* root, const std::string& selector, bool firstOnly);
    HTML::Node* querySelectorOne(HTML::Node* root, const std::string& selector);

    static std::string getTextContent(const HTML::Node* node);
    static void        setTextContent(HTML::Node* node, const std::string& text);
    static std::string serializeInnerHTML(const HTML::Node* node);
};

} // namespace Quarix::JS
