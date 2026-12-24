#include "semantic.hpp"
#include <algorithm>
#include <stdexcept>

namespace bminor {

void SemanticAnalyzer::emit(Diagnostic::Severity sev,
                            const SourceLocation& loc,
                            std::size_t length,
                            const std::string& code,
                            const std::string& msg) {
    Diagnostic d;
    d.phase = Diagnostic::Phase::Semantic;
    d.severity = sev;
    d.loc = loc;
    d.length = length == 0 ? 1 : length;
    d.code = code;
    d.message = msg;
    diags_.push_back(std::move(d));
}

void SemanticAnalyzer::emitError(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg) {
    emit(Diagnostic::Severity::Error, loc, len, code, msg);
}

void SemanticAnalyzer::emitWarning(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg) {
    emit(Diagnostic::Severity::Warning, loc, len, code, msg);
}

void SemanticAnalyzer::emitInfo(const SourceLocation& loc, std::size_t len, const std::string& code, const std::string& msg) {
    emit(Diagnostic::Severity::Info, loc, len, code, msg);
}

void SemanticAnalyzer::annotate(Node& node, const TypePtr& t) {
    if (!t) return;
    nodeTypes_[&node] = t;
    if (!t->isError()) {
        node.type = t->str();
    }
}

std::optional<int> SemanticAnalyzer::evaluateConstInt(const Node* expr) const {
    if (!expr) return std::nullopt;
    if (expr->kind == NodeKind::IntLiteral) {
        try {
            long long v = std::stoll(expr->text);
            return static_cast<int>(v);
        } catch (...) {
            return std::nullopt;
        }
    }
    if (expr->kind == NodeKind::UnaryExpr && expr->text == "-") {
        auto v = evaluateConstInt(expr->child("operand"));
        if (v) return -(*v);
    }
    return std::nullopt;
}

TypePtr SemanticAnalyzer::resolveTypeNode(const Node* typeNode, bool allowUnsizedArray, bool allowVoid) {
    if (!typeNode) return makeErrorType();
    if (typeNode->kind == NodeKind::SimpleType) {
        TypePtr t = simpleTypeFromName(typeNode->text);
        if (t->kind == TypeKind::Void && !allowVoid) {
            emitError(typeNode->loc, typeNode->text.size(), "E2009",
                      "variable or parameter cannot have type 'void'");
            return makeErrorType();
        }
        return t;
    }
    if (typeNode->kind == NodeKind::ArrayType) {
        int size = -1;
        if (const Node* sz = typeNode->child("size")) {
            TypePtr szType = checkExpr(*const_cast<Node*>(sz));
            if (!szType->isError() && szType->kind != TypeKind::Integer) {
                emitError(sz->loc, std::max<std::size_t>(1, sz->text.size()), "E2011",
                          "array size must be of type 'integer', got '" + szType->str() + "'");
                return makeErrorType();
            }
            if (auto c = evaluateConstInt(sz)) {
                if (*c <= 0) {
                    emitError(sz->loc, sz->text.size(), "E2011",
                              "array size must be a positive integer");
                    return makeErrorType();
                }
                size = *c;
            }
        } else if (!allowUnsizedArray) {
            emitError(typeNode->loc, typeNode->text.size(), "E2010",
                      "array declaration must specify a constant size");
            return makeErrorType();
        }
        TypePtr elem = resolveTypeNode(typeNode->child("element"), allowUnsizedArray, false);
        return makeArrayType(elem, size);
    }
    return makeErrorType();
}

void SemanticAnalyzer::analyze(Node& program) {
    diags_.clear();
    declSymbols_.clear();
    nodeTypes_.clear();
    currentReturnType_ = nullptr;

    // Pass 1: collect all global variables, function prototypes, and function definitions.
    for (auto& entry : program.children) {
        if (entry.second) collectTopLevelDecl(*entry.second);
    }

    // Pass 2: resolve references and type-check initializers and function bodies.
    for (auto& entry : program.children) {
        if (entry.second) checkTopLevelDecl(*entry.second);
    }

    reportUnusedSymbols();
}

void SemanticAnalyzer::collectTopLevelDecl(Node& decl) {
    if (decl.kind == NodeKind::Error) return;

    if (decl.kind == NodeKind::VarDecl) {
        TypePtr t = resolveTypeNode(decl.child("type"), false, false);
        if (table_.lookupCurrent(decl.text)) {
            emitError(decl.loc, decl.text.size(), "E2002",
                      "duplicate declaration of '" + decl.text + "' in global scope");
            return;
        }
        // Global variables in B-Minor are zero-initialized by default unless explicitly set.
        Symbol* sym = table_.bind(decl.text, SymbolKind::Variable, t, decl.loc, true);
        sym->isDefined = true;
        decl.symbolId = sym->id;
        declSymbols_[&decl] = sym;
        annotate(decl, t);
        return;
    }

    if (decl.kind == NodeKind::FuncDecl) {
        const Node* retNode = decl.child("returnType");
        TypePtr retType = resolveTypeNode(retNode, false, true);
        if (retType->kind == TypeKind::Array) {
            emitError(retNode->loc, retNode->text.size(), "E2013",
                      "function cannot return an array type");
            retType = makeErrorType();
        }
        std::vector<TypePtr> paramTypes;
        std::vector<std::string> paramNames;
        for (const auto& ch : decl.children) {
            if (ch.first.rfind("param[", 0) == 0 && ch.second) {
                TypePtr pt = resolveTypeNode(ch.second->child("type"), true, false);
                paramTypes.push_back(pt);
                paramNames.push_back(ch.second->text);
            }
        }
        TypePtr fnType = makeFunctionType(retType, std::move(paramTypes), std::move(paramNames));
        const bool hasBody = (decl.child("body") != nullptr);

        if (Symbol* existing = table_.lookupCurrent(decl.text)) {
            if (existing->kind != SymbolKind::Function) {
                emitError(decl.loc, decl.text.size(), "E2002",
                          "'" + decl.text + "' redeclared as a function (previously declared as " +
                          symbolKindName(existing->kind) + ")");
                return;
            }
            if (!typeEquals(existing->type, fnType)) {
                emitError(decl.loc, decl.text.size(), "E2008",
                          "function '" + decl.text + "' signature does not match previous declaration: expected '" +
                          existing->type->signatureStr() + "', got '" + fnType->signatureStr() + "'");
                return;
            }
            if (existing->isDefined && hasBody) {
                emitError(decl.loc, decl.text.size(), "E2002",
                          "duplicate definition of function '" + decl.text + "'");
                return;
            }
            if (hasBody) {
                existing->isPrototype = false;
                existing->isDefined = true;
                existing->definitionLoc = decl.loc;
                if (existing->type && existing->type->kind == TypeKind::Function) {
                    existing->type->paramNames = fnType->paramNames;
                }
            }
            decl.symbolId = existing->id;
            declSymbols_[&decl] = existing;
            annotate(decl, existing->type);
            return;
        }

        Symbol* sym = table_.bind(decl.text, SymbolKind::Function, fnType, decl.loc, true);
        sym->isPrototype = !hasBody;
        sym->isDefined = hasBody;
        sym->isUsed = true; // functions are not reported as unused variables
        decl.symbolId = sym->id;
        declSymbols_[&decl] = sym;
        annotate(decl, fnType);
    }
}

void SemanticAnalyzer::checkTopLevelDecl(Node& decl) {
    if (decl.kind == NodeKind::VarDecl) {
        auto it = declSymbols_.find(&decl);
        if (it == declSymbols_.end()) return;
        Symbol* sym = it->second;
        if (const Node* init = decl.child("init")) {
            checkInitializer(sym->type, *const_cast<Node*>(init));
        }
        return;
    }
    if (decl.kind == NodeKind::FuncDecl) {
        auto it = declSymbols_.find(&decl);
        if (it == declSymbols_.end()) return;
        if (decl.child("body")) {
            checkFunctionBody(decl, it->second);
        }
    }
}

void SemanticAnalyzer::checkFunctionBody(Node& fnDecl, Symbol* fnSym) {
    Node* body = const_cast<Node*>(fnDecl.child("body"));
    if (!body || !fnSym || !fnSym->type || fnSym->type->kind != TypeKind::Function) return;

    table_.enterScope("Function Scope [" + fnSym->name + "]", fnDecl.loc, body->endLoc);

    // Bind function parameters inside the function scope.
    std::size_t idx = 0;
    for (auto& ch : fnDecl.children) {
        if (ch.first.rfind("param[", 0) == 0 && ch.second) {
            Node& p = *ch.second;
            TypePtr pt = idx < fnSym->type->paramTypes.size() ? fnSym->type->paramTypes[idx] : makeErrorType();
            ++idx;
            if (table_.lookupCurrent(p.text)) {
                emitError(p.loc, p.text.size(), "E2002",
                          "duplicate parameter name '" + p.text + "' in function '" + fnSym->name + "'");
                continue;
            }
            if (Symbol* outer = table_.findOuter(p.text)) {
                emitWarning(p.loc, p.text.size(), "W2001",
                            "parameter '" + p.text + "' shadows outer declaration at " +
                            outer->definitionLoc.str());
            }
            Symbol* ps = table_.bind(p.text, SymbolKind::Parameter, pt, p.loc, true);
            ps->isDefined = true;
            p.symbolId = ps->id;
            annotate(p, pt);
        }
    }

    TypePtr prevRet = currentReturnType_;
    currentReturnType_ = fnSym->type->returnType;
    checkBlockStatements(*body);
    currentReturnType_ = prevRet;

    table_.exitScope();
}

void SemanticAnalyzer::checkBlockStatements(Node& block) {
    for (auto& ch : block.children) {
        if (ch.second) checkStmt(*ch.second);
    }
}

void SemanticAnalyzer::checkLocalDecl(Node& decl) {
    if (decl.kind == NodeKind::FuncDecl) {
        emitError(decl.loc, decl.text.size(), "E2012",
                  "nested function definition '" + decl.text + "' is not allowed in B-Minor");
        return;
    }

    TypePtr t = resolveTypeNode(decl.child("type"), false, false);
    if (table_.lookupCurrent(decl.text)) {
        emitError(decl.loc, decl.text.size(), "E2002",
                  "duplicate declaration of '" + decl.text + "' in the same scope");
        return;
    }
    if (Symbol* outer = table_.findOuter(decl.text)) {
        emitWarning(decl.loc, decl.text.size(), "W2001",
                    "variable '" + decl.text + "' shadows outer declaration at " +
                    outer->definitionLoc.str());
    }

    // Check initializer BEFORE binding so `x: integer = x;` cannot reference itself.
    bool hasInit = false;
    if (const Node* init = decl.child("init")) {
        hasInit = true;
        checkInitializer(t, *const_cast<Node*>(init));
    }

    Symbol* sym = table_.bind(decl.text, SymbolKind::Variable, t, decl.loc, hasInit);
    sym->isDefined = true;
    decl.symbolId = sym->id;
    annotate(decl, t);
}

void SemanticAnalyzer::checkInitializer(const TypePtr& expected, Node& initNode) {
    if (initNode.kind == NodeKind::ArrayInit) {
        if (expected->isError()) return;
        if (expected->kind != TypeKind::Array) {
            emitError(initNode.loc, 1, "E2003",
                      "array initializer cannot be assigned to non-array type '" + expected->str() + "'");
            return;
        }
        std::size_t count = 0;
        for (auto& ch : initNode.children) {
            if (ch.second) {
                ++count;
                checkInitializer(expected->element, *ch.second);
            }
        }
        if (expected->arraySize >= 0 && static_cast<int>(count) != expected->arraySize) {
            emitError(initNode.loc, 1, "E2003",
                      "array initializer has " + std::to_string(count) +
                      " element(s), expected " + std::to_string(expected->arraySize));
        }
        annotate(initNode, expected);
        return;
    }

    TypePtr actual = checkExpr(initNode);
    if (!expected->isError() && !actual->isError() && !typeEquals(expected, actual)) {
        emitError(initNode.loc, std::max<std::size_t>(1, initNode.text.size()), "E2003",
                  "type mismatch in initializer: expected '" + expected->str() +
                  "', got '" + actual->str() + "'");
    }
}

void SemanticAnalyzer::checkStmt(Node& stmt) {
    switch (stmt.kind) {
        case NodeKind::Error:
            return;
        case NodeKind::VarDecl:
        case NodeKind::FuncDecl:
            checkLocalDecl(stmt);
            return;
        case NodeKind::Block:
            table_.enterScope("Block Scope", stmt.loc, stmt.endLoc);
            checkBlockStatements(stmt);
            table_.exitScope();
            return;
        case NodeKind::IfStmt: {
            if (const Node* c = stmt.child("cond")) {
                TypePtr ct = checkExpr(*const_cast<Node*>(c));
                if (!ct->isError() && ct->kind != TypeKind::Boolean) {
                    emitError(c->loc, std::max<std::size_t>(1, c->text.size()), "E2006",
                              "if condition must be of type 'boolean', got '" + ct->str() + "'");
                }
            }
            if (const Node* t = stmt.child("then")) checkStmt(*const_cast<Node*>(t));
            if (const Node* e = stmt.child("else")) checkStmt(*const_cast<Node*>(e));
            return;
        }
        case NodeKind::WhileStmt: {
            if (const Node* c = stmt.child("cond")) {
                TypePtr ct = checkExpr(*const_cast<Node*>(c));
                if (!ct->isError() && ct->kind != TypeKind::Boolean) {
                    emitError(c->loc, std::max<std::size_t>(1, c->text.size()), "E2006",
                              "while condition must be of type 'boolean', got '" + ct->str() + "'");
                }
            }
            if (const Node* b = stmt.child("body")) checkStmt(*const_cast<Node*>(b));
            return;
        }
        case NodeKind::ForStmt: {
            if (const Node* i = stmt.child("init")) checkExpr(*const_cast<Node*>(i));
            if (const Node* c = stmt.child("cond")) {
                TypePtr ct = checkExpr(*const_cast<Node*>(c));
                if (!ct->isError() && ct->kind != TypeKind::Boolean) {
                    emitError(c->loc, std::max<std::size_t>(1, c->text.size()), "E2006",
                              "for condition must be of type 'boolean', got '" + ct->str() + "'");
                }
            }
            if (const Node* s = stmt.child("step")) checkExpr(*const_cast<Node*>(s));
            if (const Node* b = stmt.child("body")) checkStmt(*const_cast<Node*>(b));
            return;
        }
        case NodeKind::ReturnStmt: {
            const Node* v = stmt.child("value");
            if (!currentReturnType_ || currentReturnType_->isError()) {
                if (v) checkExpr(*const_cast<Node*>(v));
                return;
            }
            if (currentReturnType_->kind == TypeKind::Void) {
                if (v) {
                    checkExpr(*const_cast<Node*>(v));
                    emitError(stmt.loc, 6, "E2005", "void function cannot return a value");
                }
                return;
            }
            if (!v) {
                emitError(stmt.loc, 6, "E2005",
                          "non-void function must return a value of type '" +
                          currentReturnType_->str() + "'");
                return;
            }
            TypePtr vt = checkExpr(*const_cast<Node*>(v));
            if (!vt->isError() && !typeEquals(currentReturnType_, vt)) {
                emitError(v->loc, std::max<std::size_t>(1, v->text.size()), "E2005",
                          "return type mismatch: expected '" + currentReturnType_->str() +
                          "', got '" + vt->str() + "'");
            }
            return;
        }
        case NodeKind::PrintStmt:
            for (auto& ch : stmt.children) {
                if (ch.second) {
                    TypePtr at = checkExpr(*ch.second);
                    if (!at->isError() && !isPrintableType(at)) {
                        emitError(ch.second->loc, std::max<std::size_t>(1, ch.second->text.size()), "E2007",
                                  "cannot print expression of type '" + at->str() + "'");
                    }
                }
            }
            return;
        case NodeKind::ExprStmt:
            if (const Node* e = stmt.child("expr")) checkExpr(*const_cast<Node*>(e));
            return;
        default:
            return;
    }
}

TypePtr SemanticAnalyzer::checkExpr(Node& expr, bool isWriteTarget) {
    TypePtr result = makeErrorType();
    switch (expr.kind) {
        case NodeKind::Error:
            return makeErrorType();
        case NodeKind::IntLiteral:
            result = makeIntegerType();
            break;
        case NodeKind::BoolLiteral:
            result = makeBooleanType();
            break;
        case NodeKind::CharLiteral:
            result = makeCharType();
            break;
        case NodeKind::StringLiteral:
            result = makeStringType();
            break;
        case NodeKind::Identifier: {
            Symbol* sym = table_.lookup(expr.text);
            if (!sym) {
                emitError(expr.loc, expr.text.size(), "E2001",
                          "undefined symbol '" + expr.text + "'");
                return makeErrorType();
            }
            expr.symbolId = sym->id;
            sym->references.push_back(expr.loc);
            if (!isWriteTarget) {
                sym->isUsed = true;
                if (sym->kind == SymbolKind::Variable && !sym->isGlobal && !sym->isInitialized) {
                    emitWarning(expr.loc, expr.text.size(), "W2002",
                                "variable '" + expr.text + "' used before initialization");
                }
            }
            result = sym->type ? sym->type : makeErrorType();
            break;
        }
        case NodeKind::AssignExpr:
            result = checkAssign(expr);
            break;
        case NodeKind::BinaryExpr:
            result = checkBinary(expr);
            break;
        case NodeKind::UnaryExpr:
            result = checkUnary(expr);
            break;
        case NodeKind::PostfixExpr:
            result = checkPostfix(expr);
            break;
        case NodeKind::CallExpr:
            result = checkCall(expr);
            break;
        case NodeKind::IndexExpr:
            result = checkIndex(expr, isWriteTarget);
            break;
        default:
            return makeErrorType();
    }
    annotate(expr, result);
    return result;
}

TypePtr SemanticAnalyzer::checkAssign(Node& expr) {
    Node* lhs = const_cast<Node*>(expr.child("left"));
    Node* rhs = const_cast<Node*>(expr.child("right"));
    TypePtr rt = rhs ? checkExpr(*rhs) : makeErrorType();
    TypePtr lt = lhs ? checkExpr(*lhs, true) : makeErrorType();

    if (lhs && lhs->kind == NodeKind::Identifier) {
        if (Symbol* sym = table_.getById(lhs->symbolId)) {
            if (sym->kind == SymbolKind::Function) {
                emitError(lhs->loc, lhs->text.size(), "E2003",
                          "cannot assign to function '" + sym->name + "'");
                return makeErrorType();
            }
            sym->isInitialized = true;
        }
    }
    if (!lt->isError() && !rt->isError() && !typeEquals(lt, rt)) {
        emitError(expr.loc, std::max<std::size_t>(1, expr.text.size()), "E2003",
                  "type mismatch in assignment: cannot assign '" + rt->str() +
                  "' to '" + lt->str() + "'");
    }
    return lt;
}

TypePtr SemanticAnalyzer::checkBinary(Node& expr) {
    Node* lhs = const_cast<Node*>(expr.child("left"));
    Node* rhs = const_cast<Node*>(expr.child("right"));
    TypePtr lt = lhs ? checkExpr(*lhs) : makeErrorType();
    TypePtr rt = rhs ? checkExpr(*rhs) : makeErrorType();
    const std::string& op = expr.text;

    if (op == "+" || op == "-" || op == "*" || op == "/" || op == "%" || op == "^") {
        if (!lt->isError() && lt->kind != TypeKind::Integer) {
            emitError(lhs->loc, std::max<std::size_t>(1, lhs->text.size()), "E2007",
                      "arithmetic operator '" + op + "' requires 'integer', got '" + lt->str() + "'");
        }
        if (!rt->isError() && rt->kind != TypeKind::Integer) {
            emitError(rhs->loc, std::max<std::size_t>(1, rhs->text.size()), "E2007",
                      "arithmetic operator '" + op + "' requires 'integer', got '" + rt->str() + "'");
        }
        return makeIntegerType();
    }

    if (op == "&&" || op == "||") {
        if (!lt->isError() && lt->kind != TypeKind::Boolean) {
            emitError(lhs->loc, std::max<std::size_t>(1, lhs->text.size()), "E2007",
                      "logical operator '" + op + "' requires 'boolean', got '" + lt->str() + "'");
        }
        if (!rt->isError() && rt->kind != TypeKind::Boolean) {
            emitError(rhs->loc, std::max<std::size_t>(1, rhs->text.size()), "E2007",
                      "logical operator '" + op + "' requires 'boolean', got '" + rt->str() + "'");
        }
        return makeBooleanType();
    }

    if (op == "<" || op == "<=" || op == ">" || op == ">=") {
        if (!lt->isError() && !rt->isError()) {
            if (lt->kind != TypeKind::Integer || rt->kind != TypeKind::Integer) {
                emitError(expr.loc, op.size(), "E2007",
                          "ordering operator '" + op + "' requires 'integer' operands, got '" +
                          lt->str() + "' and '" + rt->str() + "'");
            }
        }
        return makeBooleanType();
    }

    if (op == "==" || op == "!=") {
        if (!lt->isError() && !rt->isError()) {
            if (!typeEquals(lt, rt)) {
                emitError(expr.loc, op.size(), "E2007",
                          "cannot compare '" + lt->str() + "' and '" + rt->str() +
                          "' with '" + op + "'");
            } else if (!isEqualityComparable(lt)) {
                emitError(expr.loc, op.size(), "E2007",
                          "operator '" + op + "' is not allowed on type '" + lt->str() + "'");
            }
        }
        return makeBooleanType();
    }

    return makeErrorType();
}

TypePtr SemanticAnalyzer::checkUnary(Node& expr) {
    Node* opd = const_cast<Node*>(expr.child("operand"));
    TypePtr ot = opd ? checkExpr(*opd) : makeErrorType();
    if (expr.text == "-") {
        if (!ot->isError() && ot->kind != TypeKind::Integer) {
            emitError(opd->loc, std::max<std::size_t>(1, opd->text.size()), "E2007",
                      "unary '-' requires 'integer', got '" + ot->str() + "'");
        }
        return makeIntegerType();
    }
    if (expr.text == "!") {
        if (!ot->isError() && ot->kind != TypeKind::Boolean) {
            emitError(opd->loc, std::max<std::size_t>(1, opd->text.size()), "E2007",
                      "unary '!' requires 'boolean', got '" + ot->str() + "'");
        }
        return makeBooleanType();
    }
    return makeErrorType();
}

TypePtr SemanticAnalyzer::checkPostfix(Node& expr) {
    Node* opd = const_cast<Node*>(expr.child("operand"));
    TypePtr ot = opd ? checkExpr(*opd) : makeErrorType();
    if (opd && opd->kind != NodeKind::Identifier && opd->kind != NodeKind::IndexExpr) {
        emitError(opd->loc, std::max<std::size_t>(1, opd->text.size()), "E2007",
                  "operand of '" + expr.text + "' must be assignable");
    }
    if (!ot->isError() && ot->kind != TypeKind::Integer) {
        emitError(opd->loc, std::max<std::size_t>(1, opd->text.size()), "E2007",
                  "postfix '" + expr.text + "' requires 'integer', got '" + ot->str() + "'");
    }
    return makeIntegerType();
}

TypePtr SemanticAnalyzer::checkCall(Node& expr) {
    Node* callee = const_cast<Node*>(expr.child("callee"));
    TypePtr ct = callee ? checkExpr(*callee) : makeErrorType();

    std::vector<Node*> args;
    for (auto& ch : expr.children) {
        if (ch.first.rfind("arg[", 0) == 0 && ch.second) {
            args.push_back(ch.second.get());
        }
    }

    if (ct->isError()) {
        for (Node* a : args) checkExpr(*a);
        return makeErrorType();
    }
    if (ct->kind != TypeKind::Function) {
        for (Node* a : args) checkExpr(*a);
        emitError(callee->loc, std::max<std::size_t>(1, callee->text.size()), "E2004",
                  "'" + callee->text + "' is not a function");
        return makeErrorType();
    }

    expr.symbolId = callee->symbolId;
    if (args.size() != ct->paramTypes.size()) {
        emitError(expr.loc, std::max<std::size_t>(1, expr.text.size()), "E2004",
                  "function '" + expr.text + "' expects " + std::to_string(ct->paramTypes.size()) +
                  " argument(s), got " + std::to_string(args.size()));
    }
    const std::size_t n = std::min(args.size(), ct->paramTypes.size());
    for (std::size_t i = 0; i < args.size(); ++i) {
        TypePtr at = checkExpr(*args[i]);
        if (i < n && !at->isError() && !ct->paramTypes[i]->isError() &&
            !isParamCompatible(ct->paramTypes[i], at)) {
            emitError(args[i]->loc, std::max<std::size_t>(1, args[i]->text.size()), "E2004",
                      "argument " + std::to_string(i + 1) + " of '" + expr.text +
                      "': expected '" + ct->paramTypes[i]->str() +
                      "', got '" + at->str() + "'");
        }
    }
    return ct->returnType ? ct->returnType : makeVoidType();
}

TypePtr SemanticAnalyzer::checkIndex(Node& expr, bool /*isWriteTarget*/) {
    Node* arr = const_cast<Node*>(expr.child("array"));
    Node* idx = const_cast<Node*>(expr.child("index"));
    TypePtr at = arr ? checkExpr(*arr) : makeErrorType();
    TypePtr it = idx ? checkExpr(*idx) : makeErrorType();

    if (!it->isError() && it->kind != TypeKind::Integer) {
        emitError(idx->loc, std::max<std::size_t>(1, idx->text.size()), "E2007",
                  "array index must be of type 'integer', got '" + it->str() + "'");
    }
    if (at->isError()) return makeErrorType();
    if (at->kind != TypeKind::Array) {
        emitError(arr->loc, std::max<std::size_t>(1, arr->text.size()), "E2007",
                  "cannot index non-array type '" + at->str() + "'");
        return makeErrorType();
    }
    return at->element ? at->element : makeErrorType();
}

void SemanticAnalyzer::reportUnusedSymbols() {
    for (const auto& sym : table_.allSymbols()) {
        if (sym->kind == SymbolKind::Function) continue;
        if (!sym->isUsed) {
            emitInfo(sym->definitionLoc, sym->name.size(), "I2001",
                     std::string(symbolKindName(sym->kind)) + " '" + sym->name +
                     "' is declared but never used");
        }
    }
}

}
