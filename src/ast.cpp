#include "ast.hpp"
#include <ostream>

namespace bminor {

const char* nodeKindName(NodeKind k) {
    switch (k) {
        case NodeKind::Program: return "Program";
        case NodeKind::VarDecl: return "VarDecl";
        case NodeKind::FuncDecl: return "FuncDecl";
        case NodeKind::Param: return "Param";
        case NodeKind::SimpleType: return "SimpleType";
        case NodeKind::ArrayType: return "ArrayType";
        case NodeKind::Block: return "Block";
        case NodeKind::IfStmt: return "IfStmt";
        case NodeKind::ForStmt: return "ForStmt";
        case NodeKind::WhileStmt: return "WhileStmt";
        case NodeKind::ReturnStmt: return "ReturnStmt";
        case NodeKind::PrintStmt: return "PrintStmt";
        case NodeKind::ExprStmt: return "ExprStmt";
        case NodeKind::AssignExpr: return "AssignExpr";
        case NodeKind::BinaryExpr: return "BinaryExpr";
        case NodeKind::UnaryExpr: return "UnaryExpr";
        case NodeKind::PostfixExpr: return "PostfixExpr";
        case NodeKind::CallExpr: return "CallExpr";
        case NodeKind::IndexExpr: return "IndexExpr";
        case NodeKind::ArrayInit: return "ArrayInit";
        case NodeKind::Identifier: return "Identifier";
        case NodeKind::IntLiteral: return "IntLiteral";
        case NodeKind::BoolLiteral: return "BoolLiteral";
        case NodeKind::StringLiteral: return "StringLiteral";
        case NodeKind::CharLiteral: return "CharLiteral";
        case NodeKind::Error: return "Error";
    }
    return "?";
}

void Node::add(const std::string& label, NodePtr child) {
    if (child) children.emplace_back(label, std::move(child));
}

void Node::addItem(const std::string& label, NodePtr child) {
    if (!child) return;
    std::size_t n = 0;
    const std::string prefix = label + "[";
    for (const auto& c : children)
        if (c.first.compare(0, prefix.size(), prefix) == 0) ++n;
    children.emplace_back(label + "[" + std::to_string(n) + "]", std::move(child));
}

const Node* Node::child(const std::string& label) const {
    for (const auto& c : children)
        if (c.first == label) return c.second.get();
    return nullptr;
}

void dumpAst(const Node& n, std::ostream& os, int depth, const std::string& label) {
    os << std::string(static_cast<std::size_t>(depth) * 2, ' ');
    if (!label.empty()) os << label << ": ";
    os << nodeKindName(n.kind);
    if (!n.text.empty()) os << "('" << n.text << "')";
    os << " @" << n.loc.line << ":" << n.loc.column;
    if (n.type) os << " : " << *n.type;
    os << "\n";
    for (const auto& c : n.children) dumpAst(*c.second, os, depth + 1, c.first);
}

void walk(const Node& n, const std::function<void(const Node&)>& visit) {
    visit(n);
    for (const auto& c : n.children) walk(*c.second, visit);
}

}
