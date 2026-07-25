#include "js_parser.h"
#include <cassert>
#include <algorithm>
#include <cstdio>

namespace Quarix::JS {

const JsToken& JsParser::cur(size_t off) const { size_t i=m_pos+off; return i<m_tokens.size()?m_tokens[i]:m_tokens.back(); }
bool JsParser::check(JsTkKind k) const{return cur().kind==k;}
bool JsParser::checkAny(std::initializer_list<JsTkKind> ks)const{for(auto k:ks)if(check(k))return true;return false;}
const JsToken& JsParser::advance(){const JsToken&t=cur();if(m_pos<m_tokens.size())m_pos++;return t;}
bool JsParser::eat(JsTkKind k){if(check(k)){advance();return true;}return false;}
void JsParser::expect(JsTkKind k,const char* msg){if(!eat(k)){char buf[128];snprintf(buf,sizeof(buf),"%s (got '%s')",msg?msg:"unexpected token",cur().value.c_str());error(buf);}}
SrcLoc JsParser::loc()const{return{cur().line,cur().col};}
void JsParser::error(const char* msg){m_errors.push_back({msg,cur().line,cur().col});}
void JsParser::errorRecover(){while(!check(JsTkKind::EndOfFile)&&!check(JsTkKind::Semicolon)&&!check(JsTkKind::RBrace))advance();eat(JsTkKind::Semicolon);}
bool JsParser::tryEatSemi(){if(eat(JsTkKind::Semicolon))return true;if(check(JsTkKind::RBrace)||check(JsTkKind::EndOfFile)||cur().hadNewlineBefore)return true;error("Expected ';'");return false;}

AstPtr JsParser::parse(const std::string& src, bool isModule){JsLexer lexer(src);m_tokens=lexer.tokenize();m_pos=0;m_errors.clear();return parseProgram(isModule);}

AstPtr JsParser::parseProgram(bool isModule){
    ProgramData d;d.isModule=isModule;
    bool prevStrict=m_strict;if(isModule)m_strict=true;
    auto l=loc();
    while(!check(JsTkKind::EndOfFile)){auto stmt=parseStatement();if(stmt)d.body.push_back(std::move(stmt));}
    m_strict=prevStrict;
    return makeNode(NodeKind::Program,std::move(d),l);
}

AstPtr JsParser::parseStatement(){
    auto l=loc();
    eat(JsTkKind::Semicolon);
    if(check(JsTkKind::EndOfFile))return nullptr;
    switch(cur().kind){
    case JsTkKind::LBrace:        return parseBlockStatement();
    case JsTkKind::KW_var:case JsTkKind::KW_let:case JsTkKind::KW_const:{auto k=advance().value;return parseVarDecl(k);}
    case JsTkKind::KW_using:      {advance();return parseVarDecl("using");}
    case JsTkKind::KW_function:{
        bool isStar=false;advance();if(eat(JsTkKind::Star))isStar=true;
        FunctionData fd;fd.isGenerator=isStar;fd.isExpression=false;
        if(check(JsTkKind::Identifier)||checkAny({JsTkKind::KW_let,JsTkKind::KW_static,JsTkKind::KW_get,JsTkKind::KW_set})){IdentData id;id.name=advance().value;fd.id=makeNode(NodeKind::Identifier,id,l);}
        {bool pG=m_inGenerator,pA=m_inAsync;m_inGenerator=isStar;m_inAsync=false;fd.params=parseParams();fd.body=parseBlockStatement();m_inGenerator=pG;m_inAsync=pA;}
        return makeNode(NodeKind::FunctionDecl,std::move(fd),l);}
    case JsTkKind::KW_async:{
        if(cur(1).kind==JsTkKind::KW_function&&!cur(1).hadNewlineBefore){
            advance();advance();bool isStar=eat(JsTkKind::Star);
            FunctionData fd;fd.isAsync=true;fd.isGenerator=isStar;
            if(check(JsTkKind::Identifier)){IdentData id;id.name=advance().value;fd.id=makeNode(NodeKind::Identifier,id,l);}
            {bool pA=m_inAsync,pG=m_inGenerator;m_inAsync=true;m_inGenerator=isStar;fd.params=parseParams();fd.body=parseBlockStatement();m_inAsync=pA;m_inGenerator=pG;}
            return makeNode(NodeKind::FunctionDecl,std::move(fd),l);}
        return parseLabeledOrExprStmt();}
    case JsTkKind::KW_class:    advance();return parseClassDecl(false);
    case JsTkKind::KW_if:       advance();return parseIfStatement();
    case JsTkKind::KW_while:    advance();return parseWhileStatement();
    case JsTkKind::KW_do:       advance();return parseDoWhileStatement();
    case JsTkKind::KW_for:      advance();return parseForStatement();
    case JsTkKind::KW_return:   advance();return parseReturnStatement();
    case JsTkKind::KW_throw:    advance();return parseThrowStatement();
    case JsTkKind::KW_try:      advance();return parseTryStatement();
    case JsTkKind::KW_switch:   advance();return parseSwitchStatement();
    case JsTkKind::KW_break:    advance();return parseBreakContinue(true);
    case JsTkKind::KW_continue: advance();return parseBreakContinue(false);
    case JsTkKind::KW_with:     advance();return parseWithStatement();
    case JsTkKind::KW_debugger: advance();tryEatSemi();return makeNode(NodeKind::DebuggerStmt,DebuggerStmtData{},l);
    case JsTkKind::KW_import:
        if(cur(1).kind==JsTkKind::LParen||cur(1).kind==JsTkKind::Dot)return parseLabeledOrExprStmt();
        advance();return parseImportDecl();
    case JsTkKind::KW_export:   advance();return parseExportDecl();
    default:                    return parseLabeledOrExprStmt();
    }
}

AstPtr JsParser::parseBlockStatement(){
    auto l=loc();expect(JsTkKind::LBrace,"Expected '{'");BlockStmtData d;
    while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){if(check(JsTkKind::Semicolon)){advance();continue;}auto s=parseStatement();if(s)d.body.push_back(std::move(s));}
    expect(JsTkKind::RBrace,"Expected '}'");return makeNode(NodeKind::BlockStmt,std::move(d),l);
}

AstPtr JsParser::parseVarDecl(const std::string& kind){
    auto l=loc();VarDeclData d;d.kind=kind;
    do{VarDeclData::Declarator dec;dec.id=parsePattern();if(eat(JsTkKind::Eq))dec.init=parseAssignExpr();d.declarators.push_back(std::move(dec));}while(eat(JsTkKind::Comma));
    tryEatSemi();return makeNode(NodeKind::VarDecl,std::move(d),l);
}

AstPtr JsParser::parseIfStatement(){
    auto l=loc();expect(JsTkKind::LParen,"Expected '('");IfStmtData d;
    d.test=parseExpr();expect(JsTkKind::RParen,"Expected ')'");d.cons=parseStatement();
    if(eat(JsTkKind::KW_else))d.alt=parseStatement();
    return makeNode(NodeKind::IfStmt,std::move(d),l);
}

AstPtr JsParser::parseWhileStatement(){auto l=loc();expect(JsTkKind::LParen);WhileStmtData d;d.test=parseExpr();expect(JsTkKind::RParen);d.body=parseStatement();return makeNode(NodeKind::WhileStmt,std::move(d),l);}
AstPtr JsParser::parseDoWhileStatement(){auto l=loc();DoWhileData d;d.body=parseStatement();expect(JsTkKind::KW_while);expect(JsTkKind::LParen);d.test=parseExpr();expect(JsTkKind::RParen);tryEatSemi();return makeNode(NodeKind::DoWhileStmt,std::move(d),l);}

AstPtr JsParser::parseForStatement(){
    auto l=loc();
    bool isAwait=false;if(eat(JsTkKind::KW_await))isAwait=true;
    expect(JsTkKind::LParen);
    AstPtr init;bool isOf=false;bool isIn [[maybe_unused]]=false;
    if(!check(JsTkKind::Semicolon)){
        if(checkAny({JsTkKind::KW_var,JsTkKind::KW_let,JsTkKind::KW_const})){
            auto k=advance().value;size_t savePos=m_pos;AstPtr pat=parsePattern();
            if(check(JsTkKind::KW_in)||(check(JsTkKind::KW_of))){
                isIn=check(JsTkKind::KW_in);isOf=check(JsTkKind::KW_of);advance();
                ForInOfData fd;fd.isOf=isOf;fd.isAwait=isAwait;
                VarDeclData vd;vd.kind=k;VarDeclData::Declarator dec;dec.id=std::move(pat);vd.declarators.push_back(std::move(dec));
                fd.left=makeNode(NodeKind::VarDecl,std::move(vd),l);fd.right=parseExpr();expect(JsTkKind::RParen);fd.body=parseStatement();
                return makeNode(isOf?NodeKind::ForOfStmt:NodeKind::ForInStmt,std::move(fd),l);
            }
            m_pos=savePos;VarDeclData vd;vd.kind=k;
            do{VarDeclData::Declarator dec;dec.id=parsePattern();if(eat(JsTkKind::Eq))dec.init=parseAssignExpr();vd.declarators.push_back(std::move(dec));}while(eat(JsTkKind::Comma));
            init=makeNode(NodeKind::VarDecl,std::move(vd),l);
        } else {
            init=parseExpr();
            if(check(JsTkKind::KW_in)||check(JsTkKind::KW_of)){
                isIn=check(JsTkKind::KW_in);isOf=check(JsTkKind::KW_of);advance();
                ForInOfData fd;fd.isOf=isOf;fd.isAwait=isAwait;fd.left=std::move(init);fd.right=parseExpr();expect(JsTkKind::RParen);fd.body=parseStatement();
                return makeNode(isOf?NodeKind::ForOfStmt:NodeKind::ForInStmt,std::move(fd),l);
            }
        }
    }
    ForStmtData fd;fd.init=std::move(init);expect(JsTkKind::Semicolon);
    if(!check(JsTkKind::Semicolon))fd.test=parseExpr();expect(JsTkKind::Semicolon);
    if(!check(JsTkKind::RParen))fd.update=parseExpr();expect(JsTkKind::RParen);fd.body=parseStatement();
    return makeNode(NodeKind::ForStmt,std::move(fd),l);
}

AstPtr JsParser::parseReturnStatement(){auto l=loc();ReturnStmtData d;if(!check(JsTkKind::Semicolon)&&!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)&&!cur().hadNewlineBefore)d.arg=parseExpr();tryEatSemi();return makeNode(NodeKind::ReturnStmt,std::move(d),l);}
AstPtr JsParser::parseThrowStatement(){auto l=loc();if(cur().hadNewlineBefore)error("Illegal newline after throw");ThrowStmtData d;d.arg=parseExpr();tryEatSemi();return makeNode(NodeKind::ThrowStmt,std::move(d),l);}

AstPtr JsParser::parseTryStatement(){
    auto l=loc();TryStmtData d;d.block=parseBlockStatement();
    if(check(JsTkKind::KW_catch)){advance();auto cl=loc();CatchClauseData cd;if(eat(JsTkKind::LParen)){cd.param=parsePattern();expect(JsTkKind::RParen);}cd.body=parseBlockStatement();d.handler=makeNode(NodeKind::CatchClause,std::move(cd),cl);}
    if(eat(JsTkKind::KW_finally))d.finalizer=parseBlockStatement();
    if(!d.handler&&!d.finalizer)error("try without catch or finally");
    return makeNode(NodeKind::TryStmt,std::move(d),l);
}

AstPtr JsParser::parseSwitchStatement(){
    auto l=loc();expect(JsTkKind::LParen);SwitchStmtData d;d.discriminant=parseExpr();expect(JsTkKind::RParen);expect(JsTkKind::LBrace);
    while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){
        auto cl=loc();SwitchCaseData sc;
        if(eat(JsTkKind::KW_case))sc.test=parseExpr();else if(!eat(JsTkKind::KW_default)){advance();continue;}
        expect(JsTkKind::Colon);
        while(!checkAny({JsTkKind::KW_case,JsTkKind::KW_default,JsTkKind::RBrace,JsTkKind::EndOfFile})){if(check(JsTkKind::Semicolon)){advance();continue;}auto s=parseStatement();if(s)sc.consequent.push_back(std::move(s));}
        d.cases.push_back(makeNode(NodeKind::SwitchCase,std::move(sc),cl));
    }
    expect(JsTkKind::RBrace);return makeNode(NodeKind::SwitchStmt,std::move(d),l);
}

AstPtr JsParser::parseBreakContinue(bool isBreak){
    auto l=loc();std::string label;if(!cur().hadNewlineBefore&&check(JsTkKind::Identifier))label=advance().value;tryEatSemi();
    if(isBreak){BreakStmtData d;d.label=label;return makeNode(NodeKind::BreakStmt,std::move(d),l);}
    ContinueStmtData d;d.label=label;return makeNode(NodeKind::ContinueStmt,std::move(d),l);
}

AstPtr JsParser::parseWithStatement(){auto l=loc();expect(JsTkKind::LParen);WithStmtData d;d.object=parseExpr();expect(JsTkKind::RParen);d.body=parseStatement();return makeNode(NodeKind::WithStmt,std::move(d),l);}

AstPtr JsParser::parseLabeledOrExprStmt(){
    auto l=loc();
    if(check(JsTkKind::Identifier)&&cur(1).kind==JsTkKind::Colon){std::string label=advance().value;advance();LabeledStmtData d;d.label=label;d.body=parseStatement();return makeNode(NodeKind::LabeledStmt,std::move(d),l);}
    ExprStmtData d;d.expr=parseExpr();tryEatSemi();return makeNode(NodeKind::ExprStmt,std::move(d),l);
}

AstPtr JsParser::parseImportDecl(){
    auto l=loc();ImportDeclData d;
    if(check(JsTkKind::String)){d.source=advance().value;d.sideEffectOnly=true;tryEatSemi();return makeNode(NodeKind::ImportDecl,std::move(d),l);}
    if(check(JsTkKind::Star)){advance();expect(JsTkKind::KW_as);d.specifiers.push_back({"*",advance().value});}
    else if(check(JsTkKind::LBrace)){advance();while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){std::string imp=advance().value;std::string loc2=imp;if(eat(JsTkKind::KW_as))loc2=advance().value;d.specifiers.push_back({imp,loc2});if(!eat(JsTkKind::Comma))break;}expect(JsTkKind::RBrace);}
    else if(check(JsTkKind::Identifier)){std::string def=advance().value;d.specifiers.push_back({"default",def});if(eat(JsTkKind::Comma)){if(check(JsTkKind::Star)){advance();expect(JsTkKind::KW_as);d.specifiers.push_back({"*",advance().value});}else if(check(JsTkKind::LBrace)){advance();while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){std::string imp=advance().value;std::string l2=imp;if(eat(JsTkKind::KW_as))l2=advance().value;d.specifiers.push_back({imp,l2});if(!eat(JsTkKind::Comma))break;}expect(JsTkKind::RBrace);}}}
    expect(JsTkKind::KW_from);d.source=cur().value;expect(JsTkKind::String);tryEatSemi();
    return makeNode(NodeKind::ImportDecl,std::move(d),l);
}

AstPtr JsParser::parseExportDecl(){
    auto l=loc();ExportDeclData d;
    if(eat(JsTkKind::KW_default)){d.isDefault=true;if(check(JsTkKind::KW_function)||check(JsTkKind::KW_class)||check(JsTkKind::KW_async)){d.declaration=parseStatement();}else{ExprStmtData e;e.expr=parseAssignExpr();tryEatSemi();d.declaration=makeNode(NodeKind::ExprStmt,std::move(e),l);}}
    else if(eat(JsTkKind::Star)){d.isStar=true;if(eat(JsTkKind::KW_as)){std::string local=advance().value;d.specifiers.push_back(makeNode(NodeKind::Identifier,IdentData{local},l));}expect(JsTkKind::KW_from);d.source=cur().value;expect(JsTkKind::String);tryEatSemi();}
    else if(check(JsTkKind::LBrace)){advance();while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){std::string name=advance().value;std::string exp=name;if(eat(JsTkKind::KW_as))exp=advance().value;IdentData id;id.name=name+" as "+exp;d.specifiers.push_back(makeNode(NodeKind::Identifier,std::move(id),l));if(!eat(JsTkKind::Comma))break;}expect(JsTkKind::RBrace);if(eat(JsTkKind::KW_from)){d.source=cur().value;expect(JsTkKind::String);}tryEatSemi();}
    else{d.declaration=parseStatement();}
    return makeNode(NodeKind::ExportDecl,std::move(d),l);
}

AstPtr JsParser::parseClassDecl(bool allowExpr){
    auto l=loc();ClassData d;
    if(check(JsTkKind::Identifier)){IdentData id;id.name=advance().value;d.id=makeNode(NodeKind::Identifier,id,l);}
    if(eat(JsTkKind::KW_extends))d.superClass=parseExpr(17);
    d.body=parseClassBody();
    return makeNode(allowExpr?NodeKind::ClassExpr:NodeKind::ClassDecl,std::move(d),l);
}

AstPtr JsParser::parseClassBody(){
    auto l=loc();expect(JsTkKind::LBrace);ClassBodyData d;
    while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){
        if(eat(JsTkKind::Semicolon))continue;
        auto ml=loc();bool isStatic=false,isPrivate=false,isAsync=false,isStar=false;std::string methodKind="method";
        if(check(JsTkKind::KW_static)&&cur(1).kind!=JsTkKind::LParen){advance();isStatic=true;}
        if(check(JsTkKind::Star)){advance();isStar=true;}
        else if(check(JsTkKind::KW_async)&&cur(1).kind!=JsTkKind::LParen&&!cur(1).hadNewlineBefore){advance();isAsync=true;if(eat(JsTkKind::Star))isStar=true;}
        else if((check(JsTkKind::KW_get)||check(JsTkKind::KW_set))&&cur(1).kind!=JsTkKind::LParen)methodKind=advance().value;
        bool computed=false;AstPtr key;
        if(eat(JsTkKind::LBracket)){computed=true;key=parseAssignExpr();expect(JsTkKind::RBracket);}
        else if(check(JsTkKind::PrivateName)){isPrivate=true;IdentData id;id.name="#"+advance().value;key=makeNode(NodeKind::Identifier,id,ml);}
        else{IdentData id;id.name=advance().value;key=makeNode(NodeKind::Identifier,id,ml);}
        if(!check(JsTkKind::LParen)){PropertyDefData pd;pd.key=std::move(key);pd.isStatic=isStatic;pd.isPrivate=isPrivate;pd.computed=computed;if(eat(JsTkKind::Eq))pd.value=parseAssignExpr();tryEatSemi();d.members.push_back(makeNode(NodeKind::PropertyDef,std::move(pd),ml));continue;}
        MethodDefData md;if(key&&key->kind==NodeKind::Identifier&&key->as<IdentData>().name=="constructor")methodKind="constructor";
        md.key=std::move(key);md.kind=methodKind;md.isStatic=isStatic;md.isPrivate=isPrivate;md.computed=computed;
        FunctionData fd;fd.isAsync=isAsync;fd.isGenerator=isStar;fd.isExpression=true;fd.params=parseParams();fd.body=parseBlockStatement();
        md.value=makeNode(NodeKind::FunctionExpr,std::move(fd),ml);d.members.push_back(makeNode(NodeKind::MethodDef,std::move(md),ml));
    }
    expect(JsTkKind::RBrace);return makeNode(NodeKind::ClassBody,std::move(d),l);
}

AstList JsParser::parseParams(){
    expect(JsTkKind::LParen);AstList params;
    while(!check(JsTkKind::RParen)&&!check(JsTkKind::EndOfFile)){
        auto pl=loc();if(eat(JsTkKind::DotDotDot)){RestElemData r;r.arg=parsePattern();params.push_back(makeNode(NodeKind::RestElement,std::move(r),pl));break;}
        AstPtr pat=parsePattern();if(eat(JsTkKind::Eq)){AssignPatternData ap;ap.left=std::move(pat);ap.right=parseAssignExpr();pat=makeNode(NodeKind::AssignPattern,std::move(ap),pl);}
        params.push_back(std::move(pat));if(!eat(JsTkKind::Comma))break;
    }
    expect(JsTkKind::RParen);return params;
}

AstPtr JsParser::parsePattern(){
    if(check(JsTkKind::LBracket))return parseArrayPattern();
    if(check(JsTkKind::LBrace))return parseObjectPattern();
    auto l=loc();IdentData id;id.name=advance().value;return makeNode(NodeKind::Identifier,id,l);
}

AstPtr JsParser::parseArrayPattern(){
    auto l=loc();expect(JsTkKind::LBracket);ArrayPatternData d;
    while(!check(JsTkKind::RBracket)&&!check(JsTkKind::EndOfFile)){
        if(check(JsTkKind::Comma)){d.elements.push_back(nullptr);advance();continue;}
        if(eat(JsTkKind::DotDotDot)){RestElemData r;r.arg=parsePattern();d.elements.push_back(makeNode(NodeKind::RestElement,std::move(r),l));break;}
        auto pat=parsePattern();if(eat(JsTkKind::Eq)){AssignPatternData ap;ap.left=std::move(pat);ap.right=parseAssignExpr();pat=makeNode(NodeKind::AssignPattern,std::move(ap),l);}
        d.elements.push_back(std::move(pat));if(!eat(JsTkKind::Comma))break;
    }
    expect(JsTkKind::RBracket);return makeNode(NodeKind::ArrayPattern,std::move(d),l);
}

AstPtr JsParser::parseObjectPattern(){
    auto l=loc();expect(JsTkKind::LBrace);ObjectPatternData d;
    while(!check(JsTkKind::RBrace)&&!check(JsTkKind::EndOfFile)){
        auto pl=loc();if(eat(JsTkKind::DotDotDot)){RestElemData r;r.arg=parsePattern();d.properties.push_back(makeNode(NodeKind::RestElement,std::move(r),pl));break;}
        PropertyData prop;prop.kind="init";
        if(eat(JsTkKind::LBracket)){prop.computed=true;prop.key=parseAssignExpr();expect(JsTkKind::RBracket);}
        else{IdentData id;id.name=advance().value;prop.key=makeNode(NodeKind::Identifier,id,pl);}
        if(eat(JsTkKind::Colon)){prop.value=parsePattern();}else{prop.shorthand=true;IdentData id2;id2.name=prop.key->as<IdentData>().name;prop.value=makeNode(NodeKind::Identifier,id2,pl);}
        if(eat(JsTkKind::Eq)){AssignPatternData ap;ap.left=std::move(prop.value);ap.right=parseAssignExpr();prop.value=makeNode(NodeKind::AssignPattern,std::move(ap),pl);}
        d.properties.push_back(makeNode(NodeKind::Property,std::move(prop),pl));if(!eat(JsTkKind::Comma))break;
    }
    expect(JsTkKind::RBrace);return makeNode(NodeKind::ObjectPattern,std::move(d),l);
}

JsParser::BpPair JsParser::infixBP(JsTkKind k){
    using K=JsTkKind;
    switch(k){
    case K::Comma:return{1,2};
    case K::Eq:case K::PlusEq:case K::MinusEq:case K::StarEq:case K::StarStarEq:case K::SlashEq:case K::PercentEq:case K::LShiftEq:case K::RShiftEq:case K::URShiftEq:case K::AmpEq:case K::PipeEq:case K::CaretEq:case K::AmpAmpEq:case K::PipePipeEq:case K::QuestionQuestionEq:return{3,3};
    case K::Question:return{4,3};
    case K::QuestionQuestion:return{5,6};
    case K::PipePipe:return{7,8};
    case K::AmpAmp:return{9,10};
    case K::Pipe:return{11,12};
    case K::Caret:return{13,14};
    case K::Amp:return{15,16};
    case K::EqEq:case K::NotEq:case K::EqEqEq:case K::NotEqEq:return{17,18};
    case K::Lt:case K::Gt:case K::LtEq:case K::GtEq:case K::KW_in:case K::KW_instanceof:return{19,20};
    case K::LShift:case K::RShift:case K::URShift:return{21,22};
    case K::Plus:case K::Minus:return{23,24};
    case K::Star:case K::Slash:case K::Percent:return{25,26};
    case K::StarStar:return{28,27};
    case K::Dot:case K::LBracket:case K::LParen:case K::QuestionDot:case K::KW_as:return{31,32};
    default:return{-1,-1};
    }
}

std::string JsParser::tokenToOp(JsTkKind k){
    using K=JsTkKind;
    switch(k){
    case K::Plus:return"+";case K::Minus:return"-";case K::Star:return"*";case K::StarStar:return"**";case K::Slash:return"/";case K::Percent:return"%";
    case K::EqEq:return"==";case K::NotEq:return"!=";case K::EqEqEq:return"===";case K::NotEqEq:return"!==";
    case K::Lt:return"<";case K::Gt:return">";case K::LtEq:return"<=";case K::GtEq:return">=";
    case K::AmpAmp:return"&&";case K::PipePipe:return"||";case K::QuestionQuestion:return"??";
    case K::Amp:return"&";case K::Pipe:return"|";case K::Caret:return"^";
    case K::LShift:return"<<";case K::RShift:return">>";case K::URShift:return">>>";
    case K::KW_in:return"in";case K::KW_instanceof:return"instanceof";
    case K::Eq:return"=";case K::PlusEq:return"+=";case K::MinusEq:return"-=";case K::StarEq:return"*=";case K::StarStarEq:return"**=";case K::SlashEq:return"/=";case K::PercentEq:return"%=";
    case K::LShiftEq:return"<<=";case K::RShiftEq:return">>=";case K::URShiftEq:return">>>=";case K::AmpEq:return"&=";case K::PipeEq:return"|=";case K::CaretEq:return"^=";
    case K::AmpAmpEq:return"&&=";case K::PipePipeEq:return"||=";case K::QuestionQuestionEq:return"??" "=";
    case K::Comma:return",";default:return"?";
    }
}

bool JsParser::isAssignOp(JsTkKind k){using K=JsTkKind;return k==K::Eq||k==K::PlusEq||k==K::MinusEq||k==K::StarEq||k==K::StarStarEq||k==K::SlashEq||k==K::PercentEq||k==K::LShiftEq||k==K::RShiftEq||k==K::URShiftEq||k==K::AmpEq||k==K::PipeEq||k==K::CaretEq||k==K::AmpAmpEq||k==K::PipePipeEq||k==K::QuestionQuestionEq;}

AstPtr JsParser::parseExpr(int minBP){
    auto l=loc();AstPtr lhs=parseUnaryExpr();if(!lhs)return nullptr;
    while(true){
        auto k=cur().kind;auto[lbp,rbp]=infixBP(k);if(lbp<minBP)break;
        if(k==JsTkKind::Question){advance();ConditionalData d;d.test=std::move(lhs);d.cons=parseAssignExpr();expect(JsTkKind::Colon);d.alt=parseAssignExpr();lhs=makeNode(NodeKind::ConditionalExpr,std::move(d),l);continue;}
        if(k==JsTkKind::Dot||k==JsTkKind::LBracket||k==JsTkKind::LParen||k==JsTkKind::QuestionDot){lhs=parseCallOrMember(std::move(lhs));continue;}
        if(isAssignOp(k)){std::string op=tokenToOp(k);advance();AssignExprData d;d.op=op;d.left=std::move(lhs);d.right=parseExpr(rbp);lhs=makeNode(NodeKind::AssignExpr,std::move(d),l);continue;}
        if(k==JsTkKind::Comma&&minBP<=1){advance();SequenceExprData d;if(lhs->kind==NodeKind::SequenceExpr){d=std::move(lhs->as<SequenceExprData>());}else{d.exprs.push_back(std::move(lhs));}d.exprs.push_back(parseExpr(2));lhs=makeNode(NodeKind::SequenceExpr,std::move(d),l);continue;}
        bool isLog=(k==JsTkKind::AmpAmp||k==JsTkKind::PipePipe||k==JsTkKind::QuestionQuestion);std::string op=tokenToOp(k);advance();AstPtr rhs=parseExpr(rbp);
        if(isLog){LogicalExprData d;d.op=op;d.left=std::move(lhs);d.right=std::move(rhs);lhs=makeNode(NodeKind::LogicalExpr,std::move(d),l);}
        else{BinaryExprData d;d.op=op;d.left=std::move(lhs);d.right=std::move(rhs);lhs=makeNode(NodeKind::BinaryExpr,std::move(d),l);}
    }
    return lhs;
}

AstPtr JsParser::parseAssignExpr(){return parseExpr(3);}

AstPtr JsParser::parseUnaryExpr(){
    auto l=loc();using K=JsTkKind;auto k=cur().kind;
    auto makeUnary=[&](const std::string&op)->AstPtr{advance();UnaryExprData d;d.op=op;d.prefix=true;d.arg=parseUnaryExpr();return makeNode(NodeKind::UnaryExpr,std::move(d),l);};
    if(k==K::Bang)return makeUnary("!");if(k==K::Tilde)return makeUnary("~");if(k==K::KW_typeof)return makeUnary("typeof");if(k==K::KW_void)return makeUnary("void");if(k==K::KW_delete)return makeUnary("delete");if(k==K::Minus)return makeUnary("-");if(k==K::Plus)return makeUnary("+");
    if(k==K::PlusPlus||k==K::MinusMinus){std::string op=advance().value;UpdateExprData d;d.op=op;d.prefix=true;d.arg=parseUnaryExpr();return makeNode(NodeKind::UpdateExpr,std::move(d),l);}
    if(k==K::KW_await&&(m_inAsync||m_strict)){advance();AwaitExprData d;d.arg=parseUnaryExpr();return makeNode(NodeKind::AwaitExpr,std::move(d),l);}
    if(k==K::KW_yield&&m_inGenerator){advance();YieldExprData d;d.delegate=eat(K::Star);if(!cur().hadNewlineBefore&&!checkAny({K::Semicolon,K::RBrace,K::RParen,K::RBracket,K::Comma,K::EndOfFile}))d.arg=parseAssignExpr();return makeNode(NodeKind::YieldExpr,std::move(d),l);}
    return parseUpdateExpr();
}

AstPtr JsParser::parseUpdateExpr(){
    auto l=loc();AstPtr expr=parseCallOrMember(parsePrimaryExpr());using K=JsTkKind;
    if(!cur().hadNewlineBefore&&(check(K::PlusPlus)||check(K::MinusMinus))){UpdateExprData d;d.op=advance().value;d.prefix=false;d.arg=std::move(expr);return makeNode(NodeKind::UpdateExpr,std::move(d),l);}
    return expr;
}

AstPtr JsParser::parseCallOrMember(AstPtr callee,bool inNew){
    if(!callee)return nullptr;using K=JsTkKind;
    while(true){
        auto l=callee?SrcLoc{callee->loc.line,callee->loc.col}:loc();
        if(check(K::Dot)){advance();MemberExprData d;d.computed=false;d.optional=false;d.object=std::move(callee);IdentData id;bool isPriv=check(K::PrivateName);id.name=(isPriv?"#":"")+advance().value;d.property=makeNode(NodeKind::Identifier,id,loc());callee=makeNode(NodeKind::MemberExpr,std::move(d),l);}
        else if(check(K::LBracket)){advance();MemberExprData d;d.computed=true;d.optional=false;d.object=std::move(callee);d.property=parseExpr();expect(K::RBracket);callee=makeNode(NodeKind::MemberExpr,std::move(d),l);}
        else if(check(K::QuestionDot)){
            advance();
            if(check(K::LParen)){advance();CallExprData d;d.optional=true;d.callee=std::move(callee);while(!check(K::RParen)&&!check(K::EndOfFile)){if(eat(K::DotDotDot)){SpreadExprData s;s.arg=parseAssignExpr();d.args.push_back(makeNode(NodeKind::SpreadExpr,std::move(s),loc()));}else d.args.push_back(parseAssignExpr());if(!eat(K::Comma))break;}expect(K::RParen);callee=makeNode(NodeKind::CallExpr,std::move(d),l);}
            else if(check(K::LBracket)){advance();MemberExprData d;d.computed=true;d.optional=true;d.object=std::move(callee);d.property=parseExpr();expect(K::RBracket);callee=makeNode(NodeKind::MemberExpr,std::move(d),l);}
            else{MemberExprData d;d.computed=false;d.optional=true;d.object=std::move(callee);IdentData id;bool isPriv=check(K::PrivateName);id.name=(isPriv?"#":"")+advance().value;d.property=makeNode(NodeKind::Identifier,id,loc());callee=makeNode(NodeKind::MemberExpr,std::move(d),l);}
        }
        else if(check(K::LParen)&&!inNew){advance();CallExprData d;d.optional=false;d.callee=std::move(callee);while(!check(K::RParen)&&!check(K::EndOfFile)){if(eat(K::DotDotDot)){SpreadExprData s;s.arg=parseAssignExpr();d.args.push_back(makeNode(NodeKind::SpreadExpr,std::move(s),loc()));}else d.args.push_back(parseAssignExpr());if(!eat(K::Comma))break;}expect(K::RParen);callee=makeNode(NodeKind::CallExpr,std::move(d),l);}
        else if(check(K::TemplateHead)||check(K::TemplateNoSub)){auto tmpl=parseTemplateLiteral();TaggedTemplateData d;d.tag=std::move(callee);d.quasi=std::move(tmpl);callee=makeNode(NodeKind::TaggedTemplateExpr,std::move(d),l);}
        else break;
    }
    return callee;
}

AstPtr JsParser::parsePrimaryExpr(){
    auto l=loc();using K=JsTkKind;
    switch(cur().kind){
    case K::KW_null:{advance();LiteralData d;d.litKind=LiteralData::LitKind::Null;return makeNode(NodeKind::Literal,d,l);}
    case K::KW_true:{advance();LiteralData d;d.litKind=LiteralData::LitKind::Bool;d.boolVal=true;return makeNode(NodeKind::Literal,d,l);}
    case K::KW_false:{advance();LiteralData d;d.litKind=LiteralData::LitKind::Bool;d.boolVal=false;return makeNode(NodeKind::Literal,d,l);}
    case K::Number:{auto&t=advance();LiteralData d;d.litKind=LiteralData::LitKind::Number;d.numVal=t.number;d.strVal=t.value;return makeNode(NodeKind::Literal,d,l);}
    case K::BigInt:{auto&t=advance();LiteralData d;d.litKind=LiteralData::LitKind::BigInt;d.strVal=t.value;return makeNode(NodeKind::Literal,d,l);}
    case K::String:{auto&t=advance();LiteralData d;d.litKind=LiteralData::LitKind::String;d.strVal=t.value;return makeNode(NodeKind::Literal,d,l);}
    case K::Regex:{auto&t=advance();LiteralData d;d.litKind=LiteralData::LitKind::Regex;d.strVal=t.value;return makeNode(NodeKind::Literal,d,l);}
    case K::KW_this:{advance();return makeNode(NodeKind::This,ThisData{},l);}
    case K::KW_super:{advance();return makeNode(NodeKind::Super,SuperData{},l);}
    case K::TemplateNoSub:case K::TemplateHead:return parseTemplateLiteral();
    case K::LBracket:return parseArrayExpr();
    case K::LBrace:return parseObjectExpr();
    case K::KW_function:{advance();bool isStar=eat(K::Star);return parseFunctionExpr(false,isStar);}
    case K::KW_async:{
        if(cur(1).kind==K::KW_function&&!cur(1).hadNewlineBefore){advance();advance();bool isStar=eat(K::Star);return parseFunctionExpr(true,isStar);}
        advance();IdentData id;id.name="async";AstPtr asyncId=makeNode(NodeKind::Identifier,id,l);
        if(check(K::Arrow)){advance();FunctionData fd;fd.isAsync=true;if(check(K::LBrace))fd.body=parseBlockStatement();else{ExprStmtData e;e.expr=parseAssignExpr();fd.body=makeNode(NodeKind::ExprStmt,std::move(e),l);}return makeNode(NodeKind::ArrowExpr,std::move(fd),l);}
        if(check(K::LParen)||(check(K::Identifier)&&!cur().hadNewlineBefore)){AstList params;if(check(K::LParen)){params=parseParams();}else{IdentData pid;pid.name=advance().value;params.push_back(makeNode(NodeKind::Identifier,pid,l));}expect(K::Arrow);FunctionData fd;fd.isAsync=true;fd.params=std::move(params);if(check(K::LBrace))fd.body=parseBlockStatement();else{ExprStmtData e;e.expr=parseAssignExpr();fd.body=makeNode(NodeKind::ExprStmt,std::move(e),l);}return makeNode(NodeKind::ArrowExpr,std::move(fd),l);}
        return asyncId;}
    case K::KW_class:{advance();return parseClassDecl(true);}
    case K::KW_import:{advance();if(eat(K::Dot)){std::string prop=advance().value;MetaPropData d;d.meta="import";d.prop=prop;return makeNode(NodeKind::MetaProperty,std::move(d),l);}expect(K::LParen);ImportExprData d;d.source=parseAssignExpr();expect(K::RParen);return makeNode(NodeKind::ImportExpr,std::move(d),l);}
    case K::KW_new:{advance();if(check(K::Dot)){advance();std::string prop=advance().value;MetaPropData d;d.meta="new";d.prop=prop;return makeNode(NodeKind::MetaProperty,std::move(d),l);}NewExprData d;d.callee=parseCallOrMember(parsePrimaryExpr(),true);if(check(K::LParen)){advance();while(!check(K::RParen)&&!check(K::EndOfFile)){if(eat(K::DotDotDot)){SpreadExprData s;s.arg=parseAssignExpr();d.args.push_back(makeNode(NodeKind::SpreadExpr,std::move(s),l));}else d.args.push_back(parseAssignExpr());if(!eat(K::Comma))break;}expect(K::RParen);}return makeNode(NodeKind::NewExpr,std::move(d),l);}
    case K::LParen:return parseArrowOrParenExpr();
    default:{
        if(check(K::Identifier)||checkAny({K::KW_let,K::KW_of,K::KW_static,K::KW_get,K::KW_set,K::KW_async,K::KW_from,K::KW_as,K::KW_meta,K::KW_target,K::KW_using,K::KW_accessor,K::KW_override})){
            std::string name=advance().value;
            if(check(K::Arrow)&&!cur().hadNewlineBefore){advance();FunctionData fd;IdentData pid;pid.name=name;fd.params.push_back(makeNode(NodeKind::Identifier,pid,l));if(check(K::LBrace))fd.body=parseBlockStatement();else{ExprStmtData e;e.expr=parseAssignExpr();fd.body=makeNode(NodeKind::ExprStmt,std::move(e),l);}return makeNode(NodeKind::ArrowExpr,std::move(fd),l);}
            IdentData id;id.name=name;return makeNode(NodeKind::Identifier,id,l);
        }
        if(check(K::PrivateName)){IdentData id;id.name="#"+advance().value;return makeNode(NodeKind::Identifier,id,l);}
        error("Unexpected token in expression");advance();LiteralData d;d.litKind=LiteralData::LitKind::Null;return makeNode(NodeKind::Literal,d,l);
    }
    }
}

AstPtr JsParser::parseArrowOrParenExpr(){
    auto l=loc();using K=JsTkKind;advance();
    if(check(K::RParen)){advance();expect(K::Arrow);FunctionData fd;if(check(K::LBrace))fd.body=parseBlockStatement();else{ExprStmtData e;e.expr=parseAssignExpr();fd.body=makeNode(NodeKind::ExprStmt,std::move(e),l);}return makeNode(NodeKind::ArrowExpr,std::move(fd),l);}
    AstList items;bool hasRest[[maybe_unused]]=false;
    while(!check(K::RParen)&&!check(K::EndOfFile)){auto il=loc();if(eat(K::DotDotDot)){RestElemData r;r.arg=parsePattern();items.push_back(makeNode(NodeKind::RestElement,std::move(r),il));hasRest=true;break;}items.push_back(parseAssignExpr());if(!eat(K::Comma))break;}
    expect(K::RParen);
    if(check(K::Arrow)&&!cur().hadNewlineBefore){advance();FunctionData fd;for(auto&item:items)fd.params.push_back(std::move(item));if(check(K::LBrace))fd.body=parseBlockStatement();else{ExprStmtData e;e.expr=parseAssignExpr();fd.body=makeNode(NodeKind::ExprStmt,std::move(e),l);}return makeNode(NodeKind::ArrowExpr,std::move(fd),l);}
    if(items.empty()){LiteralData d;d.litKind=LiteralData::LitKind::Null;return makeNode(NodeKind::Literal,d,l);}
    if(items.size()==1)return std::move(items[0]);
    SequenceExprData sd;for(auto&i:items)sd.exprs.push_back(std::move(i));return makeNode(NodeKind::SequenceExpr,std::move(sd),l);
}

AstPtr JsParser::parseFunctionExpr(bool isAsync,bool isStar){
    auto l=loc();FunctionData fd;fd.isAsync=isAsync;fd.isGenerator=isStar;fd.isExpression=true;using K=JsTkKind;
    if(check(K::Identifier)||checkAny({K::KW_let,K::KW_get,K::KW_set,K::KW_static})){IdentData id;id.name=advance().value;fd.id=makeNode(NodeKind::Identifier,id,l);}
    bool pA=m_inAsync,pG=m_inGenerator;m_inAsync=isAsync;m_inGenerator=isStar;
    fd.params=parseParams();fd.body=parseBlockStatement();
    m_inAsync=pA;m_inGenerator=pG;return makeNode(NodeKind::FunctionExpr,std::move(fd),l);
}

AstPtr JsParser::parseArrayExpr(){
    auto l=loc();using K=JsTkKind;expect(K::LBracket);ArrayExprData d;
    while(!check(K::RBracket)&&!check(K::EndOfFile)){if(check(K::Comma)){d.elements.push_back(nullptr);advance();continue;}if(eat(K::DotDotDot)){SpreadExprData s;s.arg=parseAssignExpr();d.elements.push_back(makeNode(NodeKind::SpreadExpr,std::move(s),l));}else d.elements.push_back(parseAssignExpr());if(!eat(K::Comma))break;}
    expect(K::RBracket);return makeNode(NodeKind::ArrayExpr,std::move(d),l);
}

AstPtr JsParser::parseObjectExpr(){
    auto l=loc();using K=JsTkKind;expect(K::LBrace);ObjectExprData d;
    while(!check(K::RBrace)&&!check(K::EndOfFile)){
        auto pl=loc();
        if(eat(K::DotDotDot)){PropertyData prop;prop.spread=true;prop.kind="init";SpreadExprData s;s.arg=parseAssignExpr();prop.value=makeNode(NodeKind::SpreadExpr,std::move(s),pl);d.properties.push_back(makeNode(NodeKind::Property,std::move(prop),pl));if(!eat(K::Comma))break;continue;}
        bool computed=false,isAsync=false,isStar=false;std::string propKind="init";
        if(check(K::KW_async)&&cur(1).kind!=K::LParen&&!cur(1).hadNewlineBefore){advance();isAsync=true;if(eat(K::Star))isStar=true;}
        else if((check(K::KW_get)||check(K::KW_set))&&cur(1).kind!=K::Colon&&cur(1).kind!=K::Comma&&cur(1).kind!=K::RBrace)propKind=advance().value;
        if(eat(K::Star))isStar=true;
        AstPtr key;
        if(eat(K::LBracket)){computed=true;key=parseAssignExpr();expect(K::RBracket);}
        else{auto kl=loc();std::string name=advance().value;IdentData id;id.name=name;key=makeNode(NodeKind::Identifier,id,kl);}
        PropertyData prop;prop.kind=propKind;prop.computed=computed;prop.key=std::move(key);
        if(check(K::Colon)){advance();prop.value=parseAssignExpr();}
        else if(check(K::LParen)){FunctionData fd;fd.isAsync=isAsync;fd.isGenerator=isStar;fd.isExpression=true;fd.params=parseParams();fd.body=parseBlockStatement();prop.value=makeNode(NodeKind::FunctionExpr,std::move(fd),pl);}
        else{prop.shorthand=true;IdentData id2;id2.name=prop.key->as<IdentData>().name;prop.value=makeNode(NodeKind::Identifier,id2,pl);}
        d.properties.push_back(makeNode(NodeKind::Property,std::move(prop),pl));if(!eat(K::Comma))break;
    }
    expect(K::RBrace);return makeNode(NodeKind::ObjectExpr,std::move(d),l);
}

AstPtr JsParser::parseTemplateLiteral(AstPtr){
    auto l=loc();using K=JsTkKind;TemplateLiteralData d;
    if(check(K::TemplateNoSub)){auto&t=advance();TemplateElementData qd;qd.cooked=t.value;qd.raw=t.value;qd.tail=true;d.quasis.push_back(makeNode(NodeKind::TemplateElement,std::move(qd),l));return makeNode(NodeKind::TemplateLiteral,std::move(d),l);}
    if(check(K::TemplateHead)){auto&t=advance();TemplateElementData qd;qd.cooked=t.value;qd.raw=t.value;qd.tail=false;d.quasis.push_back(makeNode(NodeKind::TemplateElement,std::move(qd),l));}
    while(true){
        d.expressions.push_back(parseExpr());
        if(check(K::TemplateMiddle)){auto&t=advance();TemplateElementData qd;qd.cooked=t.value;qd.raw=t.value;qd.tail=false;d.quasis.push_back(makeNode(NodeKind::TemplateElement,std::move(qd),l));}
        else if(check(K::TemplateTail)){auto&t=advance();TemplateElementData qd;qd.cooked=t.value;qd.raw=t.value;qd.tail=true;d.quasis.push_back(makeNode(NodeKind::TemplateElement,std::move(qd),l));break;}
        else break;
    }
    return makeNode(NodeKind::TemplateLiteral,std::move(d),l);
}

} // namespace Quarix::JS
