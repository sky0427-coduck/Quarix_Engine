#pragma once
#include "../lexer/js_lexer.h"
#include "js_ast.h"
#include <string>
#include <vector>
#include <functional>

// ============================================================
// Quarix JS Module - Parser (Pratt / Recursive-Descent)
// ES2024: async/await, generator, class fields, private #fields,
// using, optional chaining, nullish coalescing, import.meta,
// destructuring, for-await-of, top-level await (module), ASI
// ============================================================

namespace Quarix::JS {

struct ParseError {
    std::string message;
    uint32_t    line;
    uint32_t    col;
};

class JsParser {
public:
    AstPtr parse(const std::string& src, bool isModule = false);
    const std::vector<ParseError>& errors() const { return m_errors; }
    bool hasErrors() const { return !m_errors.empty(); }

private:
    std::vector<JsToken>    m_tokens;
    size_t                  m_pos = 0;
    std::vector<ParseError> m_errors;

    bool m_inFunction=false, m_inGenerator=false, m_inAsync=false;
    bool m_inClass=false,    m_strict=false;

    const JsToken& cur(size_t off=0) const;
    bool   check(JsTkKind k) const;
    bool   checkAny(std::initializer_list<JsTkKind> ks) const;
    const JsToken& advance();
    bool   eat(JsTkKind k);
    void   expect(JsTkKind k, const char* msg=nullptr);
    SrcLoc loc() const;
    bool   tryEatSemi();
    void   error(const char* msg);
    void   errorRecover();

    AstPtr parseProgram(bool isModule);
    AstPtr parseStatement();
    AstPtr parseBlockStatement();
    AstPtr parseVarDecl(const std::string& kind);
    AstPtr parseIfStatement();
    AstPtr parseWhileStatement();
    AstPtr parseDoWhileStatement();
    AstPtr parseForStatement();
    AstPtr parseReturnStatement();
    AstPtr parseThrowStatement();
    AstPtr parseTryStatement();
    AstPtr parseSwitchStatement();
    AstPtr parseBreakContinue(bool isBreak);
    AstPtr parseLabeledOrExprStmt();
    AstPtr parseWithStatement();
    AstPtr parseImportDecl();
    AstPtr parseExportDecl();
    AstPtr parseClassDecl(bool allowExpr=false);
    AstPtr parseClassBody();

    AstPtr parseExpr(int minBP=0);
    AstPtr parseAssignExpr();
    AstPtr parseUnaryExpr();
    AstPtr parseUpdateExpr();
    AstPtr parseCallOrMember(AstPtr callee, bool inNew=false);
    AstPtr parsePrimaryExpr();
    AstPtr parseArrowOrParenExpr();
    AstPtr parseFunctionExpr(bool isAsync, bool isStar);
    AstPtr parseTemplateLiteral(AstPtr tag=nullptr);
    AstPtr parseArrayExpr();
    AstPtr parseObjectExpr();

    AstPtr parsePattern();
    AstPtr parseArrayPattern();
    AstPtr parseObjectPattern();
    AstList parseParams();

    struct BpPair { int left; int right; };
    static BpPair infixBP(JsTkKind k);
    static bool   isAssignOp(JsTkKind k);
    static std::string tokenToOp(JsTkKind k);
};

} // namespace Quarix::JS
