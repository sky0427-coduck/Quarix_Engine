#include "css_parser.h"
#include <cctype>
#include <algorithm>
#include <unordered_map>
#include <cmath>

namespace Quarix::CSS {

    static std::string toLowerStr(const std::string& s) {
        std::string out=s; for(char&c:out)c=(char)std::tolower((unsigned char)c); return out;
    }
    static std::string trimStr(const std::string& s) {
        size_t a=s.find_first_not_of(" \t\n\r\f\v");
        if(a==std::string::npos)return "";
        size_t b=s.find_last_not_of(" \t\n\r\f\v");
        return s.substr(a,b-a+1);
    }

    const CssToken& CssParser::cur() const { if(m_pos<m_tokens.size())return m_tokens[m_pos]; return m_tokens.back(); }
    const CssToken& CssParser::peekTok(size_t offset) const { size_t idx=m_pos+offset; if(idx<m_tokens.size())return m_tokens[idx]; return m_tokens.back(); }
    bool CssParser::isEnd() const { return m_pos>=m_tokens.size()||m_tokens[m_pos].kind==CssTokenKind::EndOfFile; }
    const CssToken& CssParser::advanceTok() { const CssToken&t=cur(); if(m_pos<m_tokens.size())m_pos++; return t; }
    bool CssParser::check(CssTokenKind kind) const { return m_pos<m_tokens.size()&&m_tokens[m_pos].kind==kind; }
    void CssParser::skipWs() { while(check(CssTokenKind::Whitespace))advanceTok(); }

    std::string CssParser::stringifyRange(const std::vector<CssToken>& toks, size_t start, size_t end) const {
        std::string out;
        for(size_t i=start;i<end&&i<toks.size();++i){
            const auto&t=toks[i]; if(t.kind==CssTokenKind::Whitespace)continue;
            if(!out.empty()&&t.hadWhitespaceBefore)out+=' ';
            switch(t.kind){
            case CssTokenKind::String:   out+='"'+t.value+'"'; break;
            case CssTokenKind::Hash:     out+='#'+t.value; break;
            case CssTokenKind::AtKeyword:out+='@'+t.value; break;
            case CssTokenKind::Url:      out+="url("+t.value+")"; break;
            default:                     out+=t.value; break;
            }
        }
        return out;
    }

    StyleSheet CssParser::parse(const std::string& css) {
        CssTokenizer tokenizer(css); m_tokens=tokenizer.tokenize(); m_pos=0;
        StyleSheet sheet; parseRuleList(sheet.rules,true); return sheet;
    }

    std::vector<CssDeclaration> CssParser::parseInlineDeclarations(const std::string& css) {
        CssTokenizer tokenizer(css); m_tokens=tokenizer.tokenize(); m_pos=0;
        std::vector<CssDeclaration> decls;
        skipWs();
        while(!isEnd()){
            skipWs(); if(isEnd())break;
            size_t start=m_pos; int depth=0; size_t i=m_pos;
            for(;i<m_tokens.size();++i){
                auto k=m_tokens[i].kind;
                if(k==CssTokenKind::LParen||k==CssTokenKind::LBracket)depth++;
                else if(k==CssTokenKind::RParen||k==CssTokenKind::RBracket)depth--;
                else if(k==CssTokenKind::Semicolon&&depth==0)break;
                else if(k==CssTokenKind::EndOfFile)break;
            }
            CssDeclaration d;
            if(parseDeclarationFromRange(m_tokens,start,i,d))decls.push_back(d);
            m_pos=(i<m_tokens.size()&&m_tokens[i].kind==CssTokenKind::Semicolon)?i+1:i;
            skipWs();
        }
        return decls;
    }

    void CssParser::parseRuleList(std::vector<CssRule>& out, bool) {
        skipWs();
        while(!isEnd()&&!check(CssTokenKind::RBrace)){
            skipWs(); if(isEnd()||check(CssTokenKind::RBrace))break;
            if(check(CssTokenKind::CDO)||check(CssTokenKind::CDC)){advanceTok();continue;}
            if(check(CssTokenKind::AtKeyword)){out.push_back(parseAtRule());skipWs();continue;}
            size_t start=m_pos; int depth=0; size_t i=m_pos; bool foundBrace=false;
            for(;i<m_tokens.size();++i){
                auto k=m_tokens[i].kind;
                if(k==CssTokenKind::LParen||k==CssTokenKind::LBracket)depth++;
                else if(k==CssTokenKind::RParen||k==CssTokenKind::RBracket)depth--;
                else if(k==CssTokenKind::LBrace){if(depth==0){foundBrace=true;break;}depth++;}
                else if(k==CssTokenKind::RBrace){if(depth==0)break;depth--;}
                else if(k==CssTokenKind::EndOfFile)break;
            }
            if(!foundBrace){m_pos=i;continue;}
            std::vector<CssToken> prelude(m_tokens.begin()+start,m_tokens.begin()+i);
            m_pos=i; out.push_back(parseQualifiedRuleFromPrelude(prelude)); skipWs();
        }
    }

    CssRule CssParser::parseAtRule() {
        std::string atName=cur().value; advanceTok(); skipWs();
        size_t preludeStart=m_pos; int depth=0; size_t i=m_pos; bool hasBlock=false;
        for(;i<m_tokens.size();++i){
            auto k=m_tokens[i].kind;
            if(k==CssTokenKind::LParen||k==CssTokenKind::LBracket)depth++;
            else if(k==CssTokenKind::RParen||k==CssTokenKind::RBracket)depth--;
            else if(k==CssTokenKind::LBrace){if(depth==0){hasBlock=true;break;}depth++;}
            else if(k==CssTokenKind::Semicolon&&depth==0)break;
            else if(k==CssTokenKind::RBrace&&depth==0)break;
            else if(k==CssTokenKind::EndOfFile)break;
        }
        std::vector<CssToken> prelude(m_tokens.begin()+preludeStart,m_tokens.begin()+i);
        m_pos=i;
        CssRule rule; rule.atName=toLowerStr(atName);
        rule.atCondition=trimStr(stringifyRange(prelude,0,prelude.size()));
        const std::string&n=rule.atName;
        if(n=="import")rule.kind=CssRule::Kind::AtImport;
        else if(n=="charset")rule.kind=CssRule::Kind::AtCharset;
        else if(n=="media")rule.kind=CssRule::Kind::AtMedia;
        else if(n=="supports")rule.kind=CssRule::Kind::AtSupports;
        else if(n=="container")rule.kind=CssRule::Kind::AtContainer;
        else if(n=="layer")rule.kind=CssRule::Kind::AtLayer;
        else if(n=="keyframes"||n=="-webkit-keyframes"||n=="-moz-keyframes")rule.kind=CssRule::Kind::AtKeyframes;
        else if(n=="font-face")rule.kind=CssRule::Kind::AtFontFace;
        else if(n=="page")rule.kind=CssRule::Kind::AtPage;
        else if(n=="property")rule.kind=CssRule::Kind::AtProperty;
        else rule.kind=CssRule::Kind::Unknown;
        if(rule.kind==CssRule::Kind::AtImport){for(auto&t:prelude){if(t.kind==CssTokenKind::String||t.kind==CssTokenKind::Url){rule.importUrl=t.value;break;}}}
        if(rule.kind==CssRule::Kind::AtKeyframes)rule.keyframesName=rule.atCondition;
        if(hasBlock){
            advanceTok();
            if(rule.kind==CssRule::Kind::AtFontFace||rule.kind==CssRule::Kind::AtPage||rule.kind==CssRule::Kind::AtProperty)
                parseBlockContents(rule);
            else{parseRuleList(rule.children,false);if(check(CssTokenKind::RBrace))advanceTok();}
        } else {
            if(check(CssTokenKind::Semicolon))advanceTok();
            if(rule.kind==CssRule::Kind::AtLayer){
                std::string cur2;
                for(auto&t:prelude){
                    if(t.kind==CssTokenKind::Comma){std::string tr=trimStr(cur2);if(!tr.empty())rule.layerNames.push_back(tr);cur2.clear();}
                    else if(t.kind!=CssTokenKind::Whitespace)cur2+=t.value;
                }
                std::string tr=trimStr(cur2);if(!tr.empty())rule.layerNames.push_back(tr);
            }
        }
        return rule;
    }

    CssRule CssParser::parseQualifiedRuleFromPrelude(const std::vector<CssToken>& preludeTokens) {
        CssRule rule; rule.kind=CssRule::Kind::Style;
        rule.selectors=parseSelectorListFromTokens(preludeTokens);
        if(check(CssTokenKind::LBrace))advanceTok();
        parseBlockContents(rule); return rule;
    }

    void CssParser::parseBlockContents(CssRule& rule) {
        skipWs();
        while(!isEnd()&&!check(CssTokenKind::RBrace)){
            skipWs(); if(isEnd()||check(CssTokenKind::RBrace))break;
            if(check(CssTokenKind::AtKeyword)){rule.children.push_back(parseAtRule());skipWs();continue;}
            size_t start=m_pos; int depth=0; size_t i=m_pos; bool isNested=false;
            for(;i<m_tokens.size();++i){
                auto k=m_tokens[i].kind;
                if(k==CssTokenKind::LParen||k==CssTokenKind::LBracket)depth++;
                else if(k==CssTokenKind::RParen||k==CssTokenKind::RBracket)depth--;
                else if(k==CssTokenKind::LBrace){if(depth==0){isNested=true;break;}depth++;}
                else if(k==CssTokenKind::RBrace){if(depth==0)break;depth--;}
                else if(k==CssTokenKind::Semicolon&&depth==0)break;
                else if(k==CssTokenKind::EndOfFile)break;
            }
            if(isNested){
                std::vector<CssToken> prelude(m_tokens.begin()+start,m_tokens.begin()+i);
                m_pos=i; rule.children.push_back(parseQualifiedRuleFromPrelude(prelude));
            } else {
                CssDeclaration decl;
                if(parseDeclarationFromRange(m_tokens,start,i,decl))rule.declarations.push_back(decl);
                m_pos=(i<m_tokens.size()&&m_tokens[i].kind==CssTokenKind::Semicolon)?i+1:i;
            }
            skipWs();
        }
        if(check(CssTokenKind::RBrace))advanceTok();
    }

    std::vector<Selector> CssParser::parseSelectorListFromTokens(const std::vector<CssToken>& toks) {
        std::vector<Selector> result; size_t pos=0,end=toks.size();
        while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
        if(pos>=end)return result;
        while(pos<end){
            result.push_back(parseComplexSelector(toks,pos,end));
            while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
            if(pos<end&&toks[pos].kind==CssTokenKind::Comma){pos++;while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;continue;}
            break;
        }
        return result;
    }

    Selector CssParser::parseComplexSelector(const std::vector<CssToken>& toks, size_t& pos, size_t end) {
        Selector left=parseCompoundSelector(toks,pos,end);
        while(true){
            bool sawWs=false; size_t save=pos;
            while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace){pos++;sawWs=true;}
            if(pos>=end)break;
            const CssToken&t=toks[pos];
            SelectorKind combKind=SelectorKind::Descendant; bool isComb=false;
            if(t.kind==CssTokenKind::Comma){pos=save;break;}
            else if(t.kind==CssTokenKind::Delim&&t.value==">"){combKind=SelectorKind::Child;isComb=true;pos++;}
            else if(t.kind==CssTokenKind::Delim&&t.value=="+"){combKind=SelectorKind::Adjacent;isComb=true;pos++;}
            else if(t.kind==CssTokenKind::Delim&&t.value=="~"){combKind=SelectorKind::Sibling;isComb=true;pos++;}
            else if(sawWs){combKind=SelectorKind::Descendant;isComb=true;}
            else{pos=save;break;}
            if(!isComb)break;
            while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
            if(pos>=end||toks[pos].kind==CssTokenKind::Comma){pos=save;break;}
            Selector right=parseCompoundSelector(toks,pos,end);
            Selector combined; combined.kind=combKind; combined.parts.push_back(left); combined.parts.push_back(right); left=combined;
        }
        return left;
    }

    Selector CssParser::parseCompoundSelector(const std::vector<CssToken>& toks, size_t& pos, size_t end) {
        std::vector<Selector> simples;
        while(pos<end){if(!parseSimpleSelectorInto(toks,pos,end,simples))break;}
        if(simples.empty()){Selector u;u.kind=SelectorKind::Universal;return u;}
        if(simples.size()==1)return simples[0];
        Selector c;c.kind=SelectorKind::Compound;c.parts=simples;return c;
    }

    bool CssParser::parseSimpleSelectorInto(const std::vector<CssToken>& toks, size_t& pos, size_t end, std::vector<Selector>& out) {
        if(pos>=end)return false;
        const CssToken&t=toks[pos];
        if(t.kind==CssTokenKind::Whitespace||t.kind==CssTokenKind::Comma)return false;
        if(t.kind==CssTokenKind::Delim&&(t.value==">"||t.value=="+"||t.value=="~"))return false;
        if(t.kind==CssTokenKind::Delim&&t.value=="*"){Selector s;s.kind=SelectorKind::Universal;out.push_back(s);pos++;return true;}
        if(t.kind==CssTokenKind::Delim&&t.value=="&"){Selector s;s.kind=SelectorKind::Nesting;s.value="&";out.push_back(s);pos++;return true;}
        if(t.kind==CssTokenKind::Ident){Selector s;s.kind=SelectorKind::Type;s.value=t.value;out.push_back(s);pos++;return true;}
        if(t.kind==CssTokenKind::Hash){Selector s;s.kind=SelectorKind::Id;s.value=t.value;out.push_back(s);pos++;return true;}
        if(t.kind==CssTokenKind::Delim&&t.value=="."){
            pos++; if(pos<end&&toks[pos].kind==CssTokenKind::Ident){Selector s;s.kind=SelectorKind::Class;s.value=toks[pos].value;pos++;out.push_back(s);}
            return true;
        }
        if(t.kind==CssTokenKind::LBracket){
            pos++; Selector s;s.kind=SelectorKind::Attribute;
            while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
            if(pos<end&&toks[pos].kind==CssTokenKind::Ident){s.attrName=toks[pos].value;pos++;}
            while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
            if(pos<end&&toks[pos].kind!=CssTokenKind::RBracket){
                std::string op;
                if(toks[pos].kind==CssTokenKind::Delim){op+=toks[pos].value;pos++;if(op!="="&&pos<end&&toks[pos].kind==CssTokenKind::Delim&&toks[pos].value=="="){op+="=";pos++;}}
                s.attrOp=op;
                while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
                if(pos<end&&(toks[pos].kind==CssTokenKind::String||toks[pos].kind==CssTokenKind::Ident)){s.attrValue=toks[pos].value;pos++;}
                while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
                if(pos<end&&toks[pos].kind==CssTokenKind::Ident&&(toks[pos].value=="i"||toks[pos].value=="I")){s.attrCaseInsensitive=true;pos++;}
                else if(pos<end&&toks[pos].kind==CssTokenKind::Ident&&(toks[pos].value=="s"||toks[pos].value=="S"))pos++;
                while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
            }
            if(pos<end&&toks[pos].kind==CssTokenKind::RBracket)pos++;
            out.push_back(s); return true;
        }
        if(t.kind==CssTokenKind::Colon){
            pos++; bool isEl=false;
            if(pos<end&&toks[pos].kind==CssTokenKind::Colon){isEl=true;pos++;}
            Selector s;s.kind=isEl?SelectorKind::PseudoElement:SelectorKind::PseudoClass;
            if(pos<end&&toks[pos].kind==CssTokenKind::Ident){s.value=toks[pos].value;pos++;}
            if(pos<end&&toks[pos].kind==CssTokenKind::LParen){
                pos++; size_t argStart=pos; int depth=0;
                while(pos<end){auto k=toks[pos].kind;if(k==CssTokenKind::LParen)depth++;else if(k==CssTokenKind::RParen){if(depth==0)break;depth--;}pos++;}
                s.pseudoArg=stringifyRange(toks,argStart,pos);
                if(pos<end&&toks[pos].kind==CssTokenKind::RParen)pos++;
            }
            out.push_back(s); return true;
        }
        pos++; return true;
    }

    bool CssParser::parseDeclarationFromRange(const std::vector<CssToken>& toks, size_t start, size_t end, CssDeclaration& outDecl) {
        while(start<end&&toks[start].kind==CssTokenKind::Whitespace)start++;
        while(end>start&&toks[end-1].kind==CssTokenKind::Whitespace)end--;
        if(start>=end)return false;
        if(toks[start].kind!=CssTokenKind::Ident)return false;
        std::string property=toks[start].value;
        size_t pos=start+1;
        while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
        if(pos>=end||toks[pos].kind!=CssTokenKind::Colon)return false;
        pos++;
        while(pos<end&&toks[pos].kind==CssTokenKind::Whitespace)pos++;
        size_t valueStart=pos,valueEnd=end;
        while(valueEnd>valueStart&&toks[valueEnd-1].kind==CssTokenKind::Whitespace)valueEnd--;
        bool important=false;
        if(valueEnd>valueStart&&toks[valueEnd-1].kind==CssTokenKind::Ident&&toLowerStr(toks[valueEnd-1].value)=="important"){
            size_t k=valueEnd-1;
            while(k>valueStart&&toks[k-1].kind==CssTokenKind::Whitespace)k--;
            if(k>valueStart&&toks[k-1].kind==CssTokenKind::Delim&&toks[k-1].value=="!"){important=true;valueEnd=k-1;while(valueEnd>valueStart&&toks[valueEnd-1].kind==CssTokenKind::Whitespace)valueEnd--;}
        }
        bool isCustom=property.size()>=2&&property[0]=='-'&&property[1]=='-';
        outDecl.property=isCustom?property:toLowerStr(property);
        outDecl.important=important;
        outDecl.value=parseValueFromTokens(toks,valueStart,valueEnd);
        return true;
    }

    CssValue CssParser::parseValueFromTokens(const std::vector<CssToken>& toks, size_t start, size_t end) {
        while(start<end&&toks[start].kind==CssTokenKind::Whitespace)start++;
        while(end>start&&toks[end-1].kind==CssTokenKind::Whitespace)end--;
        if(start>=end)return CssValue::keyword("");
        std::vector<std::pair<size_t,size_t>> groups;
        {int depth=0;size_t gstart=start;
        for(size_t i=start;i<end;++i){auto k=toks[i].kind;
            if(k==CssTokenKind::LParen||k==CssTokenKind::LBracket)depth++;
            else if(k==CssTokenKind::RParen||k==CssTokenKind::RBracket)depth--;
            else if(k==CssTokenKind::Comma&&depth==0){groups.push_back({gstart,i});gstart=i+1;}}
        groups.push_back({gstart,end});}
        auto parseGroup=[&](size_t gs,size_t ge)->CssValue{
            while(gs<ge&&toks[gs].kind==CssTokenKind::Whitespace)gs++;
            while(ge>gs&&toks[ge-1].kind==CssTokenKind::Whitespace)ge--;
            if(gs>=ge)return CssValue::keyword("");
            std::vector<CssValue> comps; size_t p=gs;
            while(p<ge){while(p<ge&&toks[p].kind==CssTokenKind::Whitespace)p++;if(p>=ge)break;comps.push_back(parseComponentValue(toks,p,ge));}
            if(comps.empty())return CssValue::keyword("");
            if(comps.size()==1)return comps[0];
            CssValue v;v.kind=CssValueKind::List;v.isCommaList=false;v.list=comps;v.raw=stringifyRange(toks,gs,ge);return v;
        };
        if(groups.size()==1)return parseGroup(groups[0].first,groups[0].second);
        CssValue v;v.kind=CssValueKind::List;v.isCommaList=true;
        for(auto&g:groups)v.list.push_back(parseGroup(g.first,g.second));
        v.raw=stringifyRange(toks,start,end);return v;
    }

    CssValue CssParser::parseComponentValue(const std::vector<CssToken>& toks, size_t& pos, size_t end) {
        const CssToken&t=toks[pos];
        switch(t.kind){
        case CssTokenKind::Ident:{std::string name=t.value;pos++;
            if(pos<end&&toks[pos].kind==CssTokenKind::LParen&&!toks[pos].hadWhitespaceBefore){pos++;return parseFunctionValue(toks,pos,end,name);}
            CssValue::Color col;if(tryNamedColor(toLowerStr(name),col)){CssValue v;v.kind=CssValueKind::Color;v.color=col;v.raw=name;return v;}
            return CssValue::keyword(name);}
        case CssTokenKind::Hash:{CssValue v;v.kind=CssValueKind::Color;v.color=parseHashColor(t.value);v.raw="#"+t.value;pos++;return v;}
        case CssTokenKind::Number:{CssValue v=CssValue::numberValue(t.number);v.raw=t.value;pos++;return v;}
        case CssTokenKind::Percentage:{CssValue v=CssValue::length(t.number,"%");v.raw=t.value;pos++;return v;}
        case CssTokenKind::Dimension:{CssValue v=CssValue::length(t.number,t.unit);v.raw=t.value;pos++;return v;}
        case CssTokenKind::String:{CssValue v;v.kind=CssValueKind::String;v.raw=t.value;pos++;return v;}
        case CssTokenKind::Url:{CssValue v;v.kind=CssValueKind::Url;v.raw=t.value;pos++;return v;}
        case CssTokenKind::LParen:{pos++;return parseFunctionValue(toks,pos,end,"");}
        default:{CssValue v;v.kind=CssValueKind::Raw;v.raw=t.value;pos++;return v;}
        }
    }

    CssValue CssParser::parseFunctionValue(const std::vector<CssToken>& toks, size_t& pos, size_t end, const std::string& funcName) {
        CssValue v;v.kind=CssValueKind::Function;v.funcName=funcName;
        size_t argsStart=pos;int depth=0;size_t i=pos;
        for(;i<end;++i){auto k=toks[i].kind;if(k==CssTokenKind::LParen)depth++;else if(k==CssTokenKind::RParen){if(depth==0)break;depth--;}}
        size_t argsEnd=i;
        v.raw=funcName+"("+stringifyRange(toks,argsStart,argsEnd)+")";
        {int d=0;size_t gstart=argsStart;std::vector<std::pair<size_t,size_t>> groups;
        for(size_t k=argsStart;k<argsEnd;++k){auto kk=toks[k].kind;
            if(kk==CssTokenKind::LParen||kk==CssTokenKind::LBracket)d++;
            else if(kk==CssTokenKind::RParen||kk==CssTokenKind::RBracket)d--;
            else if(kk==CssTokenKind::Comma&&d==0){groups.push_back({gstart,k});gstart=k+1;}}
        groups.push_back({gstart,argsEnd});
        for(auto&g:groups){size_t gs=g.first,ge=g.second;
            while(gs<ge&&toks[gs].kind==CssTokenKind::Whitespace)gs++;
            while(ge>gs&&toks[ge-1].kind==CssTokenKind::Whitespace)ge--;
            if(gs>=ge)continue;
            std::vector<CssValue> comps;size_t p=gs;
            while(p<ge){while(p<ge&&toks[p].kind==CssTokenKind::Whitespace)p++;if(p>=ge)break;comps.push_back(parseComponentValue(toks,p,ge));}
            if(comps.size()==1)v.funcArgs.push_back(comps[0]);
            else if(comps.size()>1){CssValue lv;lv.kind=CssValueKind::List;lv.list=comps;lv.raw=stringifyRange(toks,gs,ge);v.funcArgs.push_back(lv);}
        }}
        pos=(i<end)?i+1:i;
        std::string lname=toLowerStr(funcName);
        auto toByte=[](const CssValue&a)->uint8_t{
            if(a.kind==CssValueKind::Number)return(uint8_t)std::clamp(a.number,0.0,255.0);
            if(a.kind==CssValueKind::Length&&a.unit=="%")return(uint8_t)std::clamp(a.number*2.55,0.0,255.0);
            return 0;};
        if((lname=="rgb"||lname=="rgba")&&v.funcArgs.size()>=3){
            v.color.r=toByte(v.funcArgs[0]);v.color.g=toByte(v.funcArgs[1]);v.color.b=toByte(v.funcArgs[2]);
            v.color.a=(v.funcArgs.size()>=4&&v.funcArgs[3].kind==CssValueKind::Number)?(float)v.funcArgs[3].number:1.0f;
        } else if((lname=="hsl"||lname=="hsla")&&v.funcArgs.size()>=3){
            double h=v.funcArgs[0].number,s=std::clamp(v.funcArgs[1].number/100.0,0.0,1.0),l=std::clamp(v.funcArgs[2].number/100.0,0.0,1.0);
            h=std::fmod(std::fmod(h,360.0)+360.0,360.0);
            double c=(1.0-std::fabs(2.0*l-1.0))*s,x=c*(1.0-std::fabs(std::fmod(h/60.0,2.0)-1.0)),m=l-c/2.0;
            double r1,g1,b1;
            if(h<60){r1=c;g1=x;b1=0;}else if(h<120){r1=x;g1=c;b1=0;}else if(h<180){r1=0;g1=c;b1=x;}
            else if(h<240){r1=0;g1=x;b1=c;}else if(h<300){r1=x;g1=0;b1=c;}else{r1=c;g1=0;b1=x;}
            v.color.r=(uint8_t)std::clamp((r1+m)*255.0,0.0,255.0);v.color.g=(uint8_t)std::clamp((g1+m)*255.0,0.0,255.0);v.color.b=(uint8_t)std::clamp((b1+m)*255.0,0.0,255.0);
            v.color.a=(v.funcArgs.size()>=4&&v.funcArgs[3].kind==CssValueKind::Number)?(float)v.funcArgs[3].number:1.0f;
        }
        return v;
    }

    CssValue::Color CssParser::parseHashColor(const std::string& hex) const {
        auto hv=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return 0;};
        CssValue::Color col; size_t n=hex.size();
        if(n==3){col.r=(uint8_t)(hv(hex[0])*17);col.g=(uint8_t)(hv(hex[1])*17);col.b=(uint8_t)(hv(hex[2])*17);col.a=1.0f;}
        else if(n==4){col.r=(uint8_t)(hv(hex[0])*17);col.g=(uint8_t)(hv(hex[1])*17);col.b=(uint8_t)(hv(hex[2])*17);col.a=(hv(hex[3])*17)/255.0f;}
        else if(n==6){col.r=(uint8_t)(hv(hex[0])*16+hv(hex[1]));col.g=(uint8_t)(hv(hex[2])*16+hv(hex[3]));col.b=(uint8_t)(hv(hex[4])*16+hv(hex[5]));col.a=1.0f;}
        else if(n==8){col.r=(uint8_t)(hv(hex[0])*16+hv(hex[1]));col.g=(uint8_t)(hv(hex[2])*16+hv(hex[3]));col.b=(uint8_t)(hv(hex[4])*16+hv(hex[5]));col.a=(hv(hex[6])*16+hv(hex[7]))/255.0f;}
        else{col.r=col.g=col.b=0;col.a=1.0f;}
        return col;
    }

    bool CssParser::tryNamedColor(const std::string& ident, CssValue::Color& outColor) const {
        static const std::unordered_map<std::string,CssValue::Color> kC={
            {"black",{0,0,0,1}},{"white",{255,255,255,1}},{"red",{255,0,0,1}},{"lime",{0,255,0,1}},
            {"blue",{0,0,255,1}},{"yellow",{255,255,0,1}},{"cyan",{0,255,255,1}},{"aqua",{0,255,255,1}},
            {"magenta",{255,0,255,1}},{"fuchsia",{255,0,255,1}},{"silver",{192,192,192,1}},{"gray",{128,128,128,1}},
            {"grey",{128,128,128,1}},{"maroon",{128,0,0,1}},{"olive",{128,128,0,1}},{"green",{0,128,0,1}},
            {"purple",{128,0,128,1}},{"teal",{0,128,128,1}},{"navy",{0,0,128,1}},{"orange",{255,165,0,1}},
            {"pink",{255,192,203,1}},{"brown",{165,42,42,1}},{"gold",{255,215,0,1}},{"indigo",{75,0,130,1}},
            {"violet",{238,130,238,1}},{"coral",{255,127,80,1}},{"salmon",{250,128,114,1}},
            {"turquoise",{64,224,208,1}},{"lavender",{230,230,250,1}},{"crimson",{220,20,60,1}},
            {"chocolate",{210,105,30,1}},{"tomato",{255,99,71,1}},{"skyblue",{135,206,235,1}},
            {"steelblue",{70,130,180,1}},{"royalblue",{65,105,225,1}},{"hotpink",{255,105,180,1}},
            {"lightgray",{211,211,211,1}},{"lightgrey",{211,211,211,1}},{"darkgray",{169,169,169,1}},
            {"darkgrey",{169,169,169,1}},{"whitesmoke",{245,245,245,1}},{"transparent",{0,0,0,0}},
        };
        auto it=kC.find(ident); if(it==kC.end())return false; outColor=it->second; return true;
    }

} // namespace Quarix::CSS
