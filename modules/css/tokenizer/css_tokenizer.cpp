#include "css_tokenizer.h"
#include <cctype>
#include <cstdint>
#include <stdexcept>

namespace Quarix::CSS {

    CssTokenizer::CssTokenizer(const std::string& input) : m_input(input), m_pos(0) {}
    char CssTokenizer::peek(size_t offset) const { size_t idx=m_pos+offset; return idx<m_input.size()?m_input[idx]:'\0'; }
    char CssTokenizer::advance() { return m_pos<m_input.size()?m_input[m_pos++]:'\0'; }
    bool CssTokenizer::isEnd() const { return m_pos>=m_input.size(); }
    bool CssTokenizer::isIdentStart(char c) const { return std::isalpha((unsigned char)c)||c=='_'||c=='-'||(unsigned char)c>=0x80; }
    bool CssTokenizer::isIdentChar(char c)  const { return std::isalnum((unsigned char)c)||c=='_'||c=='-'||(unsigned char)c>=0x80; }
    bool CssTokenizer::isDigit(char c)      const { return c>='0'&&c<='9'; }
    bool CssTokenizer::wouldStartEscape()   const { return peek()=='\\' && peek(1)!='\n' && peek(1)!='\0'; }

    std::string CssTokenizer::consumeEscape() {
        advance();
        if (isEnd()) return "";
        if (std::isxdigit((unsigned char)peek())) {
            std::string hex;
            for (int i=0; i<6&&!isEnd()&&std::isxdigit((unsigned char)peek()); ++i) hex+=advance();
            if (!isEnd()&&std::isspace((unsigned char)peek())) advance();
            uint32_t cp=(uint32_t)std::stoul(hex,nullptr,16);
            if (cp==0||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF)) cp=0xFFFD;
            std::string out;
            if      (cp<0x80)    { out+=(char)cp; }
            else if (cp<0x800)   { out+=(char)(0xC0|(cp>>6)); out+=(char)(0x80|(cp&0x3F)); }
            else if (cp<0x10000) { out+=(char)(0xE0|(cp>>12)); out+=(char)(0x80|((cp>>6)&0x3F)); out+=(char)(0x80|(cp&0x3F)); }
            else { out+=(char)(0xF0|(cp>>18)); out+=(char)(0x80|((cp>>12)&0x3F)); out+=(char)(0x80|((cp>>6)&0x3F)); out+=(char)(0x80|(cp&0x3F)); }
            return out;
        }
        std::string out; out+=advance(); return out;
    }

    CssToken CssTokenizer::readWhitespace() { std::string ws; while(!isEnd()&&std::isspace((unsigned char)peek())) ws+=advance(); return {CssTokenKind::Whitespace,ws}; }

    CssToken CssTokenizer::readIdent() {
        std::string val;
        if (peek(0)=='-'&&peek(1)=='-') { val+=advance(); val+=advance(); }
        else if (peek(0)=='-'&&(isIdentStart(peek(1))||peek(1)=='\\')) { val+=advance(); }
        while (!isEnd()&&(isIdentChar(peek())||wouldStartEscape())) {
            if (peek()=='\\') val+=consumeEscape(); else val+=advance();
        }
        if (val=="url"&&peek()=='(') { advance(); return readUrl(); }
        return {CssTokenKind::Ident,val};
    }

    CssToken CssTokenizer::readUrl() {
        while (!isEnd()&&std::isspace((unsigned char)peek())) advance();
        std::string url; char q=peek();
        if (q=='"'||q=='\'') { advance(); while(!isEnd()&&peek()!=q){ if(peek()=='\\') url+=consumeEscape(); else url+=advance(); } if(!isEnd()) advance(); }
        else { while(!isEnd()&&peek()!=')'&&!std::isspace((unsigned char)peek())){ if(peek()=='\\') url+=consumeEscape(); else url+=advance(); } }
        while (!isEnd()&&std::isspace((unsigned char)peek())) advance();
        if (!isEnd()&&peek()==')') advance();
        return {CssTokenKind::Url,url};
    }

    CssToken CssTokenizer::readString(char quote) {
        std::string val;
        while (!isEnd()&&peek()!=quote) {
            if (peek()=='\\') { if(peek(1)=='\n'){advance();advance();} else if(wouldStartEscape()) val+=consumeEscape(); else advance(); }
            else val+=advance();
        }
        if (!isEnd()) advance();
        return {CssTokenKind::String,val};
    }

    CssToken CssTokenizer::readNumber() {
        std::string raw;
        if (peek()=='+'||peek()=='-') raw+=advance();
        while (!isEnd()&&isDigit(peek())) raw+=advance();
        if (!isEnd()&&peek()=='.') { raw+=advance(); while(!isEnd()&&isDigit(peek())) raw+=advance(); }
        if (!isEnd()&&(peek()=='e'||peek()=='E')) { char e=advance(); raw+=e; if(!isEnd()&&(peek()=='+'||peek()=='-')) raw+=advance(); while(!isEnd()&&isDigit(peek())) raw+=advance(); }
        double num=std::stod(raw);
        if (!isEnd()&&peek()=='%') { advance(); return {CssTokenKind::Percentage,raw+"%",num}; }
        if (!isEnd()&&isIdentStart(peek())) { std::string unit; while(!isEnd()&&isIdentChar(peek())) unit+=advance(); CssToken tok; tok.kind=CssTokenKind::Dimension; tok.value=raw+unit; tok.number=num; tok.unit=unit; return tok; }
        return {CssTokenKind::Number,raw,num};
    }

    CssToken CssTokenizer::readHash() { std::string val; while(!isEnd()&&(isIdentChar(peek())||isDigit(peek())||wouldStartEscape())){ if(peek()=='\\') val+=consumeEscape(); else val+=advance(); } return {CssTokenKind::Hash,val}; }
    CssToken CssTokenizer::readAtKeyword() { std::string val; while(!isEnd()&&(isIdentChar(peek())||wouldStartEscape())){ if(peek()=='\\') val+=consumeEscape(); else val+=advance(); } return {CssTokenKind::AtKeyword,val}; }

    std::vector<CssToken> CssTokenizer::tokenize() {
        std::vector<CssToken> tokens;
        bool pendingWs=false;
        auto push=[&](CssToken tok){ tok.hadWhitespaceBefore=pendingWs; pendingWs=false; tokens.push_back(std::move(tok)); };
        while (!isEnd()) {
            char c=peek();
            if (std::isspace((unsigned char)c)) { readWhitespace(); pendingWs=true; continue; }
            if (c=='/'&&peek(1)=='*') { m_pos+=2; while(!isEnd()&&!(peek(0)=='*'&&peek(1)=='/')) advance(); if(!isEnd()) m_pos+=2; pendingWs=true; continue; }
            if (c=='\\'&&wouldStartEscape()) { push(readIdent()); continue; }
            advance();
            switch (c) {
            case '{': push({CssTokenKind::LBrace,"{"}); break;
            case '}': push({CssTokenKind::RBrace,"}"}); break;
            case '(': push({CssTokenKind::LParen,"("}); break;
            case ')': push({CssTokenKind::RParen,")"}); break;
            case '[': push({CssTokenKind::LBracket,"["}); break;
            case ']': push({CssTokenKind::RBracket,"]"}); break;
            case ':': push({CssTokenKind::Colon,":"}); break;
            case ';': push({CssTokenKind::Semicolon,";"}); break;
            case ',': push({CssTokenKind::Comma,","}); break;
            case '"': push(readString('"')); break;
            case '\'':push(readString('\'')); break;
            case '#': push(readHash()); break;
            case '@': push(readAtKeyword()); break;
            case '<': if(peek(0)=='!'&&peek(1)=='-'&&peek(2)=='-'){m_pos+=3;push({CssTokenKind::CDO,"<!--"});} else push({CssTokenKind::Delim,"<"}); break;
            case '-':
                if (peek(0)=='-'&&peek(1)=='>'){m_pos+=2;push({CssTokenKind::CDC,"-->"});}
                else if(isDigit(peek())||(peek()=='.'&&isDigit(peek(1)))){m_pos--;push(readNumber());}
                else if(isIdentStart(peek())||peek()=='\\'||(peek()=='-')){m_pos--;push(readIdent());}
                else push({CssTokenKind::Delim,"-"}); break;
            case '+': if(isDigit(peek())||(peek()=='.'&&isDigit(peek(1)))){m_pos--;push(readNumber());} else push({CssTokenKind::Delim,"+"}); break;
            case '.': if(isDigit(peek())){m_pos--;push(readNumber());} else push({CssTokenKind::Delim,"."}); break;
            default:
                if(isDigit(c)){m_pos--;push(readNumber());}
                else if(isIdentStart(c)){m_pos--;push(readIdent());}
                else push({CssTokenKind::Delim,std::string(1,c)});
                break;
            }
        }
        CssToken eof{CssTokenKind::EndOfFile,""}; eof.hadWhitespaceBefore=pendingWs; tokens.push_back(eof);
        return tokens;
    }

} // namespace Quarix::CSS
