#include "js_lexer.h"
#include <cctype>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

namespace Quarix::JS {

JsLexer::JsLexer(const std::string& src) : m_src(src) {}

char JsLexer::peek(size_t off) const { size_t i=m_pos+off; return i<m_src.size()?m_src[i]:'\0'; }
char JsLexer::advance() {
    if(m_pos>=m_src.size())return'\0';
    char c=m_src[m_pos++];
    if(c=='\n'){m_line++;m_col=1;}else{m_col++;}
    return c;
}
bool JsLexer::isEnd() const{return m_pos>=m_src.size();}
bool JsLexer::isIdentStart(char c)const{return std::isalpha((unsigned char)c)||c=='_'||c=='$'||(unsigned char)c>=0x80;}
bool JsLexer::isIdentCont(char c) const{return std::isalnum((unsigned char)c)||c=='_'||c=='$'||(unsigned char)c>=0x80;}

void JsLexer::skipWhitespaceAndComments(){
    m_hadNl=false;
    while(!isEnd()){
        char c=peek();
        if(c=='\n'||c=='\r'){m_hadNl=true;if(c=='\r'&&peek(1)=='\n')advance();advance();continue;}
        if(c==' '||c=='\t'||c=='\f'||c=='\v'){advance();continue;}
        if(c=='/'&&peek(1)=='/'){advance();advance();while(!isEnd()&&peek()!='\n'&&peek()!='\r')advance();continue;}
        if(c=='/'&&peek(1)=='*'){advance();advance();while(!isEnd()){if(peek(0)=='*'&&peek(1)=='/'){advance();advance();break;}if(peek()=='\n'||peek()=='\r')m_hadNl=true;advance();}continue;}
        break;
    }
}

JsToken JsLexer::makeToken(JsTkKind k,std::string v){JsToken t;t.kind=k;t.value=std::move(v);t.line=m_line;t.col=m_col;t.hadNewlineBefore=m_hadNl;return t;}

JsTkKind JsLexer::identToKeyword(const std::string& n){
    using K=JsTkKind;
    static const std::unordered_map<std::string,JsTkKind> kw={
        {"break",K::KW_break},{"case",K::KW_case},{"catch",K::KW_catch},{"class",K::KW_class},{"const",K::KW_const},
        {"continue",K::KW_continue},{"debugger",K::KW_debugger},{"default",K::KW_default},{"delete",K::KW_delete},{"do",K::KW_do},
        {"else",K::KW_else},{"export",K::KW_export},{"extends",K::KW_extends},{"false",K::KW_false},{"finally",K::KW_finally},
        {"for",K::KW_for},{"function",K::KW_function},{"if",K::KW_if},{"import",K::KW_import},{"in",K::KW_in},
        {"instanceof",K::KW_instanceof},{"new",K::KW_new},{"null",K::KW_null},{"return",K::KW_return},{"super",K::KW_super},
        {"switch",K::KW_switch},{"this",K::KW_this},{"throw",K::KW_throw},{"true",K::KW_true},{"try",K::KW_try},
        {"typeof",K::KW_typeof},{"var",K::KW_var},{"void",K::KW_void},{"while",K::KW_while},{"with",K::KW_with},
        {"let",K::KW_let},{"of",K::KW_of},{"static",K::KW_static},{"yield",K::KW_yield},
        {"async",K::KW_async},{"await",K::KW_await},{"from",K::KW_from},{"as",K::KW_as},
        {"get",K::KW_get},{"set",K::KW_set},{"meta",K::KW_meta},{"target",K::KW_target},
        {"using",K::KW_using},{"accessor",K::KW_accessor},{"override",K::KW_override},
    };
    auto it=kw.find(n);return it!=kw.end()?it->second:JsTkKind::Identifier;
}

std::string JsLexer::cpToUtf8(uint32_t cp){
    std::string s;
    if(cp==0||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF))cp=0xFFFD;
    if(cp<0x80){s+=(char)cp;}
    else if(cp<0x800){s+=(char)(0xC0|(cp>>6));s+=(char)(0x80|(cp&0x3F));}
    else if(cp<0x10000){s+=(char)(0xE0|(cp>>12));s+=(char)(0x80|((cp>>6)&0x3F));s+=(char)(0x80|(cp&0x3F));}
    else{s+=(char)(0xF0|(cp>>18));s+=(char)(0x80|((cp>>12)&0x3F));s+=(char)(0x80|((cp>>6)&0x3F));s+=(char)(0x80|(cp&0x3F));}
    return s;
}

std::string JsLexer::decodeUnicodeEscape(){
    if(peek()=='{'){advance();std::string hex;while(!isEnd()&&peek()!='}')hex+=advance();if(!isEnd())advance();return cpToUtf8((uint32_t)std::stoul(hex,nullptr,16));}
    std::string hex;for(int i=0;i<4&&!isEnd();++i)hex+=advance();return cpToUtf8((uint32_t)std::stoul(hex,nullptr,16));
}

std::string JsLexer::decodeEscape(bool){
    if(isEnd())return"";char c=advance();
    switch(c){
    case'n':return"\n";case'r':return"\r";case't':return"\t";case'b':return"\b";case'f':return"\f";case'v':return"\v";
    case'0':return"\0";case'\\':return"\\";case'\'':return"'";case'"':return"\"";case'`':return"`";case'$':return"$";
    case'u':return decodeUnicodeEscape();
    case'x':{std::string hex;for(int i=0;i<2&&!isEnd();++i)hex+=advance();return cpToUtf8((uint32_t)std::stoul(hex,nullptr,16));}
    case'\n':case'\r':return"";
    default:return std::string(1,c);
    }
}

JsToken JsLexer::readIdentOrKeyword(){
    std::string name;
    while(!isEnd()){if(peek()=='\\'&&peek(1)=='u'){advance();advance();name+=decodeUnicodeEscape();}else if(isIdentCont(peek())){name+=advance();}else break;}
    return makeToken(identToKeyword(name),name);
}

JsToken JsLexer::readNumber(){
    std::string raw;bool isBigInt=false;
    if(peek()=='0'){
        raw+=advance();char next=peek();
        if(next=='x'||next=='X'){raw+=advance();while(!isEnd()&&(std::isxdigit((unsigned char)peek())||peek()=='_'))if(peek()!='_')raw+=advance();else advance();if(!isEnd()&&peek()=='n'){advance();isBigInt=true;}auto tok=makeToken(isBigInt?JsTkKind::BigInt:JsTkKind::Number,raw);tok.number=(double)std::stoull(raw.substr(2),nullptr,16);return tok;}
        if(next=='o'||next=='O'){raw+=advance();while(!isEnd()&&((peek()>='0'&&peek()<='7')||peek()=='_'))if(peek()!='_')raw+=advance();else advance();if(!isEnd()&&peek()=='n'){advance();isBigInt=true;}auto tok=makeToken(isBigInt?JsTkKind::BigInt:JsTkKind::Number,raw);tok.number=(double)std::stoull(raw.substr(2),nullptr,8);return tok;}
        if(next=='b'||next=='B'){raw+=advance();while(!isEnd()&&(peek()=='0'||peek()=='1'||peek()=='_'))if(peek()!='_')raw+=advance();else advance();if(!isEnd()&&peek()=='n'){advance();isBigInt=true;}auto tok=makeToken(isBigInt?JsTkKind::BigInt:JsTkKind::Number,raw);tok.number=(double)std::stoull(raw.substr(2),nullptr,2);return tok;}
    }
    while(!isEnd()&&(std::isdigit((unsigned char)peek())||peek()=='_'))if(peek()!='_')raw+=advance();else advance();
    if(!isEnd()&&peek()=='.'&&std::isdigit((unsigned char)peek(1))){raw+=advance();while(!isEnd()&&(std::isdigit((unsigned char)peek())||peek()=='_'))if(peek()!='_')raw+=advance();else advance();}
    if(!isEnd()&&(peek()=='e'||peek()=='E')){raw+=advance();if(!isEnd()&&(peek()=='+'||peek()=='-'))raw+=advance();while(!isEnd()&&std::isdigit((unsigned char)peek()))raw+=advance();}
    if(!isEnd()&&peek()=='n'){advance();isBigInt=true;}
    auto tok=makeToken(isBigInt?JsTkKind::BigInt:JsTkKind::Number,raw);
    if(!isBigInt){try{tok.number=std::stod(raw);}catch(...){tok.number=0;}}
    return tok;
}

JsToken JsLexer::readString(char quote){
    std::string content;
    while(!isEnd()){char c=peek();if(c==quote){advance();break;}if(c=='\\'){advance();content+=decodeEscape(false);}else if(c=='\n'||c=='\r')break;else content+=advance();}
    return makeToken(JsTkKind::String,content);
}

JsToken JsLexer::readTemplateLiteral(){return readTemplateChunk(true);}

JsToken JsLexer::readTemplateChunk(bool isHead){
    std::string content;
    while(!isEnd()){
        char c=peek();
        if(c=='`'){advance();return makeToken(isHead?JsTkKind::TemplateNoSub:JsTkKind::TemplateTail,content);}
        if(c=='$'&&peek(1)=='{'){advance();advance();m_tmplBraceStack.push_back(m_braceDepth);return makeToken(isHead?JsTkKind::TemplateHead:JsTkKind::TemplateMiddle,content);}
        if(c=='\\'){advance();content+=decodeEscape(true);}
        else if(c=='\n'||c=='\r'){if(c=='\r'&&peek(1)=='\n')advance();content+='\n';advance();}
        else content+=advance();
    }
    return makeToken(isHead?JsTkKind::TemplateNoSub:JsTkKind::TemplateTail,content);
}

JsToken JsLexer::readRegex(){
    std::string body;bool inClass=false;
    while(!isEnd()){char c=peek();if(c=='\\'&&peek(1)!='\n'){body+=advance();body+=advance();continue;}if(c=='['){inClass=true;body+=advance();continue;}if(c==']'){inClass=false;body+=advance();continue;}if(c=='/'&&!inClass){advance();break;}if(c=='\n'||c=='\r')break;body+=advance();}
    std::string flags;while(!isEnd()&&std::isalpha((unsigned char)peek()))flags+=advance();
    return makeToken(JsTkKind::Regex,body+"/"+flags);
}

JsToken JsLexer::readPrivateOrHashbang(){
    if(peek()=='!'){while(!isEnd()&&peek()!='\n'&&peek()!='\r')advance();skipWhitespaceAndComments();return nextToken();}
    std::string name;while(!isEnd()&&isIdentCont(peek()))name+=advance();
    return makeToken(JsTkKind::PrivateName,name);
}

static JsToken makePunct(JsTkKind k,const char* v,uint32_t line,uint32_t col,bool nl){JsToken t;t.kind=k;t.value=v;t.line=line;t.col=col;t.hadNewlineBefore=nl;return t;}

JsToken JsLexer::nextToken(){
    skipWhitespaceAndComments();
    if(isEnd()){auto t=makeToken(JsTkKind::EndOfFile);m_prevWasValue=false;return t;}
    uint32_t tokLine=m_line,tokCol=m_col;char c=peek();
    // 템플릿 재진입
    if(c=='}'&&!m_tmplBraceStack.empty()&&m_braceDepth==m_tmplBraceStack.back()){
        m_tmplBraceStack.pop_back();advance();auto tok=readTemplateChunk(false);tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;
        m_prevWasValue=(tok.kind==JsTkKind::TemplateTail||tok.kind==JsTkKind::TemplateNoSub);return tok;}
    if(c=='#'){advance();auto tok=readPrivateOrHashbang();tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=(tok.kind==JsTkKind::PrivateName);return tok;}
    if(isIdentStart(c)||(c=='\\'&&peek(1)=='u')){auto tok=readIdentOrKeyword();tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=(tok.kind==JsTkKind::Identifier||tok.kind==JsTkKind::KW_this||tok.kind==JsTkKind::KW_null||tok.kind==JsTkKind::KW_true||tok.kind==JsTkKind::KW_false||tok.kind==JsTkKind::KW_super);return tok;}
    if(std::isdigit((unsigned char)c)||(c=='.'&&std::isdigit((unsigned char)peek(1)))){auto tok=readNumber();tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=true;return tok;}
    if(c=='"'||c=='\''){advance();auto tok=readString(c);tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=true;return tok;}
    if(c=='`'){advance();auto tok=readTemplateLiteral();tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=(tok.kind==JsTkKind::TemplateNoSub);return tok;}
    advance();
    auto mk=[&](JsTkKind k,const char* v)->JsToken{return makePunct(k,v,tokLine,tokCol,m_hadNl);};
    JsToken tok;bool isValue=false;
    switch(c){
    case'(':tok=mk(JsTkKind::LParen,"(");break;case')':tok=mk(JsTkKind::RParen,")");isValue=true;break;
    case'[':tok=mk(JsTkKind::LBracket,"[");break;case']':tok=mk(JsTkKind::RBracket,"]");isValue=true;break;
    case'{':m_braceDepth++;tok=mk(JsTkKind::LBrace,"{");break;
    case'}':m_braceDepth--;tok=mk(JsTkKind::RBrace,"}");isValue=true;break;
    case';':tok=mk(JsTkKind::Semicolon,";");break;case',':tok=mk(JsTkKind::Comma,",");break;
    case'~':tok=mk(JsTkKind::Tilde,"~");break;case'@':tok=mk(JsTkKind::At,"@");break;
    case'.':
        if(peek(0)=='.'&&peek(1)=='.'){advance();advance();tok=mk(JsTkKind::DotDotDot,"...");}
        else if(std::isdigit((unsigned char)peek())){m_pos--;m_col--;auto n=readNumber();n.line=tokLine;n.col=tokCol;n.hadNewlineBefore=m_hadNl;m_prevWasValue=true;return n;}
        else tok=mk(JsTkKind::Dot,".");break;
    case'?':
        if(peek()=='?'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::QuestionQuestionEq,"?"  "?=");}else tok=mk(JsTkKind::QuestionQuestion,"??");}
        else if(peek()=='.'){advance();tok=mk(JsTkKind::QuestionDot,"?.");}
        else tok=mk(JsTkKind::Question,"?");break;
    case':':tok=mk(JsTkKind::Colon,":");break;
    case'!':if(peek()=='='){advance();if(peek()=='='){advance();tok=mk(JsTkKind::NotEqEq,"!==");}else tok=mk(JsTkKind::NotEq,"!=");}else tok=mk(JsTkKind::Bang,"!");break;
    case'=':if(peek()=='='){advance();if(peek()=='='){advance();tok=mk(JsTkKind::EqEqEq,"===");}else tok=mk(JsTkKind::EqEq,"==");}else if(peek()=='>'){advance();tok=mk(JsTkKind::Arrow,"=>");}else tok=mk(JsTkKind::Eq,"=");break;
    case'+':if(peek()=='+'){advance();tok=mk(JsTkKind::PlusPlus,"++");isValue=true;}else if(peek()=='='){advance();tok=mk(JsTkKind::PlusEq,"+=");}else tok=mk(JsTkKind::Plus,"+");break;
    case'-':if(peek()=='-'){advance();tok=mk(JsTkKind::MinusMinus,"--");isValue=true;}else if(peek()=='='){advance();tok=mk(JsTkKind::MinusEq,"-=");}else tok=mk(JsTkKind::Minus,"-");break;
    case'*':if(peek()=='*'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::StarStarEq,"**=");}else tok=mk(JsTkKind::StarStar,"**");}else if(peek()=='='){advance();tok=mk(JsTkKind::StarEq,"*=");}else tok=mk(JsTkKind::Star,"*");break;
    case'/':if(canStartRegex()){tok=readRegex();tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;m_prevWasValue=true;return tok;}if(peek()=='='){advance();tok=mk(JsTkKind::SlashEq,"/=");}else tok=mk(JsTkKind::Slash,"/");break;
    case'%':if(peek()=='='){advance();tok=mk(JsTkKind::PercentEq,"%=");}else tok=mk(JsTkKind::Percent,"%");break;
    case'&':if(peek()=='&'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::AmpAmpEq,"&&=");}else tok=mk(JsTkKind::AmpAmp,"&&");}else if(peek()=='='){advance();tok=mk(JsTkKind::AmpEq,"&=");}else tok=mk(JsTkKind::Amp,"&");break;
    case'|':if(peek()=='|'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::PipePipeEq,"||=");}else tok=mk(JsTkKind::PipePipe,"||");}else if(peek()=='='){advance();tok=mk(JsTkKind::PipeEq,"|=");}else tok=mk(JsTkKind::Pipe,"|");break;
    case'^':if(peek()=='='){advance();tok=mk(JsTkKind::CaretEq,"^=");}else tok=mk(JsTkKind::Caret,"^");break;
    case'<':if(peek()=='<'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::LShiftEq,"<<=");}else tok=mk(JsTkKind::LShift,"<<");}else if(peek()=='='){advance();tok=mk(JsTkKind::LtEq,"<=");}else tok=mk(JsTkKind::Lt,"<");break;
    case'>':if(peek()=='>'){advance();if(peek()=='>'){advance();if(peek()=='='){advance();tok=mk(JsTkKind::URShiftEq,">>>=");}else tok=mk(JsTkKind::URShift,">>>");}else if(peek()=='='){advance();tok=mk(JsTkKind::RShiftEq,">>=");}else tok=mk(JsTkKind::RShift,">>");}else if(peek()=='='){advance();tok=mk(JsTkKind::GtEq,">=");}else tok=mk(JsTkKind::Gt,">");break;
    default:{char buf[2]={c,0};tok=mk(JsTkKind::Illegal,buf);}break;
    }
    m_prevWasValue=isValue||tok.kind==JsTkKind::RParen||tok.kind==JsTkKind::RBracket||tok.kind==JsTkKind::RBrace;
    tok.line=tokLine;tok.col=tokCol;tok.hadNewlineBefore=m_hadNl;return tok;
}

std::vector<JsToken> JsLexer::tokenize(){
    std::vector<JsToken> result;
    while(true){auto tok=nextToken();result.push_back(tok);if(tok.kind==JsTkKind::EndOfFile)break;}
    return result;
}

} // namespace Quarix::JS
