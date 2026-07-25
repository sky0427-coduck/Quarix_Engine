#pragma once
#include <string>
#include <vector>
#include <cstdint>

// ============================================================
// Quarix JS Module - Lexer  (ECMAScript 2024 / ES15)
// 지원: 예약어/컨텍스트 키워드, 숫자(hex/oct/bin/BigInt/_구분자),
//       문자열(\uXXXX \u{} \xXX), 템플릿 리터럴(중첩), 정규식,
//       private #name, hashbang #!, ES2024 전체 연산자, ASI 줄바꿈 플래그
// ============================================================

namespace Quarix::JS {

enum class JsTkKind {
    Number, String, BigInt, Regex,
    TemplateNoSub, TemplateHead, TemplateMiddle, TemplateTail,
    Identifier, PrivateName,

    KW_break, KW_case, KW_catch, KW_class, KW_const,
    KW_continue, KW_debugger, KW_default, KW_delete, KW_do,
    KW_else, KW_export, KW_extends, KW_false, KW_finally,
    KW_for, KW_function, KW_if, KW_import, KW_in,
    KW_instanceof, KW_new, KW_null, KW_return, KW_super,
    KW_switch, KW_this, KW_throw, KW_true, KW_try,
    KW_typeof, KW_var, KW_void, KW_while, KW_with,

    KW_let, KW_of, KW_static, KW_yield,
    KW_async, KW_await, KW_from, KW_as,
    KW_get, KW_set, KW_meta, KW_target,
    KW_using, KW_accessor, KW_override,

    LParen, RParen, LBrace, RBrace, LBracket, RBracket,
    Dot, DotDotDot, Semicolon, Comma, Colon,
    Question, QuestionDot, Arrow, At,

    Lt, Gt, LtEq, GtEq, EqEq, NotEq, EqEqEq, NotEqEq,
    Plus, Minus, Star, StarStar, Slash, Percent, PlusPlus, MinusMinus,
    LShift, RShift, URShift, Amp, Pipe, Caret, Tilde,
    AmpAmp, PipePipe, QuestionQuestion, Bang,

    Eq, PlusEq, MinusEq, StarEq, StarStarEq, SlashEq, PercentEq,
    LShiftEq, RShiftEq, URShiftEq, AmpEq, PipeEq, CaretEq,
    AmpAmpEq, PipePipeEq, QuestionQuestionEq,

    EndOfFile, Illegal
};

struct JsToken {
    JsTkKind    kind   = JsTkKind::Illegal;
    std::string value;
    double      number = 0.0;
    uint32_t    line   = 1;
    uint32_t    col    = 1;
    bool        hadNewlineBefore = false;
};

class JsLexer {
public:
    explicit JsLexer(const std::string& src);
    JsToken nextToken();
    std::vector<JsToken> tokenize();

private:
    std::string      m_src;
    size_t           m_pos  = 0;
    uint32_t         m_line = 1;
    uint32_t         m_col  = 1;
    std::vector<int> m_tmplBraceStack;
    int              m_braceDepth   = 0;
    bool             m_prevWasValue = false;
    bool             m_hadNl        = false;

    char    peek(size_t off=0) const;
    char    advance();
    bool    isEnd() const;
    void    skipWhitespaceAndComments();
    JsToken makeToken(JsTkKind k, std::string v={});

    JsToken readIdentOrKeyword();
    JsToken readNumber();
    JsToken readString(char quote);
    JsToken readTemplateLiteral();
    JsToken readTemplateChunk(bool isHead);
    JsToken readRegex();
    JsToken readPrivateOrHashbang();

    std::string decodeEscape(bool inTemplate=false);
    std::string decodeUnicodeEscape();
    static std::string cpToUtf8(uint32_t cp);

    bool isIdentStart(char c) const;
    bool isIdentCont(char c)  const;
    bool canStartRegex() const { return !m_prevWasValue; }
    static JsTkKind identToKeyword(const std::string& name);
};

} // namespace Quarix::JS
