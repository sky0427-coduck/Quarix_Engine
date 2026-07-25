#include "html_tokenizer.h"
#include <cctype>
#include <algorithm>
#include <cstdint>

namespace Quarix::HTML {

    HtmlTokenizer::HtmlTokenizer(const std::string& input)
        : m_input(input), m_pos(0) {}

    char HtmlTokenizer::peek(size_t offset) const {
        size_t idx = m_pos + offset;
        return idx < m_input.size() ? m_input[idx] : '\0';
    }

    char HtmlTokenizer::advance() {
        return m_pos < m_input.size() ? m_input[m_pos++] : '\0';
    }

    bool HtmlTokenizer::isEnd() const { return m_pos >= m_input.size(); }

    void HtmlTokenizer::skipWhitespace() {
        while (!isEnd() && std::isspace((unsigned char)peek())) advance();
    }

    bool HtmlTokenizer::matchStr(const std::string& s) {
        if (m_input.compare(m_pos, s.size(), s) == 0) { m_pos += s.size(); return true; }
        return false;
    }

    std::string HtmlTokenizer::decodeEntities(const std::string& s) {
        std::string out; out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] != '&') { out += s[i]; continue; }
            size_t semi = s.find(';', i + 1);
            if (semi == std::string::npos) { out += s[i]; continue; }
            std::string entity = s.substr(i + 1, semi - i - 1);
            if      (entity == "amp")   { out += '&'; }
            else if (entity == "lt")    { out += '<'; }
            else if (entity == "gt")    { out += '>'; }
            else if (entity == "quot")  { out += '"'; }
            else if (entity == "apos")  { out += '\''; }
            else if (entity == "nbsp")  { out += '\xc2'; out += '\xa0'; }
            else if (entity == "copy")  { out += "\xc2\xa9"; }
            else if (entity == "reg")   { out += "\xc2\xae"; }
            else if (entity == "trade") { out += "\xe2\x84\xa2"; }
            else if (entity == "mdash") { out += "\xe2\x80\x94"; }
            else if (entity == "ndash") { out += "\xe2\x80\x93"; }
            else if (entity == "hellip"){ out += "\xe2\x80\xa6"; }
            else if (entity == "laquo") { out += "\xc2\xab"; }
            else if (entity == "raquo") { out += "\xc2\xbb"; }
            else if (!entity.empty() && entity[0] == '#') {
                uint32_t cp = 0;
                if (entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X'))
                    cp = (uint32_t)std::stoul(entity.substr(2), nullptr, 16);
                else
                    cp = (uint32_t)std::stoul(entity.substr(1), nullptr, 10);
                if      (cp < 0x80)    { out += (char)cp; }
                else if (cp < 0x800)   { out += (char)(0xC0|(cp>>6)); out += (char)(0x80|(cp&0x3F)); }
                else if (cp < 0x10000) { out += (char)(0xE0|(cp>>12)); out += (char)(0x80|((cp>>6)&0x3F)); out += (char)(0x80|(cp&0x3F)); }
                else { out += (char)(0xF0|(cp>>18)); out += (char)(0x80|((cp>>12)&0x3F)); out += (char)(0x80|((cp>>6)&0x3F)); out += (char)(0x80|(cp&0x3F)); }
            } else {
                out += '&'; out += entity; out += ';'; i += entity.size(); continue;
            }
            i = semi;
        }
        return out;
    }

    std::string HtmlTokenizer::readTagName() {
        std::string name;
        while (!isEnd() && (std::isalnum((unsigned char)peek()) || peek()=='-' || peek()=='_' || peek()==':'))
            name += advance();
        for (char& c : name) c = (char)std::tolower((unsigned char)c);
        return name;
    }

    std::string HtmlTokenizer::readAttributeValue() {
        char quote = peek();
        if (quote == '"' || quote == '\'') {
            advance();
            std::string val;
            while (!isEnd() && peek() != quote) val += advance();
            advance();
            return decodeEntities(val);
        } else {
            std::string val;
            while (!isEnd() && !std::isspace((unsigned char)peek()) && peek() != '>') val += advance();
            return decodeEntities(val);
        }
    }

    std::unordered_map<std::string, std::string> HtmlTokenizer::readAttributes() {
        std::unordered_map<std::string, std::string> attrs;
        while (!isEnd() && peek() != '>' && !(peek()=='/' && peek(1)=='>')) {
            skipWhitespace();
            if (peek()=='>' || (peek()=='/' && peek(1)=='>')) break;
            std::string key;
            while (!isEnd() && peek()!='=' && peek()!='>' && !std::isspace((unsigned char)peek()) && peek()!='/')
                key += advance();
            for (char& c : key) c = (char)std::tolower((unsigned char)c);
            skipWhitespace();
            std::string value;
            if (peek()=='=') { advance(); skipWhitespace(); value = readAttributeValue(); }
            if (!key.empty()) attrs[key] = value;
        }
        return attrs;
    }

    HtmlToken HtmlTokenizer::readDoctype() {
        while (!isEnd() && peek() != '>') advance();
        advance();
        HtmlToken tok; tok.kind = TokenKind::Doctype; tok.name = "html"; return tok;
    }

    HtmlToken HtmlTokenizer::readComment() {
        std::string content;
        while (!isEnd()) {
            if (peek(0)=='-' && peek(1)=='-' && peek(2)=='>') { m_pos += 3; break; }
            content += advance();
        }
        HtmlToken tok; tok.kind = TokenKind::Comment; tok.name = content; return tok;
    }

    HtmlToken HtmlTokenizer::readRawText(const std::string& tagName, bool decodeEntitiesFlag) {
        std::string content;
        std::string endTag = "</" + tagName;
        while (!isEnd()) {
            if (peek() == '<') {
                bool match = true;
                for (size_t i = 0; i < endTag.size(); ++i) {
                    char c = m_pos + i < m_input.size() ? m_input[m_pos + i] : '\0';
                    if (std::tolower((unsigned char)c) != endTag[i]) { match = false; break; }
                }
                if (match) {
                    m_pos += endTag.size();
                    while (!isEnd() && peek() != '>') advance();
                    if (!isEnd()) advance();
                    break;
                }
            }
            content += advance();
        }
        HtmlToken tok;
        tok.kind = TokenKind::RawText;
        tok.name = decodeEntitiesFlag ? decodeEntities(content) : content;
        tok.rawParentTag = tagName;
        return tok;
    }

    HtmlToken HtmlTokenizer::readTag() {
        HtmlToken tok;
        bool closing = false;
        if (peek() == '/') { advance(); closing = true; }
        std::string name = readTagName();
        tok.name = name;
        if (closing) {
            tok.kind = TokenKind::EndTag;
            while (!isEnd() && peek() != '>') advance();
            advance();
            return tok;
        }
        tok.attributes = readAttributes();
        skipWhitespace();
        if (peek()=='/' && peek(1)=='>') {
            m_pos += 2; tok.kind = TokenKind::SelfClosingTag; tok.selfClosing = true;
        } else {
            if (!isEnd() && peek()=='>') advance();
            tok.kind = TokenKind::StartTag;
        }
        return tok;
    }

    HtmlToken HtmlTokenizer::readText(char first) {
        std::string text; text += first;
        while (!isEnd() && peek() != '<') text += advance();
        HtmlToken tok; tok.kind = TokenKind::Character; tok.name = decodeEntities(text); return tok;
    }

    std::vector<HtmlToken> HtmlTokenizer::tokenize() {
        std::vector<HtmlToken> tokens;
        while (!isEnd()) {
            char c = advance();
            if (c == '<') {
                if (peek(0)=='!' && peek(1)=='-' && peek(2)=='-') {
                    m_pos += 3; tokens.push_back(readComment());
                } else if (peek(0)=='!') {
                    advance(); tokens.push_back(readDoctype());
                } else {
                    HtmlToken tag = readTag();
                    bool isRaw    = tag.kind==TokenKind::StartTag && isRawTextElement(tag.name);
                    bool isRcdata = tag.kind==TokenKind::StartTag && isRcdataElement(tag.name);
                    if (isRaw || isRcdata) {
                        tokens.push_back(tag);
                        tokens.push_back(readRawText(tag.name, isRcdata));
                        HtmlToken endTok; endTok.kind=TokenKind::EndTag; endTok.name=tag.name;
                        tokens.push_back(endTok);
                    } else {
                        tokens.push_back(tag);
                    }
                }
            } else {
                tokens.push_back(readText(c));
            }
        }
        tokens.push_back({ TokenKind::EndOfFile, "" });
        return tokens;
    }

} // namespace Quarix::HTML
