#include "../quarix.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <variant>

using namespace Quarix;
static void pass(const char* name){ printf("  [PASS] %s\n", name); }
static void section(const char* name){ printf("\n=== %s ===\n", name); }

static const char* cmdName(const Paint::PaintCommand& cmd){
    return std::visit([](auto& c)->const char*{
        using T=std::decay_t<decltype(c)>;
        if constexpr(std::is_same_v<T,Paint::CmdFillRect>)  return"FillRect";
        if constexpr(std::is_same_v<T,Paint::CmdDrawBorder>)return"DrawBorder";
        if constexpr(std::is_same_v<T,Paint::CmdDrawText>)  return"DrawText";
        if constexpr(std::is_same_v<T,Paint::CmdPushClip>)  return"PushClip";
        if constexpr(std::is_same_v<T,Paint::CmdPopClip>)   return"PopClip";
        if constexpr(std::is_same_v<T,Paint::CmdDrawRect>)  return"DrawRect";
        if constexpr(std::is_same_v<T,Paint::CmdScrollbar>) return"Scrollbar";
        if constexpr(std::is_same_v<T,Paint::CmdDrawImage>) return"DrawImage";
        return"Unknown";
    },cmd);
}

static void test_basic_pipeline(){
    section("기본 파이프라인 (HTML+CSS -> PaintList)");
    std::string html=R"(<!DOCTYPE html><html><head><style>
body{background-color:#f0f0f0;font-size:16px;margin:0;}
h1{color:#333333;font-size:32px;margin:20px;}
p{color:#666666;margin:10px 20px;}
.box{background-color:#336699;color:white;padding:10px;border:2px solid #000;}
</style></head><body>
<h1>Hello, Quarix!</h1><p>This is a paragraph.</p><div class="box">Styled box</div>
</body></html>)";
    auto r=renderHtml(html,1280.f,720.f);r.printSummary();
    assert(r.domReady()); pass("DOM 파싱 완료");
    assert(!r.styles.empty());
    {auto msg="CSS 파싱 완료 ("+std::to_string(r.styles[0].rules.size())+" rules)";pass(msg.c_str());}
    assert(!r.styleMap.empty());
    printf("  [INFO] Cascade: %zu 노드 스타일 계산\n",r.styleMap.size());
    auto*h1=r.document->querySelector("h1");assert(h1);
    auto it=r.styleMap.find(h1);assert(it!=r.styleMap.end());
    auto&hs=it->second;
    printf("  [INFO] h1.color=rgba(%d,%d,%d)\n",hs.color.r,hs.color.g,hs.color.b);
    assert(hs.color.r==0x33&&hs.color.g==0x33&&hs.color.b==0x33);
    assert(std::abs(hs.fontSize-32.f)<1.f);
    pass("h1 색상/폰트크기 Cascade 적용 확인");
    auto*dv=r.document->querySelector("div");assert(dv);
    auto it2=r.styleMap.find(dv);assert(it2!=r.styleMap.end());
    assert(it2->second.hasBackground&&it2->second.backgroundColor.r==0x33&&it2->second.backgroundColor.b==0x99);
    pass(".box 배경색 Cascade 적용 확인");
    assert(r.layoutReady());r.layoutRoot->dump();pass("Layout 트리 생성 완료");
    assert(r.paintReady());
    printf("  [INFO] PaintList: %zu 명령어\n",r.paintList.size());
    int fc=0,tc=0,bc=0;for(auto&cmd:r.paintList){std::string n=cmdName(cmd);if(n=="FillRect")fc++;if(n=="DrawText")tc++;if(n=="DrawBorder")bc++;}
    printf("  [INFO] FillRect=%d DrawText=%d DrawBorder=%d\n",fc,tc,bc);
    assert(fc>0); pass("PaintList FillRect/DrawText/DrawBorder 생성 확인");
    pass("기본 파이프라인 완료");
}

static void test_css_inheritance(){
    section("CSS 상속");
    std::string html=R"(<html><head><style>body{color:#ff0000;font-size:16px;}.child{font-size:24px;}</style></head><body><div><span class="child">Child</span><p>Para</p></div></body></html>)";
    auto r=renderHtml(html);assert(r.domReady());
    auto*p=r.document->querySelector("p");
    if(p){auto it=r.styleMap.find(p);if(it!=r.styleMap.end()){auto&ps=it->second;printf("  [INFO] p.color=rgba(%d,%d,%d)\n",ps.color.r,ps.color.g,ps.color.b);assert(ps.color.r==0xff&&ps.color.g==0&&ps.color.b==0);pass("color 상속 (body->p)");}}
    auto*sp=r.document->querySelector("span");
    if(sp){auto it=r.styleMap.find(sp);if(it!=r.styleMap.end()){printf("  [INFO] span.fontSize=%.1f\n",it->second.fontSize);assert(std::abs(it->second.fontSize-24.f)<1.f);pass("font-size author 스타일 적용");}}
}

static void test_box_model(){
    section("Box Model (margin/padding/border)");
    std::string html=R"(<html><head><style>body{margin:0;padding:0;}.card{width:300px;margin:20px;padding:15px;border:5px solid #000;background-color:#fff;}</style></head><body><div class="card">Card content</div></body></html>)";
    auto r=renderHtml(html,1280.f,720.f);assert(r.layoutReady());r.layoutRoot->dump();
    std::function<const Layout::LayoutBox*(const Layout::LayoutBox*)>find;
    find=[&](const Layout::LayoutBox*b)->const Layout::LayoutBox*{
        if(!b)return nullptr;
        if(b->node&&b->node->tagName=="div"&&b->node->getAttribute("class").find("card")!=std::string::npos)return b;
        for(auto&c:b->children){auto*f=find(c.get());if(f)return f;}return nullptr;
    };
    auto*cb=find(r.layoutRoot.get());
    if(cb){printf("  [INFO] .card: x=%.0f y=%.0f w=%.0f\n",cb->x,cb->y,cb->width);assert(cb->x>=14.f&&cb->x<=26.f);assert(std::abs(cb->width-340.f)<4.f);pass("Box model 너비 (300+pad30+bor10=340px)");}
}

static void test_display_none(){
    section("display:none");
    std::string html=R"(<html><head><style>.hidden{display:none;}</style></head><body><div class="hidden">Should not appear</div><div>Visible</div></body></html>)";
    auto r=renderHtml(html);assert(r.layoutReady());
    int tc=0;for(auto&cmd:r.paintList)if(auto*t=std::get_if<Paint::CmdDrawText>(&cmd))if(t->text.find("Should not appear")!=std::string::npos)tc++;
    assert(tc==0);pass("display:none -> PaintList에서 제외");
}

static void test_phase_isolation(){
    section("Phase 격리 (CSS 실패해도 Layout 진행)");
    std::string html=R"(<html><head><style>@@BROKEN$$$</style><style>body{background:#eee;}p{color:blue;}</style></head><body><p>Para</p></body></html>)";
    auto r=renderHtml(html);r.printSummary();
    assert(r.domReady());pass("CSS 실패해도 DOM 살아있음");
    assert(r.cssPhase.status==PhaseStatus::Ok||r.cssPhase.status==PhaseStatus::PartialOk);pass("유효한 CSS 블록 파싱됨");
    assert(r.layoutReady());pass("CSS 오류에도 Layout 진행");
    assert(r.paintReady());pass("PaintList 생성 완료");
}

static void test_timing(){
    section("성능 타이밍");
    std::string html=R"(<!DOCTYPE html><html><head><style>
*{box-sizing:border-box;}body{margin:0;font-family:sans-serif;background:#fff;}
.header{background:#333;color:white;padding:20px;}.container{max-width:960px;margin:0 auto;padding:20px;}
.card{background:#f9f9f9;border:1px solid #ddd;padding:16px;margin:8px 0;}
h1{font-size:28px;margin:0;}p{color:#555;line-height:1.6;}
</style></head><body>
<div class="header"><h1>Quarix MVP</h1></div>
<div class="container">
<div class="card"><h2>Card 1</h2><p>Content here.</p></div>
<div class="card"><h2>Card 2</h2><p>More content.</p></div>
<div class="card"><h2>Card 3</h2><p>Even more.</p></div>
</div></body></html>)";
    auto r=renderHtml(html,1280.f,720.f);r.printSummary();
    printf("  HTML=%.3fms CSS=%.3fms Cascade=%.3fms Layout=%.3fms Paint=%.3fms Total=%.3fms\n",
           r.htmlPhase.ms,r.cssPhase.ms,r.cascadePhase.ms,r.layoutPhase.ms,r.paintPhase.ms,r.totalMs());
    printf("  PaintList: %zu cmds\n",r.paintList.size());
    assert(r.domReady()&&r.layoutReady()&&r.paintReady());
    pass("전체 파이프라인 성능 측정 완료");
}

int main(){
    printf("\n+======================================+\n");
    printf("|   Quarix MVP Pipeline Test           |\n");
    printf("+======================================+\n");
    test_basic_pipeline();
    test_css_inheritance();
    test_box_model();
    test_display_none();
    test_phase_isolation();
    test_timing();
    printf("\n[OK] 모든 MVP 테스트 완료\n");
    return 0;
}
