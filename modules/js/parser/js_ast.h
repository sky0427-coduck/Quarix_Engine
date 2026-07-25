#pragma once
#include <string>
#include <vector>
#include <memory>
#include <variant>
#include <cstdint>

// ============================================================
// Quarix JS Module - AST Node 정의  (ES2024 / ES15)
// ============================================================

namespace Quarix::JS {

enum class NodeKind {
    Program,
    VarDecl, FunctionDecl, ClassDecl, ImportDecl, ExportDecl,
    BlockStmt, ExprStmt, IfStmt, WhileStmt, DoWhileStmt,
    ForStmt, ForInStmt, ForOfStmt, ReturnStmt, ThrowStmt,
    TryStmt, SwitchStmt, BreakStmt, ContinueStmt,
    LabeledStmt, WithStmt, DebuggerStmt, EmptyStmt,
    Literal, Identifier, This, Super,
    TemplateLiteral, ArrayExpr, ObjectExpr,
    FunctionExpr, ArrowExpr, ClassExpr,
    UnaryExpr, BinaryExpr, LogicalExpr, UpdateExpr, AssignExpr,
    ConditionalExpr, CallExpr, NewExpr, MemberExpr,
    TaggedTemplateExpr, SequenceExpr, SpreadExpr,
    YieldExpr, AwaitExpr, MetaProperty, ImportExpr,
    ArrayPattern, ObjectPattern, RestElement, AssignPattern,
    ClassBody, MethodDef, PropertyDef,
    SwitchCase, CatchClause, Property, TemplateElement,
};

struct AstNode;
using AstPtr  = std::unique_ptr<AstNode>;
using AstList = std::vector<AstPtr>;

struct SrcLoc { uint32_t line=0, col=0; };

struct ProgramData      { AstList body; bool isModule=false; };
struct BlockStmtData    { AstList body; };
struct ExprStmtData     { AstPtr expr; };
struct EmptyStmtData    {};
struct DebuggerStmtData {};

struct VarDeclData {
    std::string kind;
    struct Declarator { AstPtr id; AstPtr init; };
    std::vector<Declarator> declarators;
};

struct FunctionData {
    AstPtr  id; AstList params; AstPtr body;
    bool isAsync=false, isGenerator=false, isExpression=false;
};

struct ClassData    { AstPtr id, superClass, body; };
struct ClassBodyData{ AstList members; };

struct MethodDefData {
    AstPtr key, value; std::string kind;
    bool isStatic=false, isPrivate=false, computed=false;
};
struct PropertyDefData {
    AstPtr key, value;
    bool isStatic=false, isPrivate=false, computed=false;
};

struct IfStmtData    { AstPtr test, cons, alt; };
struct WhileStmtData { AstPtr test, body; };
struct DoWhileData   { AstPtr test, body; };
struct ForStmtData   { AstPtr init, test, update, body; };
struct ForInOfData   { AstPtr left, right, body; bool isOf=false, isAwait=false; };
struct ReturnStmtData  { AstPtr arg; };
struct ThrowStmtData   { AstPtr arg; };
struct BreakStmtData   { std::string label; };
struct ContinueStmtData{ std::string label; };
struct LabeledStmtData { std::string label; AstPtr body; };
struct WithStmtData    { AstPtr object, body; };
struct TryStmtData     { AstPtr block, handler, finalizer; };
struct CatchClauseData { AstPtr param, body; };
struct SwitchStmtData  { AstPtr discriminant; AstList cases; };
struct SwitchCaseData  { AstPtr test; AstList consequent; };

struct LiteralData {
    enum class LitKind { Null, Bool, Number, String, BigInt, Regex } litKind;
    bool boolVal=false; double numVal=0.0; std::string strVal;
};

struct IdentData { std::string name; };
struct ThisData  {};
struct SuperData {};

struct TemplateLiteralData { AstList quasis, expressions; };
struct TemplateElementData { std::string cooked, raw; bool tail=false; };

struct ArrayExprData  { AstList elements; };
struct ObjectExprData { AstList properties; };
struct PropertyData   { AstPtr key, value; std::string kind; bool shorthand=false, computed=false, spread=false; };

struct UnaryExprData   { std::string op; AstPtr arg; bool prefix=true; };
struct BinaryExprData  { std::string op; AstPtr left, right; };
struct LogicalExprData { std::string op; AstPtr left, right; };
struct UpdateExprData  { std::string op; AstPtr arg; bool prefix=true; };
struct AssignExprData  { std::string op; AstPtr left, right; };
struct ConditionalData { AstPtr test, cons, alt; };
struct CallExprData    { AstPtr callee; AstList args; bool optional=false; };
struct NewExprData     { AstPtr callee; AstList args; };
struct MemberExprData  { AstPtr object, property; bool computed=false, optional=false; };

struct TaggedTemplateData { AstPtr tag, quasi; };
struct SequenceExprData   { AstList exprs; };
struct SpreadExprData     { AstPtr arg; };
struct YieldExprData      { AstPtr arg; bool delegate=false; };
struct AwaitExprData      { AstPtr arg; };
struct MetaPropData       { std::string meta, prop; };
struct ImportExprData     { AstPtr source; };

struct ArrayPatternData  { AstList elements; };
struct ObjectPatternData { AstList properties; };
struct RestElemData      { AstPtr arg; };
struct AssignPatternData { AstPtr left, right; };

struct ImportDeclData {
    struct Specifier { std::string imported, local; };
    std::string source; std::vector<Specifier> specifiers; bool sideEffectOnly=false;
};
struct ExportDeclData {
    AstPtr declaration; AstList specifiers; std::string source;
    bool isDefault=false, isStar=false;
};

struct AstNode {
    NodeKind kind; SrcLoc loc;
    std::variant<
        ProgramData, BlockStmtData, ExprStmtData, EmptyStmtData, DebuggerStmtData,
        VarDeclData, FunctionData, ClassData, ClassBodyData, MethodDefData, PropertyDefData,
        IfStmtData, WhileStmtData, DoWhileData, ForStmtData, ForInOfData,
        ReturnStmtData, ThrowStmtData, BreakStmtData, ContinueStmtData,
        LabeledStmtData, WithStmtData, TryStmtData, CatchClauseData,
        SwitchStmtData, SwitchCaseData,
        LiteralData, IdentData, ThisData, SuperData,
        TemplateLiteralData, TemplateElementData,
        ArrayExprData, ObjectExprData, PropertyData,
        UnaryExprData, BinaryExprData, LogicalExprData, UpdateExprData,
        AssignExprData, ConditionalData,
        CallExprData, NewExprData, MemberExprData,
        TaggedTemplateData, SequenceExprData, SpreadExprData,
        YieldExprData, AwaitExprData, MetaPropData, ImportExprData,
        ArrayPatternData, ObjectPatternData, RestElemData, AssignPatternData,
        ImportDeclData, ExportDeclData
    > data;
    template<typename T> T&       as()       { return std::get<T>(data); }
    template<typename T> const T& as() const { return std::get<T>(data); }
};

template<typename T>
AstPtr makeNode(NodeKind kind, T&& data, SrcLoc loc={}) {
    auto n=std::make_unique<AstNode>(); n->kind=kind; n->loc=loc; n->data=std::forward<T>(data); return n;
}

} // namespace Quarix::JS
