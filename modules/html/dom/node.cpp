#include "node.h"
#include <iostream>

namespace Quarix::HTML {

    void Node::dump(int indent) const {
        std::string pad(indent * 2, ' ');
        switch (type) {
        case NodeType::Text:
            if (!textContent.empty())
                std::cout << pad << "[TEXT] \"" << textContent << "\"\n";
            break;
        case NodeType::Comment:
            std::cout << pad << "[COMMENT] " << textContent << "\n";
            break;
        case NodeType::RawText:
            std::cout << pad << "[RAW:" << tagName << "] "
                      << textContent.substr(0, 60)
                      << (textContent.size() > 60 ? "..." : "") << "\n";
            break;
        case NodeType::Doctype:
            std::cout << pad << "<!DOCTYPE html>\n";
            break;
        default:
            std::cout << pad << "<" << tagName;
            for (auto& [k, v] : attributes)
                std::cout << " " << k << "=\"" << v << "\"";
            if (children.empty()) {
                std::cout << " />\n";
            } else {
                std::cout << ">\n";
                for (auto& c : children) c->dump(indent + 1);
                std::cout << pad << "</" << tagName << ">\n";
            }
            break;
        }
    }

    void Document::collectRaw(const Node* node, const std::string& parentTag,
                              std::vector<std::string>& out) const {
        for (auto& c : node->children) {
            if (c->type == NodeType::RawText && c->tagName == parentTag)
                out.push_back(c->textContent);
            collectRaw(c.get(), parentTag, out);
        }
    }

    std::vector<std::string> Document::getScripts() const {
        std::vector<std::string> out;
        collectRaw(this, "script", out);
        return out;
    }

    std::vector<std::string> Document::getStyles() const {
        std::vector<std::string> out;
        collectRaw(this, "style", out);
        return out;
    }

} // namespace Quarix::HTML
