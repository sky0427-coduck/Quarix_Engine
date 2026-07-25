#pragma once
#include "../../core/module.h"
#include "./parser/css_parser.h"
#include "./parser/css_om.h"
#include <string>
#include <vector>

namespace Quarix::CSS {

    class CssModule : public IModule {
    public:
        const char* name()    const override { return "CSS"; }
        const char* version() const override { return "0.1.0"; }
        bool init() override { m_active = true; return true; }
        void shutdown() override { m_active = false; }

        StyleSheet parse(const std::string& css) {
            CssParser parser; return parser.parse(css);
        }
        std::vector<CssDeclaration> parseInline(const std::string& css) {
            CssParser parser; return parser.parseInlineDeclarations(css);
        }
    };

} // namespace Quarix::CSS
