cmake_minimum_required(VERSION 3.17)
project(Quarix CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── 소스 파일 목록 ─────────────────────────────────────────────
set(QUARIX_SOURCES
    core/engine.cpp

    modules/html/dom/node.cpp
    modules/html/tokenizer/html_tokenizer.cpp
    modules/html/parser/html_parser.cpp

    modules/css/tokenizer/css_tokenizer.cpp
    modules/css/parser/css_om.cpp
    modules/css/parser/css_parser.cpp
    modules/css/cascade/css_cascade.cpp

    modules/layout/layout_engine.cpp

    modules/paint/painter.cpp

    modules/js/lexer/js_lexer.cpp
    modules/js/parser/js_parser.cpp

    modules/js/runtime/js_value.cpp
    modules/js/runtime/js_interpreter.cpp
    modules/js/runtime/dom_bridge.cpp
)

# ── Quarix 정적 라이브러리 ────────────────────────────────────
add_library(quarix STATIC ${QUARIX_SOURCES})
target_include_directories(quarix PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# ── MSVC 설정 ────────────────────────────────────────────────
if(MSVC)
    target_compile_options(quarix PRIVATE /W3 /utf-8 /MP)
    # 경고를 오류로 처리하지 않음 (개발 단계)
else()
    target_compile_options(quarix PRIVATE -Wall -Wextra)
endif()

# ── 테스트 실행 파일 ─────────────────────────────────────────
option(QUARIX_BUILD_TESTS "Build test executables" ON)

if(QUARIX_BUILD_TESTS)
    add_executable(test_mvp tests/test_mvp.cpp)
    target_link_libraries(test_mvp quarix)

    add_executable(test_integration tests/test_integration.cpp)
    target_link_libraries(test_integration quarix)

    add_executable(test_css tests/css/test_css_parser.cpp)
    target_link_libraries(test_css quarix)

    add_executable(test_html tests/html/test_html_parser.cpp)
    target_link_libraries(test_html quarix)

    add_executable(test_js tests/js/test_js_interpreter.cpp)
    target_link_libraries(test_js quarix)

    add_executable(test_dom tests/js/test_dom_bridge.cpp)
    target_link_libraries(test_dom quarix)

    enable_testing()
    add_test(NAME mvp        COMMAND test_mvp)
    add_test(NAME integration COMMAND test_integration)
    add_test(NAME css        COMMAND test_css)
    add_test(NAME html       COMMAND test_html)
    add_test(NAME js         COMMAND test_js)
    add_test(NAME dom        COMMAND test_dom)
endif()
