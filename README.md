# Quarix Engine

Exortus 브라우저의 HTML/CSS/JS 파싱 엔진.
* 미완성이므로 사용 시 주의!!! (8월 초에 릴리즈 버전 출시이므로 그때 사용 권장)
## 구조

```
Quarix/
  quarix.h                        ← 통합 진입점 (이것만 include)
  core/                           ← Engine 기반
  modules/
    html/   tokenizer, parser, dom  ← HTML5 파싱 → DOM
    css/    tokenizer, parser,      ← CSS Syntax Level 3 → CSSOM
            cascade/                ← Cascade → ComputedStyle
    layout/                         ← Layout Engine → LayoutBox
    paint/                          ← Painter → PaintList
    js/     lexer, parser           ← ES2024 → AST
  tests/
```

## 6단계 파이프라인

```
HTML 문자열
  │
  ▼ Phase 1: HTML Parse        (HtmlTokenizer + HtmlParser)
  DOM (Document + Node 트리)
  │
  ▼ Phase 2: CSS Parse         (CssTokenizer + CssParser)
  CSSOM (StyleSheet + CssRule 목록)
  │
  ▼ Phase 3: CSS Cascade       (CascadeEngine)
  StyleMap (Node* → ComputedStyle)
  │
  ▼ Phase 4: Layout            (LayoutEngine)
  LayoutBox 트리 (x/y/width/height)
  │
  ▼ Phase 5: Paint             (Painter)
  PaintList [FillRect, DrawText, DrawBorder, DrawImage ...]
  │
  ▼ Phase 6: JS Parse          (JsLexer + JsParser)  ← DOM 완성 후
  AST (AstNode 트리)
```

## Exortus 연동

```cpp
// Exortus renderer.cpp
#include "engine/quarix_bridge.h"

void onPageLoad(const std::string& html) {
    // 전체 파이프라인 실행 (0.1~5ms)
    auto page = Quarix::renderHtml(html, viewW, viewH);

    if (!page.domReady()) return;   // HTML 파싱 실패 (치명적)

    // PaintList를 GDI+ Renderer로 전달
    gdiRenderer.executePaintList(page.paintList, hdc);

    // JS는 렌더 완료 후 실행 (page.scripts 에 AST)
    // jsRuntime.execute(page.scripts);  // v0.3 목표
}
```

## 빌드 (Visual Studio)

```bat
cd C:\Users\Skyhanry\Desktop\hanry\programming\Quarix
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\Release\test_mvp.exe
```

## 빌드 (MinGW / g++)

```bat
g++ -std=c++17 -O2 -I. ^
  core/engine.cpp ^
  modules/html/dom/node.cpp modules/html/tokenizer/html_tokenizer.cpp modules/html/parser/html_parser.cpp ^
  modules/css/tokenizer/css_tokenizer.cpp modules/css/parser/css_om.cpp modules/css/parser/css_parser.cpp ^
  modules/css/cascade/css_cascade.cpp ^
  modules/layout/layout_engine.cpp ^
  modules/paint/painter.cpp ^
  modules/js/lexer/js_lexer.cpp modules/js/parser/js_parser.cpp ^
  tests/test_mvp.cpp -o test_mvp.exe
test_mvp.exe
```

## 구현 현황

| 기능 | 상태 |
|------|------|
| HTML5 파싱 (미완성 태그 복구) | ✅ 완료 |
| CSS Syntax Level 3 + Nesting | ✅ 완료 |
| CSS Cascade + 상속 | ✅ 완료 |
| hex/rgb/hsl/oklch 색상 | ✅ 완료 |
| @media/@supports/@container/@layer | ✅ 완료 |
| Block Layout + Box Model | ✅ 완료 |
| Flex Layout (row/column) | ✅ 완료 |
| Inline Layout + 텍스트 흐름 | ✅ 완료 |
| PaintList (FillRect/DrawText/Border) | ✅ 완료 |
| JS Lexer (ES2024) | ✅ 완료 |
| JS Parser (ES2024 AST) | ✅ 완료 |
| JS Runtime (실행) | ⬜ v0.3 |
| DOM API (JS↔DOM) | ⬜ v0.3 |
| CSS Grid Layout | ⬜ v0.3 |
| HTTP Network | ⬜ Exortus 담당 |
| 이미지 디코딩 | ⬜ Exortus 담당 |

## PaintCommand 종류

Exortus GDI+ Renderer가 처리해야 할 명령어:

```cpp
CmdFillRect    { x,y,w,h, Color }          // 배경색 채우기
CmdDrawBorder  { x,y,w,h, top/right/bottom/left px, Color }  // 테두리
CmdDrawText    { x,y,maxWidth,fontSize,text,fontFamily,bold,italic,Color,Align }
CmdPushClip    { x,y,w,h }                 // overflow:hidden 클리핑 시작
CmdPopClip     {}                           // 클리핑 해제
CmdDrawRect    { x,y,w,h,lineW,Color }     // hr 등 선 그리기
CmdDrawImage   { x,y,w,h,src,alt }         // 이미지 (src=URL, Exortus network)
CmdScrollbar   { x,y,w,h,horizontal }      // 스크롤바 (Exortus UI)
```

현재 Claude와 GDI+ 평탄화, 버전 시스템 매크로 작업 중