#include "paint_list.h"
#include <algorithm>
#include <cmath>

namespace Quarix::Paint {

PaintList Painter::paint(const Layout::LayoutBox& root) {
    m_list.clear();
    paintBox(root);
    return std::move(m_list);
}

void Painter::paintBox(const Layout::LayoutBox& box) {
    using Display = CSS::ComputedStyle::Display;
    if (!box.style.visibility) return;
    if (box.style.display == Display::None) return;
    if (box.style.opacity <= 0.f) return;
    bool clipped = (box.style.overflow == CSS::ComputedStyle::Overflow::Hidden);
    if (clipped) m_list.push_back(CmdPushClip{box.x, box.y, box.width, box.height});
    paintBackground(box);
    paintBorder(box);
    paintContent(box);
    paintChildren(box);
    if (clipped) m_list.push_back(CmdPopClip{});
}

void Painter::paintBackground(const Layout::LayoutBox& box) {
    const auto& s = box.style;
    bool hasBg = s.hasBackground && s.backgroundColor.a > 0.f;
    bool isBodyOrHtml = box.node && (box.node->tagName=="body"||box.node->tagName=="html");
    if (isBodyOrHtml && !hasBg) {
        m_list.push_back(CmdFillRect{0,0,box.width>0?box.width:1280.f,box.height>0?box.height:720.f,defaultBackground});
        return;
    }
    if (hasBg) m_list.push_back(CmdFillRect{box.x,box.y,box.width,box.height,s.backgroundColor});
}

void Painter::paintBorder(const Layout::LayoutBox& box) {
    const auto& s = box.style;
    if (s.borderWidth[0]<=0&&s.borderWidth[1]<=0&&s.borderWidth[2]<=0&&s.borderWidth[3]<=0) return;
    if (s.borderColor.a <= 0.f) return;
    m_list.push_back(CmdDrawBorder{box.x,box.y,box.width,box.height,
        s.borderWidth[0],s.borderWidth[1],s.borderWidth[2],s.borderWidth[3],s.borderColor});
}

void Painter::paintContent(const Layout::LayoutBox& box) {
    if (box.node && box.node->tagName=="img") {
        std::string src=box.node->getAttribute("src"),alt=box.node->getAttribute("alt");
        if (!src.empty()) m_list.push_back(CmdDrawImage{box.x,box.y,box.width,box.height,src,alt});
        else if (!alt.empty()) m_list.push_back(CmdDrawText{box.contentX,box.contentY,box.contentWidth,box.style.fontSize,alt,box.style.fontFamily,false,false,box.style.color});
        return;
    }
    if (box.isTextNode) paintText(box);
    if (box.node && box.node->tagName=="hr")
        m_list.push_back(CmdDrawRect{box.x,box.y+box.height*0.5f,box.width,1.f,1.f,box.style.borderColor});
}

void Painter::paintText(const Layout::LayoutBox& box) {
    if (box.text.empty()) return;
    bool allSp=true;for(char c:box.text)if(c!=' '&&c!='\t'&&c!='\n'&&c!='\r'){allSp=false;break;}
    if (allSp) return;
    auto ta=box.style.textAlign;
    m_list.push_back(CmdDrawText{
        box.x,box.y,box.width,box.style.fontSize,
        box.text,box.style.fontFamily,
        box.style.fontBold,box.style.fontItalic,box.style.color,
        ta==CSS::ComputedStyle::TextAlign::Center?CmdDrawText::Align::Center:
        ta==CSS::ComputedStyle::TextAlign::Right ?CmdDrawText::Align::Right :
                                                   CmdDrawText::Align::Left
    });
}

void Painter::paintChildren(const Layout::LayoutBox& box) {
    for (auto& child : box.children) if (child) paintBox(*child);
}

} // namespace Quarix::Paint
