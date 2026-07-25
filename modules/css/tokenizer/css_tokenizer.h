#pragma once
#include <string>
#include <vector>

// ============================================================
// Quarix CSS Module - Tokenizer
// CSS Syntax Level 3 + escape sequences (CSS Syntax §4.3.7)
// ============================================================

namespace Quarix::CSS {

    enum class CssTokenKind {
        Ident, AtKeyword, String, Hash,
        Number, Percentage, Dimension, Url,
        Delim, Colon, Semicolon, Comma, Whitespace,
        CDO, CDC,
        LBrace, RBrace, LParen, RParen, LBracket, RBracket,
        EndOfFile
    };

    struct CssToken {
        CssTokenKind kind;
        std::string  value;
        double       number = 0.0;
        std::string  unit;
        bool         hadWhitespaceBefore = false;
    };

    class CssTokenizer {
    public:
        explicit CssTokenizer(const std::string& input);
        std::vector<CssToken> tokenize();

    private:
        std::string m_input;
        size_t      m_pos = 0;

        char    peek(size_t offset = 0) const;
        char    advance();
        bool    isEnd() const;
        void    skipWhitespace();

        CssToken readIdent();
        CssToken readString(char quote);
        CssToken readNumber();
        CssToken readHash();
        CssToken readUrl();
        CssToken readAtKeyword();
        CssToken readWhitespace();

        std::string consumeEscape();
        bool        wouldStartEscape() const;

        bool isIdentStart(char c) const;
        bool isIdentChar(char c)  const;
        bool isDigit(char c)      const;
    };

} // namespace Quarix::CSS
