#include "../../modules/html/parser/html_parser.h"
#include "../../modules/js/parser/js_parser.h"
#include "../../modules/js/runtime/js_interpreter.h"
#include "../../modules/js/runtime/dom_bridge.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace Quarix;

static int g_pass = 0, g_fail = 0;

static void runScript(HTML::Document* doc, const std::string& code) {
    JS::JsParser parser;
    auto ast = parser.parse(code);
    assert(!parser.hasErrors());
    JS::Interpreter interp;
    JS::DomBridge bridge(interp, doc);
    bridge.install();
    interp.execute(std::move(ast));
    if (!interp.ok()) for (auto& e : interp.errors()) printf("  [RUNTIME ERROR] %s\n", e.message.c_str());
}

static void check(const char* name, bool cond) {
    if (cond) { printf("  [PASS] %s\n", name); g_pass++; }
    else { printf("  [FAIL] %s\n", name); g_fail++; }
}

static void section(const char* name) { printf("\n=== %s ===\n", name); }

int main() {
    printf("\n+========================================+\n");
    printf("|  Quarix DOM Bridge Test                 |\n");
    printf("+========================================+\n");

    section("querySelector / textContent 읽기");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><h1 id='title'>Hello</h1><p class='intro'>World</p></body></html>");
        runScript(doc.get(), "document.getElementById('title').textContent = document.getElementById('title').textContent + ', Quarix!';");
        auto* h1 = doc->querySelector("h1");
        check("textContent 수정이 실제 DOM에 반영됨", h1 && h1->textContent.empty()); // h1 자체엔 textContent 없음, 자식 텍스트노드에 있음
        std::string text; for (auto& c : h1->children) if (c->type==HTML::NodeType::Text) text += c->textContent;
        check("h1 텍스트가 'Hello, Quarix!'로 변경됨", text == "Hello, Quarix!");
    }

    section("setAttribute / classList");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><div id='box' class='a b'></div></body></html>");
        runScript(doc.get(), R"(
            const box = document.getElementById('box');
            box.setAttribute('data-x', '42');
            box.classList.add('c');
            box.classList.remove('a');
        )");
        auto* box = doc->querySelector("div");
        check("setAttribute로 속성 추가됨", box->getAttribute("data-x") == "42");
        check("classList.add/remove 결과", box->getAttribute("class") == "b c");
    }

    section("createElement + appendChild");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><ul id='list'></ul></body></html>");
        runScript(doc.get(), R"(
            const list = document.getElementById('list');
            for (let i = 1; i <= 3; i++) {
                const li = document.createElement('li');
                li.textContent = 'item ' + i;
                list.appendChild(li);
            }
        )");
        auto* list = doc->querySelector("ul");
        int liCount = 0; for (auto& c : list->children) if (c->isElement() && c->tagName=="li") liCount++;
        check("li 3개가 실제로 생성/추가됨", liCount == 3);
    }

    section("style 조작");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><div id='b'></div></body></html>");
        runScript(doc.get(), "document.getElementById('b').style.color = 'red'; document.getElementById('b').style.fontSize = '20px';");
        auto* b = doc->querySelector("div");
        std::string style = b->getAttribute("style");
        check("style.color가 인라인 style 속성에 반영됨", style.find("color: red") != std::string::npos);
        check("style.fontSize가 font-size로 변환되어 반영됨", style.find("font-size: 20px") != std::string::npos);
    }

    section("innerHTML");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><div id='c'></div></body></html>");
        runScript(doc.get(), "document.getElementById('c').innerHTML = '<span>a</span><b>b</b>';");
        auto* c = doc->querySelector("div");
        check("innerHTML 파싱 결과가 실제 자식으로 삽입됨", c->children.size() == 2 && c->children[0]->tagName=="span" && c->children[1]->tagName=="b");
    }

    section("remove");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><div id='p'><span id='s'>x</span></div></body></html>");
        runScript(doc.get(), "document.getElementById('s').remove();");
        auto* p = doc->querySelector("div");
        check("remove() 호출 후 자식이 실제로 제거됨", p->children.empty());
    }

    section("querySelectorAll + forEach");
    {
        HTML::HtmlParser hp;
        auto doc = hp.parse("<html><body><p>1</p><p>2</p><p>3</p></body></html>");
        std::string out;
        JS::JsParser parser;
        auto ast = parser.parse("let s=''; document.querySelectorAll('p').forEach(el => s += el.textContent); console.log(s);");
        assert(!parser.hasErrors());
        JS::Interpreter interp;
        interp.onConsoleLog = [&](const std::string& line){ out = line; };
        JS::DomBridge bridge(interp, doc.get());
        bridge.install();
        interp.execute(std::move(ast));
        check("querySelectorAll이 배열을 반환하고 forEach로 순회됨", out == "123");
    }

    printf("\n----------------------------------------\n");
    printf("결과: %d 통과 / %d 실패 (총 %d)\n", g_pass, g_fail, g_pass + g_fail);
    return g_fail == 0 ? 0 : 1;
}
