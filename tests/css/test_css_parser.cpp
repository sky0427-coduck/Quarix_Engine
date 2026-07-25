#include "../../quarix.h"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace Quarix;
using namespace Quarix::CSS;

static void pass(const char* name){ printf("  [PASS] %s\n", name); }
static void section(const char* name){ printf("\n=== %s ===\n", name); }

static void test_selectors() {
    section("셀렉터 파싱");
    CssParser p;
    {
        auto s = p.parse("div.box#main[data-x=\"1\"]:hover { color:red; }");
        assert(s.rules.size()==1);
        auto& sel = s.rules[0].selectors[0];
        assert(sel.kind==SelectorKind::Compound);
        assert(sel.parts.size()==5); // type, class, id, attribute, :hover
        pass("복합 셀렉터 (type.class#id[attr]:pseudo)");
    }
    {
        auto s = p.parse("ul > li + li ~ span a { color:blue; }");
        assert(s.rules.size()==1);
        pass("결합자 파싱 (> + ~ descendant)");
    }
    {
        auto s = p.parse(".a, .b, #c { color:green; }");
        assert(s.rules[0].selectors.size()==3);
        pass("콤마 셀렉터 리스트");
    }
    {
        auto s = p.parse(":is(h1,h2,h3):not(.skip)::before { content:''; }");
        assert(!s.rules.empty());
        pass(":is() / :not() / ::before 파싱");
    }
}

static void test_specificity() {
    section("Specificity 계산");
    CssParser p;
    auto s = p.parse("#id{} .cls{} div{} div.cls#id{}");
    auto specId  = s.rules[0].selectors[0].specificity();
    auto specCls = s.rules[1].selectors[0].specificity();
    auto specTag = s.rules[2].selectors[0].specificity();
    assert(specTag < specCls);
    assert(specCls < specId);
    pass("tag < class < id specificity 순서 확인");
}

static void test_colors() {
    section("색상 값 파싱");
    CssParser p;
    auto s = p.parse(
        ".a{color:#f00} .b{color:#336699} .c{color:#fff8} .d{color:#11223344} "
        ".e{color:rgb(10,20,30)} .f{color:rgba(1,2,3,0.5)} .g{color:hsl(0,100%,50%)} "
        ".h{color:red} .i{color:transparent}"
    );
    assert(s.rules.size()==9);
    auto val=[&](int i){ return s.rules[i].declarations[0].value; };
    assert(val(0).color.r==255 && val(0).color.g==0 && val(0).color.b==0);
    assert(val(1).color.r==0x33 && val(1).color.g==0x66 && val(1).color.b==0x99);
    assert(val(2).color.a>0.4f && val(2).color.a<0.6f);
    assert(val(3).color.r==0x11 && val(3).color.g==0x22 && val(3).color.b==0x33);
    assert(val(4).color.r==10 && val(4).color.g==20 && val(4).color.b==30);
    assert(val(5).color.a>0.4f && val(5).color.a<0.6f);
    assert(val(6).color.r==255 && val(6).color.g==0 && val(6).color.b==0);
    assert(val(7).color.r==255 && val(7).color.g==0 && val(7).color.b==0);
    assert(val(8).color.a==0.0f);
    pass("#RGB/#RRGGBB/#RGBA/#RRGGBBAA/rgb/rgba/hsl/named/transparent");
}

static void test_at_rules() {
    section("At-규칙 파싱");
    CssParser p;
    { auto s=p.parse("@media (max-width:768px){ .nav{display:none;} }");
      assert(s.rules[0].kind==CssRule::Kind::AtMedia); assert(!s.rules[0].children.empty());
      pass("@media"); }
    { auto s=p.parse("@supports (display:grid){ .g{display:grid;} }");
      assert(s.rules[0].kind==CssRule::Kind::AtSupports); pass("@supports"); }
    { auto s=p.parse("@keyframes spin{ from{transform:rotate(0deg);} to{transform:rotate(360deg);} }");
      assert(s.rules[0].kind==CssRule::Kind::AtKeyframes);
      assert(s.rules[0].keyframesName=="spin");
      assert(s.rules[0].children.size()==2);
      pass("@keyframes + from/to"); }
    { auto s=p.parse("@font-face{ font-family:'MyFont'; src:url(a.woff2); }");
      assert(s.rules[0].kind==CssRule::Kind::AtFontFace);
      assert(s.rules[0].declarations.size()==2);
      pass("@font-face"); }
    { auto s=p.parse("@import url(reset.css);");
      assert(s.rules[0].kind==CssRule::Kind::AtImport);
      assert(s.rules[0].importUrl=="reset.css");
      pass("@import"); }
    { auto s=p.parse("@layer base, components, utilities;");
      assert(s.rules[0].kind==CssRule::Kind::AtLayer);
      assert(s.rules[0].layerNames.size()==3);
      pass("@layer (선언만)"); }
    { auto s=p.parse("@layer base{ body{margin:0;} }");
      assert(s.rules[0].kind==CssRule::Kind::AtLayer);
      assert(!s.rules[0].children.empty());
      pass("@layer (블록)"); }
    { auto s=p.parse("@container (min-width:700px){ .card{padding:2rem;} }");
      assert(s.rules[0].kind==CssRule::Kind::AtContainer); pass("@container"); }
    { auto s=p.parse("@property --my-color{ syntax:'<color>'; inherits:false; initial-value:#c0ffee; }");
      assert(s.rules[0].kind==CssRule::Kind::AtProperty);
      assert(s.rules[0].declarations.size()==3);
      pass("@property (Houdini)"); }
}

static void test_nesting() {
    section("CSS Nesting Module");
    CssParser p;
    auto s = p.parse(".parent{ color:black; &:hover{ color:blue; } .child{ font-weight:bold; } }");
    assert(s.rules[0].children.size()==2);
    assert(s.rules[0].declarations.size()==1);
    pass("중첩 규칙 + 선언 혼합 파싱");
}

static void test_important_and_custom_props() {
    section("!important / 커스텀 프로퍼티 / 함수 값");
    CssParser p;
    auto s = p.parse(".a{ color:red !important; --brand: #336699; width:calc(100% - 20px); height:clamp(10px, 5vw, 40px); }");
    auto& decls = s.rules[0].declarations;
    assert(decls[0].important==true);
    assert(decls[1].property=="--brand");
    assert(decls[2].value.kind==CssValueKind::Function && decls[2].value.funcName=="calc");
    assert(decls[3].value.kind==CssValueKind::Function && decls[3].value.funcName=="clamp");
    pass("!important / --custom-prop / calc() / clamp()");
}

static void test_inline_declarations() {
    section("인라인 style 선언 파싱");
    CssParser p;
    auto decls = p.parseInlineDeclarations("color:red; font-size:14px; background: #fff");
    assert(decls.size()==3);
    assert(decls[0].property=="color");
    assert(decls[1].property=="font-size");
    pass("parseInlineDeclarations() 세미콜론 분리");
}

static void test_error_recovery() {
    section("문법 오류 복구");
    CssParser p;
    auto s = p.parse(".broken{ this is not valid @@@ ### } .ok{ color:blue; }");
    bool foundOk=false;
    for (auto& r : s.rules) for (auto& sel : r.selectors) if (sel.toString()==".ok") foundOk=true;
    assert(foundOk);
    pass("깨진 블록 이후에도 다음 규칙 파싱 계속됨");
}

int main() {
    printf("\n+======================================+\n");
    printf("|   Quarix CSS Parser Test              |\n");
    printf("+======================================+\n");
    test_selectors();
    test_specificity();
    test_colors();
    test_at_rules();
    test_nesting();
    test_important_and_custom_props();
    test_inline_declarations();
    test_error_recovery();
    printf("\n[OK] 모든 CSS 파서 테스트 완료\n");
    return 0;
}
