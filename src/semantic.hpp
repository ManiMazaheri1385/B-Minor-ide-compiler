#pragma once
#include <unordered_map>
#include <vector>
#include "ast.hpp"
#include "diagnostic.hpp"
#include "symbol_table.hpp"
#include "types.hpp"

namespace bminor {

class SemanticAnalyzer {
public:
    SemanticAnalyzer() = default;

    void analyze(Node& program);

    const SymbolTable& symbolTable() const { return table_; }
    SymbolTable& symbolTable() { return table_; }
    const std::vector<Diagnostic>& diagnostics() const { return diags_; }

private:
    SymbolTable table_;
    std::vector<Diagnostic> diags_;
    TypePtr currentReturnType_;
    std::unordered_map<const Node*, Symbol*> declSymbols_;
    std::unordered_map<const Node*, TypePtr> nodeTypes_;

    void emit(Diagnostic::Severity sev,
              const SourceLocation& loc,
              std::size_t length,
              const std::string& code,
              const std::string& msg);
    void emitError(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg);
    void emitWarning(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg);
    void emitInfo(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg);

    // Type AST -> semantic TypePtr
    TypePtr resolveTypeNode(const Node* typeNode, bool allowUnsizedArray, bool allowVoid);
    std::optional<int> evaluateConstInt(const Node* expr) const;

    // Pass 1: global declaration scan (forward references & prototypes)
    void collectTopLevelDecl(Node& decl);

    // Pass 2: name resolution & type checking
    void checkTopLevelDecl(Node& decl);
    void checkFunctionBody(Node& fnDecl, Symbol* fnSym);
    void checkLocalDecl(Node& decl);
    void checkBlockStatements(Node& block);
    void checkStmt(Node& stmt);
    void checkInitializer(const TypePtr& expected, Node& initNode);
    TypePtr checkExpr(Node& expr, bool isWriteTarget = false);
    TypePtr checkAssign(Node& expr);
    TypePtr checkBinary(Node& expr);
    TypePtr checkUnary(Node& expr);
    TypePtr checkPostfix(Node& expr);
    TypePtr checkCall(Node& expr);
    TypePtr checkIndex(Node& expr, bool isWriteTarget);

    void reportUnusedSymbols();
    void annotate(Node& node, const TypePtr& t);
};

}
