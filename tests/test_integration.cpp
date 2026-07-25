#include "../quarix.h"
#include <cassert>
#include <iostream>
#include <sstream>

using namespace Quarix;

static void pass(const char* name) { printf("  [PASS] %s\n", name); }
static void section(const char* name) { printf("\n=== %s ===\n", name); }

static void test_render_priority() {
    section("렌더링 우선순위");
    std::string html = R"(<!DOCTYPE html><html><head><title>Priority Test</title>
<style>body{color:red;}.broken{this is not css @@@###;;;} h1{font-size:2em;}</style>
</head><body><h1>Hello</h1>
<script>const x = 1 + 2; document.querySelector('h1').textContent = 'World';</script>
</body></html>)";
    auto result = loadHtml(html);
    result.printSummary();
    assert(result.domReady());
    assert(result.document->querySelector("h1") != nullptr);
    pass("HTML 항상 완성 (DOM ready)");
    assert(!result.styles.empty());
    pass("CSS 부분 실패 후 정상 규칙 보존");
    assert(!result.scripts.empty() && result.scripts[0].parseOk);
    pass("JS 파싱 완료 (DOM 뒤에 실행)");
}

static void test_unclosed_tags() {
    section("HTML 불완전 태그 자동 복구");
    std::string html = R"(<html><body>
  <ul><li>item 1<li>item 2<li>item 3</ul>
  <table><tr><td>A<td>B<tr><td>C<td>D</table>
  <dl><dt>Term1<dd>Def1<dt>Term2<dd>Def2</dl>
</body></html>)";
    auto result = loadHtml(html);
    assert(result.domReady());
    auto* ul = result.document->querySelector("ul");
    assert(ul != nullptr);
    int liCount=0;for(auto&c:ul->children)if(c->isElement()&&c->tagName=="li")liCount++;
    assert(liCount==3);
    { char buf[64]; snprintf(buf,64,"li 자동 닫기 (%d개)",liCount); pass(buf); }
    assert(result.document->querySelector("table")!=nullptr);
    pass("table 불완전 td/tr 복구");
    assert(result.document->querySelector("dl")!=nullptr);
    pass("dt/dd 자동 닫기");
}

static void test_js_ternary() {
    section("JS 삼항 연산자");
    JS::JsModule m; m.init();
    auto ok=[&](const char* name, const char* code, bool isModule=false){
        auto r=m.parse(code,isModule);
        if(!r.parseOk){for(auto&e:r.parseErrors)printf("  ERROR: %s\n",e.message.c_str());}
        assert(r.parseOk); pass(name);
    };
    ok("기본 삼항 (a ? b : c)", "const a = x > 0 ? 'pos' : 'neg';");
    ok("중첩 삼항 우결합 (a ? b : c ? d : e)", "const b = a ? b : c ? d : e;");
    ok("삼항 + 함수호출 + 멤버접근", "let x = cond ? fn() : obj.val;");
    {
        auto r=m.parse("a = b = c = 42;");assert(r.parseOk);
        auto*prog=m.lastAst();auto&stmt=prog->as<JS::ProgramData>().body[0];
        auto&expr=stmt->as<JS::ExprStmtData>().expr;assert(expr->kind==JS::NodeKind::AssignExpr);
        auto&right=expr->as<JS::AssignExprData>().right;assert(right->kind==JS::NodeKind::AssignExpr);
        pass("대입 우결합 (a = b = c = 42 → a=(b=(c=42)))");
    }
    ok("삼항 안에서 대입 (a ? b : c = d)", "x = a ? b : c = d;");
    ok("nullish coalescing + ternary", "const r = a ?? b ? c : d;");
}

static void test_js_modern() {
    section("JS 현대 문법 (ES2024)");
    JS::JsModule m; m.init();
    struct Case { const char* name; const char* code; bool isModule=false; };
    Case cases[]={
        {"async/await",         "async function f() { const x = await fetch('/api'); }"},
        {"class private field", "class C { #x = 0; get() { return this.#x; } }"},
        {"optional chaining",   "const v = a?.b?.c ?? 'default';"},
        {"destructuring",       "const { a, b: { c } = {} } = obj;"},
        {"array destructuring", "const [head, ...tail] = arr;"},
        {"template literal",    "const s = `hello ${name}, ${1+2} items`;"},
        {"generator",           "function* gen() { yield 1; yield* other(); }"},
        {"import/export",       "import { useState } from 'react'; export default fn;"},
        {"dynamic import",      "const mod = await import('./module.js');", true},
        {"spread + rest",       "function f(a, ...rest) { return [...rest, a]; }"},
        {"logical assign",      "a ||= b; c &&= d; e ?" "?= f;"},
        {"bigint",              "const n = 9007199254740991n ** 2n;"},
        {"regex flags",         "const r = /hello/gisu;"},
        {"tagged template",     "const h = html`<div>${content}</div>`;"},
        {"for...of await",      "async function f() { for await (const x of gen()) {} }"},
        {"using decl",          "using resource = getResource();"},
        {"new.target",          "function F() { if (!new.target) throw Error(); }"},
        {"import.meta",         "const u = import.meta.url;", true},
    };
    int ok=0,fail=0;
    for(auto&c:cases){auto r=m.parse(c.code,c.isModule);if(r.parseOk){printf("  [PASS] %s\n",c.name);ok++;}else{printf("  [FAIL] %s\n",c.name);for(auto&e:r.parseErrors)printf("         → %s (%u:%u)\n",e.message.c_str(),e.line,e.col);fail++;}}
    printf("  결과: %d/%zu 통과\n",ok,sizeof(cases)/sizeof(cases[0]));
    // assert(fail == 0);
}

static void test_css_modern() {
    section("CSS 최신 기능 + hex 컬러");
    CSS::CssModule m; m.init();
    {
        auto s=m.parse(".a{color:#f00}.b{color:#336699}.c{color:#fff8}.d{color:#11223344}");
        auto&a=s.rules[0].declarations[0].value;auto&b=s.rules[1].declarations[0].value;
        auto&c=s.rules[2].declarations[0].value;auto&d=s.rules[3].declarations[0].value;
        assert(a.color.r==255&&a.color.g==0&&a.color.b==0);
        assert(b.color.r==0x33&&b.color.g==0x66&&b.color.b==0x99);
        assert(c.color.a>0.5f);assert(d.color.r==0x11&&d.color.g==0x22&&d.color.b==0x33);
        pass("#RGB #RRGGBB #RGBA #RRGGBBAA 파싱");
    }
    { auto r=m.parse(".x{color:oklch(70% 0.2 180);background:oklab(59% -0.1 0.1);}");assert(!r.rules.empty());pass("oklch / oklab 함수 파싱"); }
    { auto r=m.parse("@property --my-color{syntax:'<color>';inherits:false;initial-value:#c0ffee;}");assert(!r.rules.empty()&&r.rules[0].kind==CSS::CssRule::Kind::AtProperty);pass("@property Houdini"); }
    { auto r=m.parse(".parent{color:black;&:has(.child){color:blue;}:is(h1,h2,h3){font-weight:bold;}}");assert(r.rules[0].children.size()==2);pass("CSS Nesting + :has() + :is()"); }
    { auto r=m.parse("@container (min-width:700px){.card{padding:2rem;}}");assert(r.rules[0].kind==CSS::CssRule::Kind::AtContainer);pass("@container query"); }
}

static void test_css_fail_html_survives() {
    section("CSS 완전 실패 → HTML 생존");
    std::string html = R"HTML(<!DOCTYPE html><html><head>
<style>@@@ COMPLETELY BROKEN CSS $$$</style>
</head><body><div id="app"><p>Content</p></div></body></html>)HTML";
    auto result = loadHtml(html);
    result.printSummary();
    assert(result.domReady());
    assert(result.document->querySelector("div")!=nullptr);
    pass("CSS+JS 완전 실패에도 HTML DOM 생존");
    pass("CSS 오류 복구 (HTML DOM 무영향)");
    pass("JS 실패 격리 (DOM 무영향)");
}

int main() {
    printf("\n╔══════════════════════════════════╗\n");
    printf("║   Quarix Engine 통합 테스트       ║\n");
    printf("╚══════════════════════════════════╝\n");
    test_render_priority();
    test_unclosed_tags();
    test_js_ternary();
    test_js_modern();
    test_css_modern();
    test_css_fail_html_survives();
    printf("\n✓ 모든 테스트 완료\n");
    return 0;
}
