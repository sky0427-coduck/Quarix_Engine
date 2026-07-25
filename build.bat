@echo off
:: ============================================================
:: Quarix Engine - MinGW 빌드 스크립트 (Windows)
:: 실행: C:\...\Quarix\ 에서 build.bat 실행
:: ============================================================
setlocal

set SRC_DIR=%~dp0
set OUT_DIR=%SRC_DIR%build
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

echo [Quarix] Building...

set QUARIX_SRCS="%SRC_DIR%core\engine.cpp" ^
  "%SRC_DIR%modules\html\dom\node.cpp" ^
  "%SRC_DIR%modules\html\tokenizer\html_tokenizer.cpp" ^
  "%SRC_DIR%modules\html\parser\html_parser.cpp" ^
  "%SRC_DIR%modules\css\tokenizer\css_tokenizer.cpp" ^
  "%SRC_DIR%modules\css\parser\css_om.cpp" ^
  "%SRC_DIR%modules\css\parser\css_parser.cpp" ^
  "%SRC_DIR%modules\css\cascade\css_cascade.cpp" ^
  "%SRC_DIR%modules\layout\layout_engine.cpp" ^
  "%SRC_DIR%modules\paint\painter.cpp" ^
  "%SRC_DIR%modules\js\lexer\js_lexer.cpp" ^
  "%SRC_DIR%modules\js\parser\js_parser.cpp" ^
  "%SRC_DIR%modules\js\runtime\js_value.cpp" ^
  "%SRC_DIR%modules\js\runtime\js_interpreter.cpp" ^
  "%SRC_DIR%modules\js\runtime\dom_bridge.cpp"

set BUILD_FAILED=0

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\test_mvp.cpp" -o "%OUT_DIR%\test_mvp.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\test_integration.cpp" -o "%OUT_DIR%\test_integration.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\css\test_css_parser.cpp" -o "%OUT_DIR%\test_css.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\html\test_html_parser.cpp" -o "%OUT_DIR%\test_html.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\js\test_js_interpreter.cpp" -o "%OUT_DIR%\test_js.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

g++ -std=c++17 -O2 -I"%SRC_DIR%" %QUARIX_SRCS% "%SRC_DIR%tests\js\test_dom_bridge.cpp" -o "%OUT_DIR%\test_dom.exe"
if %ERRORLEVEL% NEQ 0 set BUILD_FAILED=1

if %BUILD_FAILED% EQU 0 (
    echo [Quarix] Build OK: %OUT_DIR%\test_*.exe
    echo.
    "%OUT_DIR%\test_mvp.exe"
    "%OUT_DIR%\test_integration.exe"
    "%OUT_DIR%\test_css.exe"
    "%OUT_DIR%\test_html.exe"
    "%OUT_DIR%\test_js.exe"
    "%OUT_DIR%\test_dom.exe"
) else (
    echo [Quarix] Build FAILED
    exit /b 1
)
