#include "html_parser.h"
#include <algorithm>
#include <cctype>

namespace Quarix::HTML {

const std::unordered_set<std::string>& HtmlParser::pCloseTags() {
    static const std::unordered_set<std::string> s = {
        "address","article","aside","blockquote","details","div","dl",
        "fieldset","figcaption","figure","footer","form",
        "h1","h2","h3","h4","h5","h6",
        "header","hgroup","hr","main","menu","nav","ol",
        "p","pre","section","summary","table","ul"
    };
    return s;
}

const std::unordered_map<std::string, AutoCloseSpec>& HtmlParser::autoCloseTable() {
    static const std::unordered_map<std::string, AutoCloseSpec> t = {
        {"li",       {{"li"},                  {"ul","ol","menu"}}},
        {"dt",       {{"dt","dd"},             {"dl"}}},
        {"dd",       {{"dt","dd"},             {"dl"}}},
        {"tr",       {{"tr"},                  {"thead","tbody","tfoot","table"}}},
        {"td",       {{"td","th"},             {"tr"}}},
        {"th",       {{"td","th"},             {"tr"}}},
        {"colgroup", {{"colgroup"},            {"table"}}},
        {"caption",  {{"caption"},             {"table"}}},
        {"thead",    {{"thead","tbody","tfoot"},{"table"}}},
        {"tbody",    {{"thead","tbody","tfoot"},{"table"}}},
        {"tfoot",    {{"thead","tbody","tfoot"},{"table"}}},
        {"option",   {{"option"},              {"select","datalist","optgroup"}}},
        {"optgroup", {{"option","optgroup"},   {"select","datalist"}}},
        {"rb",       {{"rb"},                  {"ruby"}}},
        {"rt",       {{"rb","rt","rtc","rp"},  {"ruby"}}},
        {"rtc",      {{"rb","rt","rtc"},       {"ruby"}}},
        {"rp",       {{"rb","rt","rtc","rp"},  {"ruby"}}},
    };
    return t;
}

static const std::unordered_set<std::string> VOID_ELEMENTS = {
    "area","base","br","col","embed","hr","img","input",
    "link","meta","param","source","track","wbr"
};

bool HtmlParser::isVoidElement(const std::string& tag) const {
    return VOID_ELEMENTS.count(tag) > 0;
}

void HtmlParser::implicitlyCloseFor(const std::string& openingTag) {
    if (pCloseTags().count(openingTag)) {
        for (int i = (int)m_stack.size() - 1; i >= 0; --i) {
            if (m_stack[i]->tagName == "p") { m_stack.erase(m_stack.begin()+i, m_stack.end()); break; }
            if (pCloseTags().count(m_stack[i]->tagName) && m_stack[i]->tagName != "p") break;
        }
    }
    auto& table = autoCloseTable();
    auto it = table.find(openingTag);
    if (it == table.end()) return;
    const auto& spec = it->second;
    for (int i = (int)m_stack.size() - 1; i >= 0; --i) {
        const std::string& t = m_stack[i]->tagName;
        if (spec.boundaries.count(t)) break;
        if (spec.closes.count(t)) { m_stack.erase(m_stack.begin()+i, m_stack.end()); return; }
    }
}

void HtmlParser::insertText(const std::string& text) {
    auto node = std::make_unique<Node>();
    node->type = NodeType::Text;
    node->textContent = text;
    currentNode()->appendChild(std::move(node));
}

void HtmlParser::insertElement(const HtmlToken& token) {
    implicitlyCloseFor(token.name);
    auto node = std::make_unique<Node>();
    node->type = NodeType::Element;
    node->tagName = token.name;
    node->attributes = token.attributes;
    Node* raw = currentNode()->appendChild(std::move(node));
    if (token.name == "head") m_doc->head = raw;
    if (token.name == "body") m_doc->body = raw;
    if (!isVoidElement(token.name) && !token.selfClosing)
        m_stack.push_back(raw);
}

void HtmlParser::insertRawText(const HtmlToken& token) {
    auto node = std::make_unique<Node>();
    node->type = NodeType::RawText;
    node->tagName = token.rawParentTag;
    node->textContent = token.name;
    currentNode()->appendChild(std::move(node));
}

void HtmlParser::popTag(const std::string& tagName) {
    if (isVoidElement(tagName)) return;
    for (int i = (int)m_stack.size() - 1; i >= 0; --i) {
        if (m_stack[i]->tagName == tagName) {
            m_stack.erase(m_stack.begin()+i, m_stack.end()); return;
        }
    }
}

void HtmlParser::processToken(const HtmlToken& token) {
    switch (token.kind) {
    case TokenKind::Doctype: {
        auto node = std::make_unique<Node>(); node->type=NodeType::Doctype; node->tagName="!doctype";
        m_doc->appendChild(std::move(node)); break;
    }
    case TokenKind::StartTag:     insertElement(token); break;
    case TokenKind::SelfClosingTag: insertElement(token); break;
    case TokenKind::EndTag:       popTag(token.name); break;
    case TokenKind::Character:    insertText(token.name); break;
    case TokenKind::RawText:      insertRawText(token); break;
    case TokenKind::Comment: {
        auto node = std::make_unique<Node>(); node->type=NodeType::Comment; node->textContent=token.name;
        currentNode()->appendChild(std::move(node)); break;
    }
    case TokenKind::EndOfFile: break;
    }
}

std::unique_ptr<Document> HtmlParser::parse(const std::string& html) {
    auto doc = std::make_unique<Document>();
    m_doc = doc.get();
    m_stack.clear();
    HtmlTokenizer tokenizer(html);
    for (auto& token : tokenizer.tokenize()) processToken(token);
    return doc;
}

} // namespace Quarix::HTML
