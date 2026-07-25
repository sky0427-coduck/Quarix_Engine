#include "dom_bridge.h"
#include "../../html/parser/html_parser.h"
#include "../../css/parser/css_parser.h"
#include "../../css/parser/css_om.h"
#include "../../css/cascade/css_cascade.h"
#include <algorithm>
#include <sstream>
#include <functional>

// ============================================================
// Quarix JS Runtime - DOM Bridge 구현
// ============================================================

namespace Quarix::JS {

// ------------------------------------------------------------
// 인라인 style="" 문자열 파싱/직렬화 (CSS 모듈에 의존하지 않는 경량 버전)
// ------------------------------------------------------------
static std::string trimWs(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\n\r");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\n\r");
    return s.substr(a, b - a + 1);
}
static std::vector<std::pair<std::string, std::string>> parseStyleAttr(const std::string& s) {
    std::vector<std::pair<std::string, std::string>> out;
    std::string key, val; bool inVal = false;
    for (char c : s + ";") {
        if (!inVal && c == ':') { inVal = true; }
        else if (c == ';') {
            std::string k = trimWs(key), v = trimWs(val);
            if (!k.empty()) out.push_back({ k, v });
            key.clear(); val.clear(); inVal = false;
        } else { if (inVal) val += c; else key += c; }
    }
    return out;
}
static std::string serializeStyleAttr(const std::vector<std::pair<std::string, std::string>>& decls) {
    std::string out;
    for (auto& kv : decls) out += kv.first + ": " + kv.second + "; ";
    return out;
}

static std::string escapeHtmlText(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

// ------------------------------------------------------------
// 정적 DOM 헬퍼
// ------------------------------------------------------------
std::string DomBridge::getTextContent(const HTML::Node* node) {
    if (!node) return "";
    if (node->type == HTML::NodeType::Text) return node->textContent;
    std::string out;
    for (auto& c : node->children) out += getTextContent(c.get());
    return out;
}

void DomBridge::setTextContent(HTML::Node* node, const std::string& text) {
    if (!node) return;
    node->children.clear();
    auto t = std::make_unique<HTML::Node>();
    t->type = HTML::NodeType::Text;
    t->textContent = text;
    node->appendChild(std::move(t));
}

std::string DomBridge::serializeInnerHTML(const HTML::Node* node) {
    if (!node) return "";
    std::string out;
    for (auto& c : node->children) {
        switch (c->type) {
        case HTML::NodeType::Text:    out += escapeHtmlText(c->textContent); break;
        case HTML::NodeType::Comment: out += "<!--" + c->textContent + "-->"; break;
        case HTML::NodeType::RawText: out += c->textContent; break;
        case HTML::NodeType::Element: {
            out += "<" + c->tagName;
            for (auto& kv : c->attributes) out += " " + kv.first + "=\"" + escapeHtmlText(kv.second) + "\"";
            out += ">";
            out += serializeInnerHTML(c.get());
            out += "</" + c->tagName + ">";
            break;
        }
        default: break;
        }
    }
    return out;
}

// ------------------------------------------------------------
// 생성자
// ------------------------------------------------------------
DomBridge::DomBridge(Interpreter& interp, HTML::Document* doc) : m_interp(interp), m_doc(doc) {}

// ------------------------------------------------------------
// 셀렉터 매칭 (기존 CSS 모듈의 매칭 로직 재사용)
// ------------------------------------------------------------
std::vector<HTML::Node*> DomBridge::querySelectorAll(HTML::Node* root, const std::string& selector, bool firstOnly) {
    std::vector<HTML::Node*> result;
    if (!root) return result;
    CSS::CssParser parser;
    CSS::StyleSheet sheet;
    try { sheet = parser.parse(selector + "{}"); } catch (...) { return result; }
    if (sheet.rules.empty() || sheet.rules[0].selectors.empty()) return result;
    auto& selectors = sheet.rules[0].selectors;
    CSS::CascadeEngine engine;

    std::function<void(HTML::Node*)> walk = [&](HTML::Node* n) {
        if (!n || (firstOnly && !result.empty())) return;
        if (n->isElement()) {
            for (auto& sel : selectors) {
                if (engine.matchesSelector(sel, n)) { result.push_back(n); break; }
            }
            if (firstOnly && !result.empty()) return;
        }
        for (auto& c : n->children) {
            walk(c.get());
            if (firstOnly && !result.empty()) return;
        }
    };
    for (auto& c : root->children) {
        walk(c.get());
        if (firstOnly && !result.empty()) break;
    }
    return result;
}

HTML::Node* DomBridge::querySelectorOne(HTML::Node* root, const std::string& selector) {
    auto r = querySelectorAll(root, selector, true);
    return r.empty() ? nullptr : r[0];
}

// ------------------------------------------------------------
// wrapper 생성/캐싱
// ------------------------------------------------------------
JSObjectPtr DomBridge::wrapNode(HTML::Node* node) {
    if (!node) return nullptr;
    auto it = m_wrappers.find(node);
    if (it != m_wrappers.end()) return it->second;
    auto obj = std::make_shared<JSObject>();
    obj->kind = ObjectKind::DomNode;
    obj->className = node->isElement() ? "Element" : (node->type == HTML::NodeType::Text ? "Text" : "Node");
    obj->prototype = m_elementProto;
    obj->domNode = node;
    m_wrappers[node] = obj;
    return obj;
}

JSObjectPtr DomBridge::makeNodeListArray(const std::vector<HTML::Node*>& nodes) {
    std::vector<Value> vals;
    for (auto* n : nodes) vals.push_back(wrapNodeValue(n));
    return makeArrayObject(vals);
}

JSObjectPtr DomBridge::makeClassListObject(HTML::Node* node) {
    auto obj = makePlainObject();
    auto getClasses = [node]() -> std::vector<std::string> {
        std::vector<std::string> out; std::istringstream iss(node->getAttribute("class")); std::string tok;
        while (iss >> tok) out.push_back(tok);
        return out;
    };
    auto setClasses = [node](const std::vector<std::string>& cls) {
        std::string out; for (size_t i = 0; i < cls.size(); ++i) { if (i) out += " "; out += cls[i]; }
        node->attributes["class"] = out;
    };
    obj->setOwn("add", Value::object(makeNativeFunction("add", [node, getClasses, setClasses](Interpreter&, Value, std::vector<Value>& args) -> Value {
        auto cls = getClasses();
        for (auto& a : args) { std::string s = a.toString(); if (std::find(cls.begin(), cls.end(), s) == cls.end()) cls.push_back(s); }
        setClasses(cls);
        return Value::undef();
    })));
    obj->setOwn("remove", Value::object(makeNativeFunction("remove", [node, getClasses, setClasses](Interpreter&, Value, std::vector<Value>& args) -> Value {
        auto cls = getClasses();
        for (auto& a : args) { std::string s = a.toString(); cls.erase(std::remove(cls.begin(), cls.end(), s), cls.end()); }
        setClasses(cls);
        return Value::undef();
    })));
    obj->setOwn("toggle", Value::object(makeNativeFunction("toggle", [getClasses, setClasses](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::boolean(false);
        std::string s = args[0].toString();
        auto cls = getClasses();
        auto it = std::find(cls.begin(), cls.end(), s);
        bool force = args.size() > 1 ? args[1].toBoolean() : (it == cls.end());
        if (force) { if (it == cls.end()) cls.push_back(s); }
        else { if (it != cls.end()) cls.erase(it); }
        setClasses(cls);
        return Value::boolean(force);
    })));
    obj->setOwn("contains", Value::object(makeNativeFunction("contains", [getClasses](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::boolean(false);
        auto cls = getClasses(); std::string s = args[0].toString();
        return Value::boolean(std::find(cls.begin(), cls.end(), s) != cls.end());
    })));
    return obj;
}

JSObjectPtr DomBridge::makeStyleObject(HTML::Node* node) {
    auto it = m_styleWrappers.find(node);
    if (it != m_styleWrappers.end()) return it->second;

    auto obj = makePlainObject();
    obj->kind = ObjectKind::DomStyle;
    obj->domNode = node;

    static const std::vector<std::pair<std::string, std::string>> props = {
        {"color","color"},{"backgroundColor","background-color"},{"background","background"},
        {"fontSize","font-size"},{"fontFamily","font-family"},{"fontWeight","font-weight"},{"fontStyle","font-style"},
        {"textAlign","text-align"},{"lineHeight","line-height"},
        {"width","width"},{"height","height"},{"minWidth","min-width"},{"maxWidth","max-width"},
        {"margin","margin"},{"marginTop","margin-top"},{"marginRight","margin-right"},{"marginBottom","margin-bottom"},{"marginLeft","margin-left"},
        {"padding","padding"},{"paddingTop","padding-top"},{"paddingRight","padding-right"},{"paddingBottom","padding-bottom"},{"paddingLeft","padding-left"},
        {"border","border"},{"borderWidth","border-width"},{"borderColor","border-color"},{"borderRadius","border-radius"},
        {"display","display"},{"position","position"},
        {"top","top"},{"right","right"},{"bottom","bottom"},{"left","left"},
        {"zIndex","z-index"},{"opacity","opacity"},{"visibility","visibility"},{"overflow","overflow"},
        {"flexDirection","flex-direction"},{"alignItems","align-items"},{"justifyContent","justify-content"},{"flexGrow","flex-grow"},
        {"cursor","cursor"},{"boxShadow","box-shadow"},{"transform","transform"},{"transition","transition"},
    };
    for (auto& kv : props) {
        std::string camel = kv.first, kebab = kv.second;
        obj->getters[camel] = makeNativeFunction("get_" + camel, [node, kebab](Interpreter&, Value, std::vector<Value>&) -> Value {
            auto decls = parseStyleAttr(node->getAttribute("style"));
            for (auto& d : decls) if (d.first == kebab) return Value::str(d.second);
            return Value::str("");
        });
        obj->setters[camel] = makeNativeFunction("set_" + camel, [node, kebab](Interpreter&, Value, std::vector<Value>& args) -> Value {
            std::string val = args.empty() ? "" : args[0].toString();
            auto decls = parseStyleAttr(node->getAttribute("style"));
            bool found = false;
            for (auto& d : decls) if (d.first == kebab) { d.second = val; found = true; break; }
            if (!found) decls.push_back({ kebab, val });
            node->attributes["style"] = serializeStyleAttr(decls);
            return Value::undef();
        });
    }
    obj->setOwn("cssText", Value::str(""));
    m_styleWrappers[node] = obj;
    return obj;
}

// ------------------------------------------------------------
// Element 프로토타입
// ------------------------------------------------------------
void DomBridge::setupElementPrototype() {
    m_elementProto = makePlainObject();

    m_elementProto->getters["tagName"] = makeNativeFunction("get_tagName", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return n ? Value::str(n->tagName) : Value::undef();
    });
    m_elementProto->getters["nodeType"] = makeNativeFunction("get_nodeType", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n) return Value::undef();
        return Value::number(n->type == HTML::NodeType::Element ? 1 : (n->type == HTML::NodeType::Text ? 3 : 8));
    });
    m_elementProto->getters["id"] = makeNativeFunction("get_id", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return Value::str(n ? n->getAttribute("id") : "");
    });
    m_elementProto->setters["id"] = makeNativeFunction("set_id", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n && !args.empty()) n->attributes["id"] = args[0].toString();
        return Value::undef();
    });
    m_elementProto->getters["className"] = makeNativeFunction("get_className", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return Value::str(n ? n->getAttribute("class") : "");
    });
    m_elementProto->setters["className"] = makeNativeFunction("set_className", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n && !args.empty()) n->attributes["class"] = args[0].toString();
        return Value::undef();
    });
    m_elementProto->getters["textContent"] = makeNativeFunction("get_textContent", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        return Value::str(getTextContent(thisVal.obj ? thisVal.obj->domNode : nullptr));
    });
    m_elementProto->setters["textContent"] = makeNativeFunction("set_textContent", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n) setTextContent(n, args.empty() ? "" : args[0].toString());
        return Value::undef();
    });
    m_elementProto->getters["innerHTML"] = makeNativeFunction("get_innerHTML", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        return Value::str(serializeInnerHTML(thisVal.obj ? thisVal.obj->domNode : nullptr));
    });
    m_elementProto->setters["innerHTML"] = makeNativeFunction("set_innerHTML", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n) {
            HTML::HtmlParser parser;
            auto frag = parser.parse(args.empty() ? "" : args[0].toString());
            n->children.clear();
            for (auto& c : frag->children) { c->parent = n; n->children.push_back(std::move(c)); }
        }
        return Value::undef();
    });
    m_elementProto->getters["classList"] = makeNativeFunction("get_classList", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return n ? Value::object(makeClassListObject(n)) : Value::undef();
    });
    m_elementProto->getters["style"] = makeNativeFunction("get_style", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return n ? Value::object(makeStyleObject(n)) : Value::undef();
    });
    m_elementProto->getters["parentNode"] = makeNativeFunction("get_parentNode", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return wrapNodeValue(n ? n->parent : nullptr);
    });
    m_elementProto->getters["parentElement"] = makeNativeFunction("get_parentElement", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        HTML::Node* p = (n && n->parent && n->parent->isElement()) ? n->parent : nullptr;
        return wrapNodeValue(p);
    });
    m_elementProto->getters["children"] = makeNativeFunction("get_children", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        std::vector<HTML::Node*> els;
        if (n) for (auto& c : n->children) if (c->isElement()) els.push_back(c.get());
        return Value::object(makeNodeListArray(els));
    });
    m_elementProto->getters["childNodes"] = makeNativeFunction("get_childNodes", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        std::vector<HTML::Node*> all;
        if (n) for (auto& c : n->children) all.push_back(c.get());
        return Value::object(makeNodeListArray(all));
    });
    m_elementProto->getters["firstChild"] = makeNativeFunction("get_firstChild", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return wrapNodeValue((n && !n->children.empty()) ? n->children.front().get() : nullptr);
    });
    m_elementProto->getters["lastChild"] = makeNativeFunction("get_lastChild", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return wrapNodeValue((n && !n->children.empty()) ? n->children.back().get() : nullptr);
    });
    m_elementProto->getters["nextSibling"] = makeNativeFunction("get_nextSibling", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || !n->parent) return Value::null();
        auto& sibs = n->parent->children;
        for (size_t i = 0; i < sibs.size(); ++i) if (sibs[i].get() == n) return wrapNodeValue(i + 1 < sibs.size() ? sibs[i + 1].get() : nullptr);
        return Value::null();
    });
    m_elementProto->getters["previousSibling"] = makeNativeFunction("get_previousSibling", [this](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || !n->parent) return Value::null();
        auto& sibs = n->parent->children;
        for (size_t i = 0; i < sibs.size(); ++i) if (sibs[i].get() == n) return wrapNodeValue(i > 0 ? sibs[i - 1].get() : nullptr);
        return Value::null();
    });

    m_elementProto->setOwn("getAttribute", Value::object(makeNativeFunction("getAttribute", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || args.empty() || !n->hasAttribute(args[0].toString())) return Value::null();
        return Value::str(n->getAttribute(args[0].toString()));
    })));
    m_elementProto->setOwn("setAttribute", Value::object(makeNativeFunction("setAttribute", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n && args.size() >= 2) n->attributes[args[0].toString()] = args[1].toString();
        return Value::undef();
    })));
    m_elementProto->setOwn("removeAttribute", Value::object(makeNativeFunction("removeAttribute", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n && !args.empty()) n->attributes.erase(args[0].toString());
        return Value::undef();
    })));
    m_elementProto->setOwn("hasAttribute", Value::object(makeNativeFunction("hasAttribute", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        return Value::boolean(n && !args.empty() && n->hasAttribute(args[0].toString()));
    })));
    m_elementProto->setOwn("appendChild", Value::object(makeNativeFunction("appendChild", [this](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* parent = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!parent || args.empty() || !args[0].isObject() || !args[0].obj) return Value::undef();
        HTML::Node* childNode = args[0].obj->domNode;
        if (!childNode) return Value::undef();
        for (size_t i = 0; i < m_detached.size(); ++i) {
            if (m_detached[i].get() == childNode) {
                parent->appendChild(std::move(m_detached[i]));
                m_detached.erase(m_detached.begin() + i);
                return args[0];
            }
        }
        if (childNode->parent) {
            auto& siblings = childNode->parent->children;
            for (size_t i = 0; i < siblings.size(); ++i) {
                if (siblings[i].get() == childNode) {
                    auto moved = std::move(siblings[i]);
                    siblings.erase(siblings.begin() + i);
                    parent->appendChild(std::move(moved));
                    break;
                }
            }
        }
        return args[0];
    })));
    m_elementProto->setOwn("remove", Value::object(makeNativeFunction("remove", [](Interpreter&, Value thisVal, std::vector<Value>&) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (n && n->parent) {
            auto& siblings = n->parent->children;
            for (size_t i = 0; i < siblings.size(); ++i) if (siblings[i].get() == n) { siblings.erase(siblings.begin() + i); break; }
        }
        return Value::undef();
    })));
    m_elementProto->setOwn("removeChild", Value::object(makeNativeFunction("removeChild", [](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || args.empty() || !args[0].isObject() || !args[0].obj) return Value::undef();
        HTML::Node* child = args[0].obj->domNode;
        auto& siblings = n->children;
        for (size_t i = 0; i < siblings.size(); ++i) if (siblings[i].get() == child) { siblings.erase(siblings.begin() + i); break; }
        return args[0];
    })));
    m_elementProto->setOwn("querySelector", Value::object(makeNativeFunction("querySelector", [this](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || args.empty()) return Value::null();
        return wrapNodeValue(querySelectorOne(n, args[0].toString()));
    })));
    m_elementProto->setOwn("querySelectorAll", Value::object(makeNativeFunction("querySelectorAll", [this](Interpreter&, Value thisVal, std::vector<Value>& args) -> Value {
        auto* n = thisVal.obj ? thisVal.obj->domNode : nullptr;
        if (!n || args.empty()) return Value::object(makeArrayObject());
        return Value::object(makeNodeListArray(querySelectorAll(n, args[0].toString(), false)));
    })));
    // 이벤트: 실제 입력/이벤트 루프가 아직 없어 핸들러를 저장만 하는 스텁 (디스패치 없음)
    m_elementProto->setOwn("addEventListener", Value::object(makeNativeFunction("addEventListener", [](Interpreter&, Value, std::vector<Value>&) -> Value {
        return Value::undef();
    })));
    m_elementProto->setOwn("removeEventListener", Value::object(makeNativeFunction("removeEventListener", [](Interpreter&, Value, std::vector<Value>&) -> Value {
        return Value::undef();
    })));
}

// ------------------------------------------------------------
// document 오브젝트
// ------------------------------------------------------------
void DomBridge::setupDocumentObject() {
    m_documentObj = makePlainObject();

    m_documentObj->setOwn("querySelector", Value::object(makeNativeFunction("querySelector", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::null();
        return wrapNodeValue(querySelectorOne(m_doc, args[0].toString()));
    })));
    m_documentObj->setOwn("querySelectorAll", Value::object(makeNativeFunction("querySelectorAll", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::object(makeArrayObject());
        return Value::object(makeNodeListArray(querySelectorAll(m_doc, args[0].toString(), false)));
    })));
    m_documentObj->setOwn("getElementById", Value::object(makeNativeFunction("getElementById", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::null();
        return wrapNodeValue(querySelectorOne(m_doc, "#" + args[0].toString()));
    })));
    m_documentObj->setOwn("getElementsByClassName", Value::object(makeNativeFunction("getElementsByClassName", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::object(makeArrayObject());
        return Value::object(makeNodeListArray(querySelectorAll(m_doc, "." + args[0].toString(), false)));
    })));
    m_documentObj->setOwn("getElementsByTagName", Value::object(makeNativeFunction("getElementsByTagName", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        if (args.empty()) return Value::object(makeArrayObject());
        return Value::object(makeNodeListArray(querySelectorAll(m_doc, args[0].toString(), false)));
    })));
    m_documentObj->setOwn("createElement", Value::object(makeNativeFunction("createElement", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        std::string tag = args.empty() ? "div" : args[0].toString();
        auto node = std::make_unique<HTML::Node>();
        node->type = HTML::NodeType::Element;
        node->tagName = tag;
        HTML::Node* raw = node.get();
        m_detached.push_back(std::move(node));
        return Value::object(wrapNode(raw));
    })));
    m_documentObj->setOwn("createTextNode", Value::object(makeNativeFunction("createTextNode", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        auto node = std::make_unique<HTML::Node>();
        node->type = HTML::NodeType::Text;
        node->textContent = args.empty() ? "" : args[0].toString();
        HTML::Node* raw = node.get();
        m_detached.push_back(std::move(node));
        return Value::object(wrapNode(raw));
    })));
    m_documentObj->getters["body"] = makeNativeFunction("get_body", [this](Interpreter&, Value, std::vector<Value>&) -> Value {
        return wrapNodeValue(m_doc->body);
    });
    m_documentObj->getters["head"] = makeNativeFunction("get_head", [this](Interpreter&, Value, std::vector<Value>&) -> Value {
        return wrapNodeValue(m_doc->head);
    });
    m_documentObj->getters["documentElement"] = makeNativeFunction("get_documentElement", [this](Interpreter&, Value, std::vector<Value>&) -> Value {
        for (auto& c : m_doc->children) if (c->isElement() && c->tagName == "html") return wrapNodeValue(c.get());
        return Value::null();
    });
    m_documentObj->getters["title"] = makeNativeFunction("get_title", [this](Interpreter&, Value, std::vector<Value>&) -> Value {
        auto* titleEl = querySelectorOne(m_doc, "title");
        return Value::str(titleEl ? getTextContent(titleEl) : "");
    });
    m_documentObj->setters["title"] = makeNativeFunction("set_title", [this](Interpreter&, Value, std::vector<Value>& args) -> Value {
        auto* titleEl = querySelectorOne(m_doc, "title");
        if (titleEl) setTextContent(titleEl, args.empty() ? "" : args[0].toString());
        return Value::undef();
    });
}

// ------------------------------------------------------------
// 설치
// ------------------------------------------------------------
void DomBridge::install() {
    setupElementPrototype();
    setupDocumentObject();
    m_interp.globalEnv()->declare("document", Value::object(m_documentObj));
    // window === globalThis (워커가 아닌 일반 브라우저 컨텍스트와 동일하게 단순화)
    m_interp.globalEnv()->declare("window", Value::object(m_interp.globalObject()));
    m_interp.globalObject()->setOwn("document", Value::object(m_documentObj));
}

} // namespace Quarix::JS
