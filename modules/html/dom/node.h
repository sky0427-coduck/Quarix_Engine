#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>

// ============================================================
// Quarix HTML Module - DOM Node v2
// HTML5 Living Standard 기반
// ============================================================

namespace Quarix::HTML {

    enum class NodeType {
        Document,
        Element,
        Text,
        Comment,
        Doctype,
        RawText
    };

    class Node {
    public:
        NodeType    type;
        std::string tagName;
        std::string textContent;
        std::unordered_map<std::string, std::string> attributes;

        Node*  parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;

        bool isElement()  const { return type == NodeType::Element; }
        bool isText()     const { return type == NodeType::Text; }
        bool isRawText()  const { return type == NodeType::RawText; }
        bool isComment()  const { return type == NodeType::Comment; }

        std::string getAttribute(const std::string& name) const {
            auto it = attributes.find(name);
            return it != attributes.end() ? it->second : "";
        }

        bool hasAttribute(const std::string& name) const {
            return attributes.count(name) > 0;
        }

        Node* firstElementChild() const {
            for (auto& c : children)
                if (c->isElement()) return c.get();
            return nullptr;
        }

        Node* querySelector(const std::string& tag) const {
            for (auto& c : children) {
                if (c->isElement() && c->tagName == tag)
                    return c.get();
                auto* found = c->querySelector(tag);
                if (found) return found;
            }
            return nullptr;
        }

        Node* appendChild(std::unique_ptr<Node> child) {
            child->parent = this;
            children.push_back(std::move(child));
            return children.back().get();
        }

        void dump(int indent = 0) const;
    };

    class Document : public Node {
    public:
        Document() {
            type    = NodeType::Document;
            tagName = "#document";
        }

        Node* head = nullptr;
        Node* body = nullptr;

        std::vector<std::string> getScripts() const;
        std::vector<std::string> getStyles() const;

    private:
        void collectRaw(const Node* node, const std::string& parentTag,
                        std::vector<std::string>& out) const;
    };

} // namespace Quarix::HTML
