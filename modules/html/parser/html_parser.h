#pragma once
#include "../dom/node.h"
#include "../tokenizer/html_tokenizer.h"
#include <memory>
#include <string>
#include <unordered_set>
#include <unordered_map>

// ============================================================
// Quarix HTML Module - Parser v3
// HTML5 Living Standard - 미완성 태그 오류 복구:
//  - void element: 항상 self-closing
//  - p / li / dt / dd / tr / td / th / option / optgroup / rb / rt / rtc / rp
//    → 같은 계열 열 때 암묵적 닫기 (boundary 고려)
//  - EOF시 스택에 남은 태그는 DOM에 이미 연결 → 무시
// ============================================================

namespace Quarix::HTML {

    struct AutoCloseSpec {
        std::unordered_set<std::string> closes;
        std::unordered_set<std::string> boundaries;
    };

    class HtmlParser {
    public:
        std::unique_ptr<Document> parse(const std::string& html);

    private:
        std::vector<Node*> m_stack;
        Document*          m_doc = nullptr;

        void processToken(const HtmlToken& token);
        void insertElement(const HtmlToken& token);
        void insertText(const std::string& text);
        void insertRawText(const HtmlToken& token);
        void popTag(const std::string& tagName);
        void implicitlyCloseFor(const std::string& openingTag);
        bool isVoidElement(const std::string& tag) const;

        Node* currentNode() const {
            return m_stack.empty() ? static_cast<Node*>(m_doc) : m_stack.back();
        }

        static const std::unordered_map<std::string, AutoCloseSpec>& autoCloseTable();
        static const std::unordered_set<std::string>& pCloseTags();
    };

} // namespace Quarix::HTML
