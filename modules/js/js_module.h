#pragma once
#include "../../core/module.h"
#include "./lexer/js_lexer.h"
#include "./parser/js_parser.h"
#include "./parser/js_ast.h"
#include <string>
#include <vector>
#include <iostream>

// ============================================================
// Quarix JS Module - 외부 인터페이스 + DOM 자동 로드 파이프라인
// Lexer -> Parser -> AST (Runtime은 v0.3 목표)
// ============================================================

namespace Quarix::JS {

struct ScriptResult {
    std::string  src;
    bool         parseOk = false;
    std::vector<ParseError> parseErrors;
};

inline void dumpAst(const AstNode* node, int indent = 0) {
    if (!node) { std::cout << std::string(indent*2,' ') << "<null>\n"; return; }
    std::string pad(indent*2,' ');
    auto kindName=[](NodeKind k)->const char*{
        switch(k){
#define NK(x) case NodeKind::x: return #x
        NK(Program);NK(VarDecl);NK(FunctionDecl);NK(ClassDecl);NK(ImportDecl);NK(ExportDecl);
        NK(BlockStmt);NK(ExprStmt);NK(IfStmt);NK(WhileStmt);NK(DoWhileStmt);
        NK(ForStmt);NK(ForInStmt);NK(ForOfStmt);NK(ReturnStmt);NK(ThrowStmt);
        NK(TryStmt);NK(SwitchStmt);NK(BreakStmt);NK(ContinueStmt);
        NK(LabeledStmt);NK(DebuggerStmt);NK(EmptyStmt);NK(WithStmt);
        NK(Literal);NK(Identifier);NK(This);NK(Super);
        NK(TemplateLiteral);NK(TemplateElement);
        NK(ArrayExpr);NK(ObjectExpr);NK(FunctionExpr);NK(ArrowExpr);NK(ClassExpr);
        NK(UnaryExpr);NK(BinaryExpr);NK(LogicalExpr);NK(UpdateExpr);NK(AssignExpr);
        NK(ConditionalExpr);NK(CallExpr);NK(NewExpr);NK(MemberExpr);
        NK(TaggedTemplateExpr);NK(SequenceExpr);NK(SpreadExpr);
        NK(YieldExpr);NK(AwaitExpr);NK(MetaProperty);NK(ImportExpr);
        NK(ArrayPattern);NK(ObjectPattern);NK(RestElement);NK(AssignPattern);
        NK(ClassBody);NK(MethodDef);NK(PropertyDef);
        NK(SwitchCase);NK(CatchClause);NK(Property);
#undef NK
        default:return "?";
        }
    };
    std::cout<<pad<<kindName(node->kind);
    if(node->kind==NodeKind::Identifier) std::cout<<" ["<<node->as<IdentData>().name<<"]";
    else if(node->kind==NodeKind::Literal){
        auto&ld=node->as<LiteralData>();
        switch(ld.litKind){
        case LiteralData::LitKind::Null:   std::cout<<" null"; break;
        case LiteralData::LitKind::Bool:   std::cout<<(ld.boolVal?" true":" false"); break;
        case LiteralData::LitKind::Number: std::cout<<" "<<ld.numVal; break;
        case LiteralData::LitKind::String: std::cout<<" \""<<ld.strVal<<"\""; break;
        case LiteralData::LitKind::BigInt: std::cout<<" "<<ld.strVal<<"n"; break;
        case LiteralData::LitKind::Regex:  std::cout<<" /"<<ld.strVal; break;
        }
    } else if(node->kind==NodeKind::BinaryExpr) std::cout<<" ["<<node->as<BinaryExprData>().op<<"]";
    else if(node->kind==NodeKind::VarDecl) std::cout<<" ["<<node->as<VarDeclData>().kind<<"]";
    else if(node->kind==NodeKind::FunctionDecl||node->kind==NodeKind::FunctionExpr)
        std::cout<<(node->as<FunctionData>().isAsync?" async":"")<<(node->as<FunctionData>().isGenerator?" *":"");
    std::cout<<"\n";
    auto dumpList=[&](const AstList&list){for(auto&c:list)dumpAst(c.get(),indent+1);};
    switch(node->kind){
    case NodeKind::Program:    dumpList(node->as<ProgramData>().body); break;
    case NodeKind::BlockStmt:  dumpList(node->as<BlockStmtData>().body); break;
    case NodeKind::ExprStmt:   dumpAst(node->as<ExprStmtData>().expr.get(),indent+1); break;
    case NodeKind::VarDecl:    for(auto&d:node->as<VarDeclData>().declarators){dumpAst(d.id.get(),indent+1);if(d.init)dumpAst(d.init.get(),indent+2);} break;
    case NodeKind::FunctionDecl:case NodeKind::FunctionExpr:case NodeKind::ArrowExpr:
        {auto&fd=node->as<FunctionData>();dumpList(fd.params);dumpAst(fd.body.get(),indent+1);break;}
    case NodeKind::IfStmt:     {auto&d=node->as<IfStmtData>();dumpAst(d.test.get(),indent+1);dumpAst(d.cons.get(),indent+1);if(d.alt)dumpAst(d.alt.get(),indent+1);break;}
    case NodeKind::ReturnStmt: dumpAst(node->as<ReturnStmtData>().arg.get(),indent+1); break;
    case NodeKind::BinaryExpr: {auto&d=node->as<BinaryExprData>();dumpAst(d.left.get(),indent+1);dumpAst(d.right.get(),indent+1);break;}
    case NodeKind::CallExpr:   {auto&d=node->as<CallExprData>();dumpAst(d.callee.get(),indent+1);dumpList(d.args);break;}
    case NodeKind::MemberExpr: {auto&d=node->as<MemberExprData>();dumpAst(d.object.get(),indent+1);dumpAst(d.property.get(),indent+1);break;}
    case NodeKind::AssignExpr: {auto&d=node->as<AssignExprData>();dumpAst(d.left.get(),indent+1);dumpAst(d.right.get(),indent+1);break;}
    case NodeKind::ArrayExpr:  dumpList(node->as<ArrayExprData>().elements); break;
    case NodeKind::ClassDecl:case NodeKind::ClassExpr:
        {auto&d=node->as<ClassData>();if(d.id)dumpAst(d.id.get(),indent+1);dumpAst(d.body.get(),indent+1);break;}
    default:break;
    }
}

class JsModule : public IModule {
public:
    const char* name()    const override { return "JS"; }
    const char* version() const override { return "0.1.0"; }
    bool init() override { m_active=true; return true; }
    void shutdown() override { m_active=false; }

    ScriptResult parse(const std::string& src, bool isModule=false) {
        ScriptResult r; r.src=src;
        JsParser parser;
        m_lastAst=parser.parse(src,isModule);
        r.parseOk=!parser.hasErrors();
        r.parseErrors=parser.errors();
        return r;
    }

    std::vector<ScriptResult> runScripts(const std::vector<std::string>& scripts, bool isModule=false) {
        std::vector<ScriptResult> results;
        for(auto&src:scripts){if(src.empty())continue;results.push_back(parse(src,isModule));}
        return results;
    }

    const AstNode* lastAst() const { return m_lastAst.get(); }

private:
    AstPtr m_lastAst;
};

} // namespace Quarix::JS
