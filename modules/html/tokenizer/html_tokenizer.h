#pragma once
#include <string>
#include <vector>
#include <unordered_map>

// ============================================================
// Quarix HTML Module - Tokenizer v2
// HTML5 스펙 §12.2 기반
// - Raw text mode: <script>, <style> 내부는 통째로 읽음 (entity 디코딩 안 함)
// - RCDATA mode: <textarea>, <title> 내부는 통째로 읽되 entity는 디코딩함
// - HTML entities 디코딩 (&amp; &lt; &gt; &#xxx; 등)
// ============================================================

namespace Quarix::HTML {

    enum class TokenKind {
        Doctype,
        StartTag,
        EndTag,
        SelfClosingTag,
        Character,
        Comment,
        RawText,
        EndOfFile
    };

    struct HtmlToken {
        TokenKind kind;
        std::string name;
        std::unordered_map<std::string, std::string> attributes;
        bool selfClosing = false;
        std::string rawParentTag;
    };

    class HtmlTokenizer {
    public:
        explicit HtmlTokenizer(const std::string& input);
        std::vector<HtmlToken> tokenize();

    private:
        std::string m_input;
        size_t      m_pos = 0;

        char        peek(size_t offset = 0) const;
        char        advance();
        bool        isEnd() const;
        void        skipWhitespace();
        bool        matchStr(const std::string& s);

        HtmlToken   readDoctype();
        HtmlToken   readComment();
        HtmlToken   readTag();
        HtmlToken   readText(char first);
        HtmlToken   readRawText(const std::string& tagName, bool decodeEntitiesFlag);

        std::unordered_map<std::string, std::string> readAttributes();
        std::string readAttributeValue();
        std::string readTagName();
        std::string decodeEntities(const std::string& s);

        static bool isRawTextElement(const std::string& tag) {
            return tag == "script" || tag == "style";
        }
        static bool isRcdataElement(const std::string& tag) {
            return tag == "textarea" || tag == "title";
        }
    };

} // namespace Quarix::HTML
