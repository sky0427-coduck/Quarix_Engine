#pragma once
#include "../tokenizer/css_tokenizer.h"
#include "css_om.h"
#include <vector>
#include <string>

// ============================================================
// Quarix CSS Module - Parser
// CSS Syntax Level 3 + CSS Nesting Module (2023~2026)
// @media/@supports/@container/@layer/@keyframes/@font-face/@property
// hex/#RGB/#RRGGBB/#RGBA/#RRGGBBAA, rgb/rgba/hsl/hsla/oklch/oklab
// calc()/var()/env()/clamp()/min()/max(), !important, 커스텀 프로퍼티
// ============================================================

namespace Quarix::CSS {

    class CssParser {
    public:
        StyleSheet parse(const std::string& css);
        std::vector<CssDeclaration> parseInlineDeclarations(const std::string& css);

    private:
        std::vector<CssToken> m_tokens;
        size_t m_pos = 0;

        const CssToken& cur() const;
        const CssToken& peekTok(size_t offset = 0) const;
        bool isEnd() const;
        const CssToken& advanceTok();
        bool check(CssTokenKind kind) const;
        void skipWs();

        void    parseRuleList(std::vector<CssRule>& out, bool topLevel);
        CssRule parseAtRule();
        CssRule parseQualifiedRuleFromPrelude(const std::vector<CssToken>& preludeTokens);
        void    parseBlockContents(CssRule& rule);

        std::vector<Selector> parseSelectorListFromTokens(const std::vector<CssToken>& toks);
        Selector parseComplexSelector(const std::vector<CssToken>& toks, size_t& pos, size_t end);
        Selector parseCompoundSelector(const std::vector<CssToken>& toks, size_t& pos, size_t end);
        bool     parseSimpleSelectorInto(const std::vector<CssToken>& toks, size_t& pos, size_t end,
                                          std::vector<Selector>& out);

        bool     parseDeclarationFromRange(const std::vector<CssToken>& toks, size_t start, size_t end,
                                            CssDeclaration& outDecl);
        CssValue parseValueFromTokens(const std::vector<CssToken>& toks, size_t start, size_t end);
        CssValue parseComponentValue(const std::vector<CssToken>& toks, size_t& pos, size_t end);
        CssValue parseFunctionValue(const std::vector<CssToken>& toks, size_t& pos, size_t end,
                                     const std::string& funcName);
        CssValue::Color parseHashColor(const std::string& hex) const;
        bool tryNamedColor(const std::string& ident, CssValue::Color& outColor) const;
        std::string stringifyRange(const std::vector<CssToken>& toks, size_t start, size_t end) const;
    };

} // namespace Quarix::CSS
