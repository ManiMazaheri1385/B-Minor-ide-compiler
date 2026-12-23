#pragma once
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "token.hpp"

namespace bminor {

enum class NodeKind {
    Program,
    // declarations
    VarDecl, FuncDecl, Param,
    // types
    SimpleType, ArrayType,
    // statements
    Block, IfStmt, ForStmt, WhileStmt, ReturnStmt, PrintStmt, ExprStmt,
    // expressions
    AssignExpr, BinaryExpr, UnaryExpr, PostfixExpr, CallExpr, IndexExpr, ArrayInit,
    // leaves
    Identifier, IntLiteral, BoolLiteral, StringLiteral, CharLiteral,
    // produced by error recovery
    Error
};

const char* nodeKindName(NodeKind k);

struct Node;
using NodePtr = std::unique_ptr<Node>;

struct Node {
    NodeKind kind;
    SourceLocation loc;
    SourceLocation endLoc;
    std::string text;
    int tokenIndex = -1;
    int symbolId = -1;
    std::optional<std::string> type;
    std::vector<std::pair<std::string, NodePtr>> children;

    Node(NodeKind k, SourceLocation l, std::string t = "", int tokIdx = -1)
        : kind(k), loc(std::move(l)), endLoc(loc), text(std::move(t)), tokenIndex(tokIdx) {}

    void add(const std::string& label, NodePtr child);
    void addItem(const std::string& label, NodePtr child);
    const Node* child(const std::string& label) const;
    bool isLeaf() const {
        return children.empty();
    }
};

void dumpAst(const Node& n, std::ostream& os, int depth = 0, const std::string& label = "");
void walk(const Node& n, const std::function<void(const Node&)>& visit);
}
