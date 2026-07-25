#include "../../modules/js/runtime/js_interpreter.h"
#include "../../modules/js/parser/js_parser.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace Quarix::JS;

static int g_pass = 0, g_fail = 0;

static std::string runCapture(const char* code, bool isModule=false) {
    JsParser parser;
    AstPtr ast = parser.parse(code, isModule);
    if (parser.hasErrors()) {
        std::string msg = "[PARSE ERROR] ";
        for (auto& e : parser.errors()) msg += e.message + "; ";
        return msg;
    }
    Interpreter interp;
    std::string captured;
    interp.onConsoleLog = [&](const std::string& line) { captured += line; captured += "\n"; };
    interp.execute(std::move(ast));
    if (!interp.ok()) {
        for (auto& e : interp.errors()) captured += "[RUNTIME ERROR] " + e.message + "\n";
    }
    return captured;
}

static void check(const char* name, const char* code, const std::string& expected) {
    std::string out = runCapture(code);
    // 끝의 개행 차이는 무시하고 비교
    std::string a = out, b = expected;
    while (!a.empty() && a.back() == '\n') a.pop_back();
    while (!b.empty() && b.back() == '\n') b.pop_back();
    if (a == b) { printf("  [PASS] %s\n", name); g_pass++; }
    else { printf("  [FAIL] %s\n    expected: %s\n    actual:   %s\n", name, b.c_str(), a.c_str()); g_fail++; }
}

static void section(const char* name) { printf("\n=== %s ===\n", name); }

int main() {
    printf("\n+========================================+\n");
    printf("|  Quarix JS Interpreter Test             |\n");
    printf("+========================================+\n");

    section("기본 변수/산술/문자열");
    check("변수 선언과 산술", "let a=3, b=4; console.log(a+b*2);", "11");
    check("문자열 결합", "console.log('a'+'b'+1+2);", "ab12");
    check("템플릿 리터럴", "let n='Sky'; console.log(`hello ${n}, ${1+2}`);", "hello Sky, 3");
    check("const 재할당 방지 안내(현재는 조용히 무시)", "const x=1; console.log(x);", "1");

    section("제어문");
    check("if/else", "let x=5; if(x>3){console.log('big');}else{console.log('small');}", "big");
    check("for loop", "let s=0; for(let i=0;i<5;i++){s+=i;} console.log(s);", "10");
    check("while + break", "let i=0; while(true){ if(i>=3) break; i++; } console.log(i);", "3");
    check("for-of 배열", "let s=''; for(const c of ['a','b','c']) s+=c; console.log(s);", "abc");
    check("for-in 객체", "let s=''; for(const k in {a:1,b:2}) s+=k; console.log(s);", "ab");
    check("switch fallthrough", "let x=2, r=''; switch(x){case 1: r+='1'; case 2: r+='2'; case 3: r+='3'; break; default: r+='d';} console.log(r);", "23");
    check("labeled continue", "let out=''; outer: for(let i=0;i<3;i++){ for(let j=0;j<3;j++){ if(j===1) continue outer; out+=i+''+j; } } console.log(out);", "001020");

    section("함수/클로저");
    check("함수 선언 호이스팅", "console.log(add(2,3)); function add(a,b){return a+b;}", "5");
    check("클로저 카운터", "function makeCounter(){let c=0; return function(){return ++c;};} const inc=makeCounter(); inc(); inc(); console.log(inc());", "3");
    check("화살표 함수 lexical this", "const obj={v:42, getFn(){ return ()=>this.v; }}; console.log(obj.getFn()());", "42");
    check("기본 파라미터", "function f(a,b=10){return a+b;} console.log(f(5));", "15");
    check("rest 파라미터", "function sum(...nums){return nums.reduce((a,b)=>a+b,0);} console.log(sum(1,2,3,4));", "10");
    check("구조분해 파라미터", "function f({a,b}){return a+b;} console.log(f({a:1,b:2}));", "3");

    section("클래스/상속");
    check("기본 클래스", "class Point{ constructor(x,y){this.x=x;this.y=y;} sum(){return this.x+this.y;} } const p=new Point(3,4); console.log(p.sum());", "7");
    check("상속 + super", "class A{ greet(){return 'A';} } class B extends A{ greet(){return super.greet()+'B';} } console.log(new B().greet());", "AB");
    check("상속 생성자 + super()", "class A{constructor(x){this.x=x;}} class B extends A{constructor(x,y){super(x);this.y=y;}} const b=new B(1,2); console.log(b.x+','+b.y);", "1,2");
    check("getter/setter", "class C{ #v=0; get val(){return this.#v;} set val(x){this.#v=x*2;} } const c=new C(); c.val=5; console.log(c.val);", "10");
    check("static 멤버", "class U{ static count=0; constructor(){U.count++;} } new U(); new U(); console.log(U.count);", "2");

    section("배열/객체/구조분해");
    check("배열 메서드 체인", "console.log([1,2,3,4].filter(x=>x%2===0).map(x=>x*10).join(','));", "20,40");
    check("스프레드", "const a=[1,2]; const b=[...a,3,4]; console.log(b.join('-'));", "1-2-3-4");
    check("객체 스프레드", "const a={x:1}; const b={...a,y:2}; console.log(JSON.stringify(b));", "{\"x\":1,\"y\":2}");
    check("배열 구조분해 + rest", "const [a,,c,...rest]=[1,2,3,4,5]; console.log(a+','+c+','+rest.join('.'));", "1,3,4.5");
    check("객체 구조분해 기본값", "const {a,b=99}={a:1}; console.log(a+','+b);", "1,99");

    section("예외 처리");
    check("try/catch", "try{ throw new Error('boom'); }catch(e){ console.log('caught:'+e.message); }", "caught:boom");
    check("finally 항상 실행", "let log=''; function f(){try{ return 1; }finally{ log+='F'; }} f(); console.log(log);", "F");
    check("존재하지 않는 함수 호출 에러", "foo();", "[RUNTIME ERROR] Uncaught: foo is not defined");

    section("연산자");
    check("옵셔널 체이닝", "const o={a:{b:1}}; console.log(o.a?.b + ',' + o.x?.y);", "1,undefined");
    check("nullish coalescing", "console.log(null ?? 'default');", "default");
    check("삼항 연산자", "console.log(5>3?'yes':'no');", "yes");
    check("instanceof", "class A{} const a=new A(); console.log(a instanceof A);", "true");
    check("typeof", "console.log(typeof 1 + ',' + typeof 'a' + ',' + typeof undefined + ',' + typeof (()=>{}));", "number,string,undefined,function");

    section("내장 객체");
    check("Math", "console.log(Math.max(1,5,3) + ',' + Math.floor(3.7));", "5,3");
    check("JSON round-trip", "const o=JSON.parse('{\"a\":1,\"b\":[1,2,3]}'); console.log(o.a+','+o.b.join('-'));", "1,1-2-3");
    check("Object.keys/values", "console.log(Object.keys({a:1,b:2}).join(',') + '|' + Object.values({a:1,b:2}).join(','));", "a,b|1,2");
    check("문자열 메서드", "console.log('  Hello World  '.trim().toUpperCase());", "HELLO WORLD");
    check("Array.from", "console.log(Array.from({length:3}, (_, i)=>i*2).join(','));", "0,2,4");

    printf("\n----------------------------------------\n");
    printf("결과: %d 통과 / %d 실패 (총 %d)\n", g_pass, g_fail, g_pass + g_fail);
    return g_fail == 0 ? 0 : 1;
}
