#pragma once
#include "../css/cascade/css_cascade.h"
#include "../layout/layout_engine.h"
#include <variant>
#include <vector>
#include <string>
#include <cstdint>

// ============================================================
// Quarix Paint Module - PaintList
//
// LayoutBox 트리 → PaintCommand 목록
// Exortus GDI+ Renderer가 이 명령어 목록을 순서대로 실행합니다.
//
// 사용법 (Exortus에서):
//   auto paintList = Quarix::Paint::Painter().paint(*layoutRoot);
//   for (auto& cmd : paintList) {
//       std::visit([&](auto& c){ gdiRenderer.draw(c, hdc); }, cmd);
//   }
// ============================================================

namespace Quarix::Paint {

using Color = CSS::CssValue::Color;

struct CmdFillRect   { float x,y,w,h; Color color; };
struct CmdDrawBorder { float x,y,w,h,top,right,bottom,left; Color color; };
struct CmdDrawText   {
    float x,y,maxWidth,fontSize;
    std::string text,fontFamily;
    bool bold=false,italic=false;
    Color color;
    enum class Align{Left,Center,Right}align=Align::Left;
};
struct CmdPushClip   { float x,y,w,h; };
struct CmdPopClip    {};
struct CmdDrawRect   { float x,y,w,h,lineW; Color color; };
struct CmdScrollbar  { float x,y,w,h; bool horizontal; };
struct CmdDrawImage  { float x,y,w,h; std::string src,alt; };

using PaintCommand = std::variant<
    CmdFillRect, CmdDrawBorder, CmdDrawText,
    CmdPushClip, CmdPopClip, CmdDrawRect,
    CmdScrollbar, CmdDrawImage
>;
using PaintList = std::vector<PaintCommand>;

class Painter {
public:
    Color defaultBackground = {0xFF,0xFF,0xFF,1.0f};
    PaintList paint(const Layout::LayoutBox& root);

private:
    PaintList m_list;
    void paintBox(const Layout::LayoutBox& box);
    void paintBackground(const Layout::LayoutBox& box);
    void paintBorder(const Layout::LayoutBox& box);
    void paintContent(const Layout::LayoutBox& box);
    void paintText(const Layout::LayoutBox& box);
    void paintChildren(const Layout::LayoutBox& box);
};

} // namespace Quarix::Paint
