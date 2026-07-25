#pragma once
#include "../css/cascade/css_cascade.h"
#include "../html/dom/node.h"
#include <memory>
#include <vector>
#include <string>

namespace Quarix::Layout {

using ComputedStyle = CSS::ComputedStyle;
using StyleMap      = CSS::CascadeEngine::StyleMap;

struct LayoutBox {
    float x=0,y=0,width=0,height=0;
    float contentX=0,contentY=0,contentWidth=0,contentHeight=0;

    float paddingBoxX()      const { return x + style.borderWidth[3]; }
    float paddingBoxY()      const { return y + style.borderWidth[0]; }
    float paddingBoxWidth()  const { return width  - style.borderWidth[1] - style.borderWidth[3]; }
    float paddingBoxHeight() const { return height - style.borderWidth[0] - style.borderWidth[2]; }

    const HTML::Node* node = nullptr;
    ComputedStyle     style;
    std::string       text;
    bool isTextNode       = false;
    bool isAnonymousBlock = false;

    std::vector<std::unique_ptr<LayoutBox>> children;
    void dump(int indent = 0) const;
};

class LayoutEngine {
public:
    explicit LayoutEngine(float vw=1280.f, float vh=720.f): m_vpW(vw), m_vpH(vh) {}
    std::unique_ptr<LayoutBox> build(const HTML::Document* doc, const StyleMap& styleMap);
    void setViewport(float w, float h) { m_vpW=w; m_vpH=h; }

private:
    float m_vpW, m_vpH, m_rootFontPx=16.f;
    std::unique_ptr<LayoutBox> createBox(const HTML::Node* node, const StyleMap& sm, const ComputedStyle* ps);
    float layoutBlock(LayoutBox* box, float availW, float availH, const StyleMap& sm);
    float layoutFlex(LayoutBox* box, float availW, float availH, const StyleMap& sm);
    float layoutInline(LayoutBox* box, float availW, const StyleMap& sm);

    struct BoxMetrics {
        float marginTop,marginRight,marginBottom,marginLeft;
        float paddingTop,paddingRight,paddingBottom,paddingLeft;
        float borderTop,borderRight,borderBottom,borderLeft;
        float totalHorizontal() const { return marginLeft+marginRight+paddingLeft+paddingRight+borderLeft+borderRight; }
        float totalVertical()   const { return marginTop+marginBottom+paddingTop+paddingBottom+borderTop+borderBottom; }
    };
    BoxMetrics resolveMetrics(const ComputedStyle& s, float pw, float ph, float fp) const;
    float resolveLen(const CSS::LengthValue& lv, float parentPx, float fontPx, bool h=true) const;
    float estimateTextWidth(const std::string& t, float fs, bool bold=false) const;
    static std::vector<std::string> splitWords(const std::string& t);
};

} // namespace Quarix::Layout
