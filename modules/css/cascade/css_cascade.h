#pragma once
#include "../parser/css_om.h"
#include "../../html/dom/node.h"
#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <unordered_map>

namespace Quarix::CSS {

struct LengthValue {
    enum class Unit { Px, Em, Rem, Percent, Vh, Vw, Auto, None } unit = Unit::Px;
    float value = 0.0f;

    bool isAuto()    const { return unit == Unit::Auto; }
    bool isNone()    const { return unit == Unit::None; }
    bool isAbsolute()const { return unit == Unit::Px; }

    float resolve(float parentPx=0.f, float fontPx=16.f, float rootFontPx=16.f, float vpW=1920.f, float vpH=1080.f) const {
        switch (unit) {
        case Unit::Px:      return value;
        case Unit::Em:      return value * fontPx;
        case Unit::Rem:     return value * rootFontPx;
        case Unit::Percent: return value / 100.f * parentPx;
        case Unit::Vh:      return value / 100.f * vpH;
        case Unit::Vw:      return value / 100.f * vpW;
        default:            return 0.f;
        }
    }
    static LengthValue px(float v)  { return {Unit::Px,v}; }
    static LengthValue em(float v)  { return {Unit::Em,v}; }
    static LengthValue pct(float v) { return {Unit::Percent,v}; }
    static LengthValue auto_()      { return {Unit::Auto,0}; }
    static LengthValue none_()      { return {Unit::None,0}; }
    static LengthValue zero()       { return {Unit::Px,0}; }
};

struct ComputedStyle {
    CssValue::Color color           = {0x00,0x00,0x00,1.0f};
    CssValue::Color backgroundColor = {0x00,0x00,0x00,0.0f};
    CssValue::Color borderColor     = {0x00,0x00,0x00,1.0f};
    bool            hasBackground   = false;

    float       fontSize   = 16.0f;
    std::string fontFamily = "sans-serif";
    bool        fontBold   = false;
    bool        fontItalic = false;
    enum class TextAlign { Left, Center, Right, Justify } textAlign = TextAlign::Left;
    float       lineHeight = 1.4f;

    LengthValue width     = LengthValue::auto_();
    LengthValue height    = LengthValue::auto_();
    LengthValue minWidth  = LengthValue::zero();
    LengthValue maxWidth  = LengthValue::none_();

    std::array<LengthValue,4> margin  = {LengthValue::zero(),LengthValue::zero(),LengthValue::zero(),LengthValue::zero()};
    std::array<LengthValue,4> padding = {LengthValue::zero(),LengthValue::zero(),LengthValue::zero(),LengthValue::zero()};
    std::array<float,4>       borderWidth = {0,0,0,0};

    enum class Display { Block,Inline,InlineBlock,None,Flex,Grid,ListItem,Table,TableRow,TableCell } display = Display::Block;
    enum class Position { Static,Relative,Absolute,Fixed,Sticky } position = Position::Static;
    LengthValue top=LengthValue::auto_(), right=LengthValue::auto_(),
                bottom=LengthValue::auto_(), left=LengthValue::auto_();
    int   zIndex  = 0;
    float opacity = 1.0f;

    enum class FlexDirection { Row, Column } flexDirection = FlexDirection::Row;
    enum class AlignItems { Stretch, FlexStart, FlexEnd, Center } alignItems = AlignItems::Stretch;
    enum class JustifyContent { FlexStart, FlexEnd, Center, SpaceBetween, SpaceAround } justifyContent = JustifyContent::FlexStart;
    float flexGrow = 0.f;

    bool visibility = true;
    enum class Overflow { Visible, Hidden, Scroll, Auto } overflow = Overflow::Visible;
    bool inheritColor = true, inheritFontSize = true;
};

ComputedStyle uaDefaultStyle(const std::string& tagName);

class CascadeEngine {
public:
    CascadeEngine(float rootFontSize=16.f, float viewportW=1280.f, float viewportH=720.f)
        : m_rootFont(rootFontSize), m_vpW(viewportW), m_vpH(viewportH) {}

    ComputedStyle compute(const HTML::Node* node, const std::vector<StyleSheet>& sheets,
                          const ComputedStyle* parent = nullptr);

    using StyleMap = std::unordered_map<const HTML::Node*, ComputedStyle>;
    StyleMap buildStyleMap(const HTML::Document* doc, const std::vector<StyleSheet>& sheets);

    // querySelector 등 DOM 브릿지에서도 재사용하는 셀렉터 매칭
    bool matchesSelector(const Selector& sel, const HTML::Node* node) const;

private:
    float m_rootFont, m_vpW, m_vpH;

    bool matchesCompound(const std::vector<Selector>& parts, const HTML::Node* node) const;

    LengthValue parseLength(const CssValue& v) const;
    LengthValue parseLengthOrAuto(const CssValue& v) const;
    CssValue::Color resolveColor(const CssValue& v) const;

    void applyDeclaration(const CssDeclaration& decl, ComputedStyle& style, float parentFontSize) const;
    void applyMarginShorthand(const CssValue& v, std::array<LengthValue,4>& out) const;
    void applyPaddingShorthand(const CssValue& v, std::array<LengthValue,4>& out) const;
    void applyBorderShorthand(const CssValue& v, ComputedStyle& style) const;

    struct MatchedRule {
        const CssDeclaration* decl;
        Selector::Specificity specificity;
        bool important=false; int order=0;
    };
    void collectMatchingRules(const HTML::Node* node, const std::vector<StyleSheet>& sheets,
                               std::vector<MatchedRule>& out) const;
    void walkRule(const CssRule& rule, const HTML::Node* node, int& order,
                  std::vector<MatchedRule>& out) const;
    void inherit(ComputedStyle& style, const ComputedStyle& parent) const;
};

} // namespace Quarix::CSS
