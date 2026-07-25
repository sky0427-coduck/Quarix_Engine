#pragma once
#include "../../core/module.h"
#include "./parser/html_parser.h"
#include <memory>
#include <string>

namespace Quarix::HTML {

    class HtmlModule : public IModule {
    public:
        const char* name()    const override { return "HTML"; }
        const char* version() const override { return "0.2.0"; }

        bool init() override { m_active = true; return true; }
        void shutdown() override { m_active = false; }

        std::unique_ptr<Document> parse(const std::string& html) {
            HtmlParser parser;
            return parser.parse(html);
        }

    private:
        HtmlParser m_parser;
    };

} // namespace Quarix::HTML
