#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <variant>
#include <cstdint>

namespace Quarix::CSS {

    enum class CssValueKind {
        Keyword, Length, Color, String, Url, Number, Function, List, Raw
    };

    struct CssValue {
        CssValueKind kind = CssValueKind::Raw;
        std::string  raw;
        double       number = 0.0;
        std::string  unit;

        struct Color { uint8_t r=0, g=0, b=0; float a=1.0f; };
        Color color;

        std::vector<CssValue> list;
        bool isCommaList = false;

        std::string  funcName;
        std::vector<CssValue> funcArgs;

        static CssValue keyword(const std::string& kw) {
            CssValue v; v.kind=CssValueKind::Keyword; v.raw=kw; return v;
        }
        static CssValue length(double n, const std::string& u) {
            CssValue v; v.kind=CssValueKind::Length; v.number=n; v.unit=u; v.raw=std::to_string(n)+u; return v;
        }
        static CssValue numberValue(double n) {
            CssValue v; v.kind=CssValueKind::Number; v.number=n; v.raw=std::to_string(n); return v;
        }
    };

    struct CssDeclaration {
        std::string property;
        CssValue    value;
        bool        important = false;
    };

    enum class SelectorKind {
        Universal, Type, Class, Id, Attribute,
        PseudoClass, PseudoElement, Nesting,
        Descendant, Child, Adjacent, Sibling,
        Compound, List
    };

    struct Selector {
        SelectorKind kind = SelectorKind::Type;
        std::string  value;
        std::string  attrName;
        std::string  attrOp;
        std::string  attrValue;
        bool         attrCaseInsensitive = false;
        std::string  pseudoArg;
        std::vector<Selector> parts;

        struct Specificity {
            int id=0, cls=0, tag=0;
            bool operator<(const Specificity& o) const {
                if (id!=o.id) return id<o.id;
                if (cls!=o.cls) return cls<o.cls;
                return tag<o.tag;
            }
        };
        Specificity specificity() const;
        std::string toString() const;
    };

    struct CssRule {
        enum class Kind {
            Style, AtMedia, AtKeyframes, AtImport, AtSupports,
            AtFont, AtContainer, AtLayer, AtPage, AtCharset,
            AtFontFace, AtProperty, Unknown
        };
        Kind kind = Kind::Style;

        std::vector<Selector>       selectors;
        std::vector<CssDeclaration> declarations;
        std::string                 atCondition;
        std::string                 atName;
        std::vector<CssRule>        children;
        std::string                 importUrl;
        std::string                 keyframesName;
        std::vector<std::string>    layerNames;
    };

    struct StyleSheet {
        std::string          href;
        std::vector<CssRule> rules;
    };

    void dumpStyleSheet(const StyleSheet& sheet);
    void dumpRule(const CssRule& rule, int indent = 0);

} // namespace Quarix::CSS
