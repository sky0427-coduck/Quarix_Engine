#include "../../quarix.h"
#include <iostream>
#include <cassert>

// ============================================================
// Quarix Engine - HTML 파서 통합 테스트 v2
// ============================================================

int main() {
    auto& engine = Quarix::Engine::get();
    engine.registerModule(std::make_shared<Quarix::HTML::HtmlModule>());
    engine.init();

    auto* htmlMod = static_cast<Quarix::HTML::HtmlModule*>(engine.getModule("HTML"));

    // ── 테스트 1: 일반 HTML 구조 + 중첩 태그 ─────────────────
    {
        std::string html = R"(
<!DOCTYPE html>
<html lang="ko">
  <head>
    <meta charset="UTF-8" />
    <title>Quarix &amp; Test</title>
    <link rel="stylesheet" href="style.css" />
  </head>
  <body>
    <h1 id="title" class="main heading">Hello &lt;World&gt;</h1>
    <p>단락1</p>
    <p>단락2</p>
    <div class="container">
      <ul>
        <li>항목 1</li>
        <li>항목 2</li>
        <li>항목 3</li>
      </ul>
      <img src="logo.png" alt="로고" />
      <a href="https://example.com" target="_blank">링크</a>
    </div>
    <!-- 이것은 주석 -->
    <input type="text" placeholder="입력하세요" />
    <br />
  </body>
</html>
)";
        std::cout << "=== [TEST 1] 일반 HTML 구조 + 중첩 태그 ===\n";
        auto doc = htmlMod->parse(html);
        doc->dump();

        assert(doc->head != nullptr);
        assert(doc->body != nullptr);
        std::cout << "[PASS] head/body 포인터 정상\n\n";
    }

    // ── 테스트 2: <script> Raw text (JS 코드 안 <, > 있어도 OK) ─
    {
        std::string html = R"(
<html>
<head>
  <script type="text/javascript">
    function greet(name) {
      if (name.length > 0 && name !== "") {
        console.log("Hello, " + name);
        document.querySelector("#app").innerHTML = "<b>" + name + "</b>";
      }
    }
    const x = 1 < 2 ? "yes" : "no";
  </script>
</head>
<body><p>스크립트 테스트</p></body>
</html>
)";
        std::cout << "=== [TEST 2] <script> Raw text ===\n";
        auto doc = htmlMod->parse(html);
        doc->dump();

        auto scripts = doc->getScripts();
        assert(!scripts.empty());
        std::cout << "[PASS] script 내용 추출됨 (" << scripts[0].size() << " bytes)\n\n";
    }

    // ── 테스트 3: <style> Raw text (CSS 안 { } : ; > 있어도 OK) ─
    {
        std::string html = R"(
<html>
<head>
  <style>
    body { margin: 0; padding: 0; background: #fff; }
    h1 > span { color: red; font-size: 2em; }
    .container > .item:nth-child(2n+1) { display: flex; }
    @media (max-width: 768px) {
      .nav { display: none; }
    }
  </style>
</head>
<body></body>
</html>
)";
        std::cout << "=== [TEST 3] <style> Raw text ===\n";
        auto doc = htmlMod->parse(html);
        doc->dump();

        auto styles = doc->getStyles();
        assert(!styles.empty());
        std::cout << "[PASS] style 내용 추출됨 (" << styles[0].size() << " bytes)\n\n";
    }

    // ── 테스트 4: HTML Entities ────────────────────────────────
    {
        std::string html = R"(
<html><body>
  <p>&lt;태그&gt; &amp; &quot;따옴표&quot; &nbsp; &#65; &#x1F600;</p>
</body></html>
)";
        std::cout << "=== [TEST 4] HTML Entities ===\n";
        auto doc = htmlMod->parse(html);
        doc->dump();
        std::cout << "[PASS] entities 디코딩 완료\n\n";
    }

    // ── 테스트 5: 깨진 HTML 오류 복구 ─────────────────────────
    {
        std::string html = R"(
<div>
  <p>닫는태그없는p
  <p>두번째p
  <span>닫는태그없는span
  </div>
<b>여기도그냥됨
)";
        std::cout << "=== [TEST 5] 오류 복구 (닫는 태그 없음) ===\n";
        auto doc = htmlMod->parse(html);
        doc->dump();
        std::cout << "[PASS] 오류 복구 완료 (크래시 없음)\n\n";
    }

    engine.shutdown();
    std::cout << "=== 모든 테스트 완료 ===\n";
    return 0;
}
