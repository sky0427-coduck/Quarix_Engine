#pragma once
#include <string>
#include <vector>
#include <functional>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <stdexcept>
#include <memory>
#include <unordered_map>

#include "core/engine.h"
#include "modules/html/html_module.h"
#include "modules/css/css_module.h"
#include "modules/css/cascade/css_cascade.h"
#include "modules/js/js_module.h"
#include "modules/js/runtime/js_interpreter.h"
#include "modules/js/runtime/dom_bridge.h"
#include "modules/layout/layout_engine.h"
#include "modules/paint/paint_list.h"

static inline double quarixNowMs() {
    using namespace std::chrono;
    return duration<double,std::milli>(steady_clock::now().time_since_epoch()).count();
}

// ============================================================
// Quarix Engine - 통합 진입점 (MVP)
//
// 렌더링 파이프라인 (6단계):
//   Phase 1  HTML Parse    → DOM
//   Phase 2  CSS Parse     → CSSOM
//   Phase 3  CSS Cascade   → ComputedStyle (노드별 확정 스타일)
//   Phase 4  Layout        → LayoutBox 트리 (x/y/w/h)
//   Phase 5  Paint         → PaintList (GDI+ 명령어 목록)
//   Phase 6  JS Parse      → AST (DOM 완성 후)
//
// Exortus 연동:
//   auto page = Quarix::renderHtml(html, viewW, viewH);
//   gdiRenderer.executePaintList(page.paintList, hdc);
// ============================================================

namespace Quarix {

enum class PhaseStatus { Ok, PartialOk, Failed, Skipped };

struct PhaseResult {
    PhaseStatus              status = PhaseStatus::Ok;
    double                   ms     = 0.0;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

struct PageResult {
    std::unique_ptr<HTML::Document>    document;
    PhaseResult                        htmlPhase;
    std::vector<CSS::StyleSheet>       styles;
    PhaseResult                        cssPhase;
    CSS::CascadeEngine::StyleMap       styleMap;
    PhaseResult                        cascadePhase;
    std::unique_ptr<Layout::LayoutBox> layoutRoot;
    PhaseResult                        layoutPhase;
    Paint::PaintList                   paintList;
    PhaseResult                        paintPhase;
    std::vector<JS::ScriptResult>      scripts;
    PhaseResult                        jsPhase;

    bool domReady()    const { return document    != nullptr; }
    bool cssReady()    const { return cssPhase.status     != PhaseStatus::Failed; }
    bool layoutReady() const { return layoutRoot   != nullptr; }
    bool paintReady()  const { return !paintList.empty(); }
    bool jsReady()     const { return jsPhase.status      != PhaseStatus::Failed; }

    double totalMs() const {
        return htmlPhase.ms+cssPhase.ms+cascadePhase.ms+layoutPhase.ms+paintPhase.ms+jsPhase.ms;
    }

    void printSummary() const {
        auto s=[](PhaseStatus st)->const char*{switch(st){case PhaseStatus::Ok:return"OK";case PhaseStatus::PartialOk:return"PARTIAL";case PhaseStatus::Failed:return"FAILED";case PhaseStatus::Skipped:return"SKIPPED";}return"?";};
        printf("[Quarix] ==================================\n");
        printf("[Quarix]  Phase 1 HTML    : %-8s %.2f ms\n",s(htmlPhase.status),htmlPhase.ms);
        printf("[Quarix]  Phase 2 CSS     : %-8s %.2f ms (%zu sheets)\n",s(cssPhase.status),cssPhase.ms,styles.size());
        printf("[Quarix]  Phase 3 Cascade : %-8s %.2f ms (%zu nodes)\n",s(cascadePhase.status),cascadePhase.ms,styleMap.size());
        printf("[Quarix]  Phase 4 Layout  : %-8s %.2f ms\n",s(layoutPhase.status),layoutPhase.ms);
        printf("[Quarix]  Phase 5 Paint   : %-8s %.2f ms (%zu cmds)\n",s(paintPhase.status),paintPhase.ms,paintList.size());
        printf("[Quarix]  Phase 6 JS      : %-8s %.2f ms (%zu scripts)\n",s(jsPhase.status),jsPhase.ms,scripts.size());
        printf("[Quarix]  Total           :          %.2f ms\n",totalMs());
        printf("[Quarix] ==================================\n");
        for(auto&e:htmlPhase.errors)   printf("[HTML ERR]    %s\n",e.c_str());
        for(auto&e:cssPhase.errors)    printf("[CSS ERR]     %s\n",e.c_str());
        for(auto&e:cascadePhase.errors)printf("[CASCADE ERR] %s\n",e.c_str());
        for(auto&e:layoutPhase.errors) printf("[LAYOUT ERR]  %s\n",e.c_str());
        for(auto&e:jsPhase.errors)     printf("[JS ERR]      %s\n",e.c_str());
    }
};

inline PageResult renderHtml(const std::string& html, float vpW=1280.f, float vpH=720.f) {
    PageResult r;

    // Phase 1: HTML
    {double t0=quarixNowMs();try{HTML::HtmlModule m;m.init();r.document=m.parse(html);r.htmlPhase.status=PhaseStatus::Ok;}catch(const std::exception&e){r.htmlPhase.status=PhaseStatus::Failed;r.htmlPhase.errors.push_back(e.what());r.htmlPhase.ms=quarixNowMs()-t0;return r;}catch(...){r.htmlPhase.status=PhaseStatus::Failed;r.htmlPhase.errors.push_back("Unknown HTML error");r.htmlPhase.ms=quarixNowMs()-t0;return r;}r.htmlPhase.ms=quarixNowMs()-t0;}

    // Phase 2: CSS
    {double t0=quarixNowMs();int ok=0,fail=0;CSS::CssModule m;m.init();
     std::function<void(const HTML::Node*)>wl;wl=[&](const HTML::Node*n){if(!n)return;if(n->isElement()&&n->tagName=="link"){std::string rel=n->getAttribute("rel"),href=n->getAttribute("href");for(char&c:rel)c=(char)tolower((unsigned char)c);if(rel=="stylesheet"&&!href.empty())r.cssPhase.warnings.push_back("External CSS (no network): "+href);}for(auto&c:n->children)wl(c.get());};wl(r.document.get());
     for(auto&txt:r.document->getStyles()){if(txt.empty())continue;try{r.styles.push_back(m.parse(txt));ok++;}catch(const std::exception&e){fail++;r.cssPhase.errors.push_back(e.what());}catch(...){fail++;r.cssPhase.errors.push_back("CSS error");}}
     r.cssPhase.ms=quarixNowMs()-t0;auto stl=r.document->getStyles();
     if(stl.empty())r.cssPhase.status=PhaseStatus::Skipped;else if(fail==0)r.cssPhase.status=PhaseStatus::Ok;else if(ok>0)r.cssPhase.status=PhaseStatus::PartialOk;else r.cssPhase.status=PhaseStatus::Failed;}

    // Phase 3: CSS Cascade
    {double t0=quarixNowMs();try{CSS::CascadeEngine ce(16.f,vpW,vpH);r.styleMap=ce.buildStyleMap(r.document.get(),r.styles);r.cascadePhase.status=PhaseStatus::Ok;}catch(const std::exception&e){r.cascadePhase.status=PhaseStatus::Failed;r.cascadePhase.errors.push_back(e.what());}catch(...){r.cascadePhase.status=PhaseStatus::Failed;r.cascadePhase.errors.push_back("Cascade error");}r.cascadePhase.ms=quarixNowMs()-t0;}

    // Phase 4: Layout
    {double t0=quarixNowMs();try{Layout::LayoutEngine le(vpW,vpH);r.layoutRoot=le.build(r.document.get(),r.styleMap);r.layoutPhase.status=r.layoutRoot?PhaseStatus::Ok:PhaseStatus::Failed;}catch(const std::exception&e){r.layoutPhase.status=PhaseStatus::Failed;r.layoutPhase.errors.push_back(e.what());}catch(...){r.layoutPhase.status=PhaseStatus::Failed;r.layoutPhase.errors.push_back("Layout error");}r.layoutPhase.ms=quarixNowMs()-t0;}

    // Phase 5: Paint
    if(r.layoutRoot){double t0=quarixNowMs();try{Paint::Painter p;r.paintList=p.paint(*r.layoutRoot);r.paintPhase.status=PhaseStatus::Ok;}catch(const std::exception&e){r.paintPhase.status=PhaseStatus::Failed;r.paintPhase.errors.push_back(e.what());}catch(...){r.paintPhase.status=PhaseStatus::Failed;r.paintPhase.errors.push_back("Paint error");}r.paintPhase.ms=quarixNowMs()-t0;}else r.paintPhase.status=PhaseStatus::Skipped;

    // Phase 6: JS (DOM+CSS+Layout 완성 후 실제 실행 - DomBridge로 진짜 DOM에 연결)
    bool anyScriptRan=false;
    {double t0=quarixNowMs();int ok=0,fail=0;
     struct E{std::string content,src;bool isModule=false,hasDefer=false;};std::vector<E>imm,def;
     std::function<void(const HTML::Node*)>col;col=[&](const HTML::Node*n){if(!n)return;if(n->isElement()&&n->tagName=="script"){E e;std::string ta=n->getAttribute("type");for(char&c:ta)c=(char)tolower((unsigned char)c);e.isModule=(ta=="module");e.hasDefer=n->hasAttribute("defer")||e.isModule;e.src=n->getAttribute("src");if(!e.src.empty())r.jsPhase.warnings.push_back("External script (no network): "+e.src);else for(auto&ch:n->children)if(ch->type==HTML::NodeType::RawText)e.content+=ch->textContent;if(!e.content.empty()||!e.src.empty()){if(e.hasDefer)def.push_back(std::move(e));else imm.push_back(std::move(e));}}for(auto&ch:n->children)col(ch.get());};col(r.document.get());

     JS::Interpreter interp;
     JS::DomBridge bridge(interp,r.document.get());
     bridge.install();

     auto run=[&](E&e){
         if(e.content.empty())return;
         JS::ScriptResult sr;sr.src=e.content;
         JS::JsParser parser;
         JS::AstPtr ast=parser.parse(e.content,e.isModule);
         sr.parseOk=!parser.hasErrors();sr.parseErrors=parser.errors();
         if(sr.parseOk){
             try{
                 interp.execute(std::move(ast));
                 anyScriptRan=true;ok++;
                 if(!interp.ok())for(auto&re:interp.errors())r.jsPhase.errors.push_back(re.message);
             }catch(const std::exception&ex){fail++;r.jsPhase.errors.push_back(std::string("JS: ")+ex.what());}
             catch(...){fail++;r.jsPhase.errors.push_back("JS runtime error");}
         }else{
             fail++;
             for(auto&er:sr.parseErrors){char buf[256];snprintf(buf,256,"%u:%u %s",er.line,er.col,er.message.c_str());r.jsPhase.errors.push_back(buf);}
         }
         r.scripts.push_back(std::move(sr));
     };
     for(auto&e:imm)run(e);for(auto&e:def)run(e);
     r.jsPhase.ms=quarixNowMs()-t0;int tot=(int)(imm.size()+def.size());
     if(tot==0)r.jsPhase.status=PhaseStatus::Skipped;else if(fail==0)r.jsPhase.status=PhaseStatus::Ok;else if(ok>0)r.jsPhase.status=PhaseStatus::PartialOk;else r.jsPhase.status=PhaseStatus::Failed;}

    // Phase 6b: JS가 DOM을 조작했을 수 있으므로 Cascade/Layout/Paint 재계산
    if(anyScriptRan){
        double t0=quarixNowMs();
        try{CSS::CascadeEngine ce(16.f,vpW,vpH);r.styleMap=ce.buildStyleMap(r.document.get(),r.styles);}catch(...){}
        r.cascadePhase.ms+=quarixNowMs()-t0;
        t0=quarixNowMs();
        try{Layout::LayoutEngine le(vpW,vpH);r.layoutRoot=le.build(r.document.get(),r.styleMap);}catch(...){}
        r.layoutPhase.ms+=quarixNowMs()-t0;
        if(r.layoutRoot){t0=quarixNowMs();try{Paint::Painter p;r.paintList=p.paint(*r.layoutRoot);}catch(...){}r.paintPhase.ms+=quarixNowMs()-t0;}
    }

    return r;
}

inline auto loadHtml(const std::string& html) { return renderHtml(html); }

} // namespace Quarix
