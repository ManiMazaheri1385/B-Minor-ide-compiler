#include "parser.hpp"
#include <algorithm>
#include <stdexcept>

namespace bminor {

Parser::Parser(const std::vector<Token>& tokens) : toks_(tokens) {
    for (std::size_t i = 0; i < toks_.size(); ++i)
        if (!isComment(toks_[i].type) && toks_[i].type != TokenType::INVALID) idx_.push_back(i);
    if (idx_.empty() || toks_[idx_.back()].type != TokenType::END_OF_FILE)
        throw std::invalid_argument("token stream must end with END_OF_FILE");
}

const Token& Parser::peekTok(std::size_t k) const {
    return toks_[idx_[std::min(p_ + k, idx_.size() - 1)]];
}
void Parser::advance() {
    if (!at(TokenType::END_OF_FILE)) ++p_;
}
bool Parser::match(TokenType t) {
    if (at(t)) {
        advance();
        return true;
    }
    return false;
}

std::string Parser::describeCur() const {
    return at(TokenType::END_OF_FILE) ? "end of file" : "'" + cur().lexeme + "'";
}

SourceLocation Parser::locAfterPrevious() const {
    if (p_ == 0) return cur().loc;
    const Token& prev = toks_[idx_[p_ - 1]];
    SourceLocation l = prev.loc;
    l.column += static_cast<int>(prev.lexeme.size());
    return l;
}

// ---------------------------------------------------------------- errors
bool Parser::skippedInvalidBefore() const {
    std::size_t from = p_ == 0 ? 0 : idx_[p_ - 1] + 1;
    for (std::size_t i = from; i < idx_[p_]; ++i)
        if (toks_[i].type == TokenType::INVALID) return true;
    return false;
}

void Parser::report(const SourceLocation& loc, const std::string& msg) {
    if (static_cast<long>(p_) == lastErrorPos_) return;
    lastErrorPos_ = static_cast<long>(p_);
    if (skippedInvalidBefore()) return;
    Diagnostic d;
    d.phase = Diagnostic::Phase::Syntax;
    d.loc = loc;
    d.message = msg;
    diags_.push_back(std::move(d));
}

void Parser::fail(const std::string& msg) {
    report(cur().loc, msg);
    throw ParseError{};
}

std::size_t Parser::expect(TokenType t, const std::string& what) {
    if (!at(t)) fail("expected " + what + ", got " + describeCur());
    std::size_t i = curIndex();
    advance();
    return i;
}

void Parser::expectSoft(TokenType t, const std::string& what) {
    if (match(t)) return;
    report(locAfterPrevious(), "expected " + what + ", got " + describeCur());
}

void Parser::synchronizeTopLevel() {
    int depth = 0;
    while (!at(TokenType::END_OF_FILE)) {
        TokenType t = cur().type;
        if (t == TokenType::LBRACE) {
            ++depth;
            advance();
            continue;
        }
        if (t == TokenType::RBRACE) {
            advance();
            if (depth <= 1) return;
            --depth;
            continue;
        }
        if (t == TokenType::SEMI && depth == 0) {
            advance();
            return;
        }
        if (depth == 0 && t == TokenType::IDENT && peekTok(1).type == TokenType::COLON) return;

        advance();
    }
}

void Parser::synchronizeStatement() {
    while (!at(TokenType::END_OF_FILE)) {
        switch (cur().type) {
            case TokenType::SEMI:
                advance();
                return;
            case TokenType::RBRACE:
            case TokenType::KW_IF:
            case TokenType::KW_FOR:
            case TokenType::KW_WHILE:
            case TokenType::KW_RETURN:
            case TokenType::KW_PRINT:
                return;
            default:
                break;
        }
        if (at(TokenType::IDENT) && peekTok(1).type == TokenType::COLON) return;

        advance();
    }
}

// ---------------------------------------------------------------- node helpers
NodePtr Parser::mk(NodeKind k, const SourceLocation& loc, const std::string& text, int tok) const {
    return std::make_unique<Node>(k, loc, text, tok);
}
NodePtr Parser::errorNode(const SourceLocation& loc) const { return mk(NodeKind::Error, loc); }

NodePtr Parser::makeBinary(NodeKind k, std::size_t opIdx, NodePtr l, NodePtr r) const {
    auto n = mk(k, l->loc, toks_[opIdx].lexeme, static_cast<int>(opIdx));
    n->add("left", std::move(l));
    n->add("right", std::move(r));
    return n;
}

// ---------------------------------------------------------------- declarations
NodePtr Parser::parseProgram() {
    auto prog = mk(NodeKind::Program, cur().loc);
    while (!at(TokenType::END_OF_FILE)) {
        std::size_t start = p_;
        try {
            prog->addItem("decl", parseDeclaration(true));
        } catch (const ParseError&) {
            prog->addItem("decl", errorNode(toks_[idx_[start]].loc));
            synchronizeTopLevel();
            if (p_ == start) advance();
        }
    }
    return prog;
}

NodePtr Parser::parseDeclaration(bool topLevel) {
    if (!(at(TokenType::IDENT) && peekTok(1).type == TokenType::COLON))
        fail(topLevel ? "expected a declaration 'name: type ...', got " + describeCur()
                      : "expected a declaration, got " + describeCur());
    std::size_t nameIdx = expect(TokenType::IDENT, "identifier");
    const Token& name = toks_[nameIdx];
    expect(TokenType::COLON, "':'");

    if (at(TokenType::KW_FUNCTION)) {
        auto fn = mk(NodeKind::FuncDecl, name.loc, name.lexeme, static_cast<int>(nameIdx));
        advance();
        fn->add("returnType", parseType());
        expect(TokenType::LPAREN, "'(' after function return type");
        if (!at(TokenType::RPAREN)) {
            do {
                fn->addItem("param", parseParam());
            } while (match(TokenType::COMMA));
        }
        expectSoft(TokenType::RPAREN, "')'");
        if (match(TokenType::SEMI)) return fn;
        expect(TokenType::ASSIGN, "'=' or ';' after function signature");
        if (!at(TokenType::LBRACE)) fail("expected '{' to start the function body, got " + describeCur());
        fn->add("body", parseBlock());
        if (const Node* b = fn->child("body")) fn->endLoc = b->endLoc;
        return fn;
    }

    auto var = mk(NodeKind::VarDecl, name.loc, name.lexeme, static_cast<int>(nameIdx));
    var->add("type", parseType());
    if (match(TokenType::ASSIGN)) var->add("init", parseInitializer());
    expectSoft(TokenType::SEMI, "';'");
    return var;
}

NodePtr Parser::parseParam() {
    std::size_t i = expect(TokenType::IDENT, "parameter name");
    expect(TokenType::COLON, "':' after parameter name");
    auto p = mk(NodeKind::Param, toks_[i].loc, toks_[i].lexeme, static_cast<int>(i));
    p->add("type", parseType());
    return p;
}

NodePtr Parser::parseType() {
    const Token& t = cur();
    if (isTypeKeyword(t.type)) {
        std::size_t i = curIndex();
        advance();
        return mk(NodeKind::SimpleType, t.loc, t.lexeme, static_cast<int>(i));
    }
    if (t.type == TokenType::KW_ARRAY) {
        std::size_t i = curIndex();
        advance();
        auto arr = mk(NodeKind::ArrayType, t.loc, "array", static_cast<int>(i));
        expect(TokenType::LBRACKET, "'[' after 'array'");
        if (!at(TokenType::RBRACKET)) arr->add("size", parseExpr());
        expect(TokenType::RBRACKET, "']'");
        arr->add("element", parseType());
        return arr;
    }
    fail("expected a type (integer, boolean, char, string, void or array), got " + describeCur());
}

NodePtr Parser::parseInitializer() {
    if (at(TokenType::LBRACE)) {
        std::size_t i = curIndex();
        auto init = mk(NodeKind::ArrayInit, cur().loc, "", static_cast<int>(i));
        advance();
        if (!at(TokenType::RBRACE)) {
            do {
                init->addItem("item", parseInitializer());
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RBRACE, "'}'");
        return init;
    }
    return parseExpr();
}

// ---------------------------------------------------------------- statements
NodePtr Parser::parseBlock() {
    std::size_t li = expect(TokenType::LBRACE, "'{'");
    auto blk = mk(NodeKind::Block, toks_[li].loc, "", static_cast<int>(li));
    while (!at(TokenType::RBRACE) && !at(TokenType::END_OF_FILE)) blk->addItem("stmt", parseStatementRecovering());
    expectSoft(TokenType::RBRACE, "'}'");
    blk->endLoc = locAfterPrevious();
    return blk;
}

NodePtr Parser::parseStatementRecovering() {
    std::size_t start = p_;
    try {
        return parseStatement();
    } catch (const ParseError&) {
        auto err = errorNode(toks_[idx_[start]].loc);
        synchronizeStatement();
        if (p_ == start) advance();
        return err;
    }
}

NodePtr Parser::parseStatement() {
    const Token& t = cur();
    std::size_t ti = curIndex();
    switch (t.type) {
        case TokenType::KW_IF: {
            advance();
            auto n = mk(NodeKind::IfStmt, t.loc, "", static_cast<int>(ti));
            expect(TokenType::LPAREN, "'(' after 'if'");
            n->add("cond", parseExpr());
            expectSoft(TokenType::RPAREN, "')'");
            n->add("then", parseStatement());
            if (match(TokenType::KW_ELSE)) n->add("else", parseStatement());
            return n;
        }
        case TokenType::KW_WHILE: {
            advance();
            auto n = mk(NodeKind::WhileStmt, t.loc, "", static_cast<int>(ti));
            expect(TokenType::LPAREN, "'(' after 'while'");
            n->add("cond", parseExpr());
            expectSoft(TokenType::RPAREN, "')'");
            n->add("body", parseStatement());
            return n;
        }
        case TokenType::KW_FOR: {
            advance();
            auto n = mk(NodeKind::ForStmt, t.loc, "", static_cast<int>(ti));
            expect(TokenType::LPAREN, "'(' after 'for'");
            if (!at(TokenType::SEMI)) n->add("init", parseExpr());
            expect(TokenType::SEMI, "';' after for-initializer");
            if (!at(TokenType::SEMI)) n->add("cond", parseExpr());
            expect(TokenType::SEMI, "';' after for-condition");
            if (!at(TokenType::RPAREN)) n->add("step", parseExpr());
            expectSoft(TokenType::RPAREN, "')'");
            n->add("body", parseStatement());
            return n;
        }
        case TokenType::KW_RETURN: {
            advance();
            auto n = mk(NodeKind::ReturnStmt, t.loc, "", static_cast<int>(ti));
            if (!at(TokenType::SEMI)) n->add("value", parseExpr());
            expectSoft(TokenType::SEMI, "';'");
            return n;
        }
        case TokenType::KW_PRINT: {
            advance();
            auto n = mk(NodeKind::PrintStmt, t.loc, "", static_cast<int>(ti));
            if (!at(TokenType::SEMI)) {
                do {
                    n->addItem("arg", parseExpr());
                } while (match(TokenType::COMMA));
            }
            expectSoft(TokenType::SEMI, "';'");
            return n;
        }
        case TokenType::LBRACE:
            return parseBlock();
        default:
            break;
    }
    if (at(TokenType::IDENT) && peekTok(1).type == TokenType::COLON) return parseDeclaration(false);
    auto e = parseExpr();
    auto n = mk(NodeKind::ExprStmt, e->loc);
    n->add("expr", std::move(e));
    expectSoft(TokenType::SEMI, "';'");
    return n;
}

// ---------------------------------------------------------------- expressions
NodePtr Parser::parseExpr() {
    return parseAssign();
}

NodePtr Parser::parseAssign() {
    auto lhs = parseOr();
    if (at(TokenType::ASSIGN)) {
        std::size_t op = curIndex();
        advance();
        auto rhs = parseAssign();
        if (lhs->kind != NodeKind::Identifier && lhs->kind != NodeKind::IndexExpr)
            report(lhs->loc, "left-hand side of '=' is not assignable");
        return makeBinary(NodeKind::AssignExpr, op, std::move(lhs), std::move(rhs));
    }
    return lhs;
}

NodePtr Parser::parseLeftAssoc(NodePtr (Parser::*next)(), std::initializer_list<TokenType> ops) {
    auto l = (this->*next)();
    while (std::find(ops.begin(), ops.end(), cur().type) != ops.end()) {
        std::size_t op = curIndex();
        advance();
        auto r = (this->*next)();
        l = makeBinary(NodeKind::BinaryExpr, op, std::move(l), std::move(r));
    }
    return l;
}

NodePtr Parser::parseOr() {
    return parseLeftAssoc(&Parser::parseAnd, {TokenType::OR_OR});
}
NodePtr Parser::parseAnd() {
    return parseLeftAssoc(&Parser::parseComparison, {TokenType::AND_AND});
}
NodePtr Parser::parseComparison() {
    return parseLeftAssoc(&Parser::parseAdditive,
                          {TokenType::LT, TokenType::LE, TokenType::GT, TokenType::GE, TokenType::EQ_EQ, TokenType::NOT_EQ});
}
NodePtr Parser::parseAdditive() {
    return parseLeftAssoc(&Parser::parseMultiplicative, {TokenType::PLUS, TokenType::MINUS});
}
NodePtr Parser::parseMultiplicative() {
    return parseLeftAssoc(&Parser::parseExponent, {TokenType::STAR, TokenType::SLASH, TokenType::PERCENT});
}

NodePtr Parser::parseExponent() {
    auto base = parseUnary();
    if (at(TokenType::CARET)) {
        std::size_t op = curIndex();
        advance();
        auto rhs = parseExponent();
        return makeBinary(NodeKind::BinaryExpr, op, std::move(base), std::move(rhs));
    }
    return base;
}

NodePtr Parser::parseUnary() {
    if (at(TokenType::MINUS) || at(TokenType::NOT)) {
        std::size_t op = curIndex();
        auto n = mk(NodeKind::UnaryExpr, cur().loc, cur().lexeme, static_cast<int>(op));
        advance();
        n->add("operand", parseUnary());
        return n;
    }
    return parsePostfix();
}

NodePtr Parser::parsePostfix() {
    auto e = parsePrimary();
    for (;;) {
        if (at(TokenType::LBRACKET)) {
            std::size_t li = curIndex();
            advance();
            auto index = parseExpr();
            expectSoft(TokenType::RBRACKET, "']'");
            auto n = mk(NodeKind::IndexExpr, e->loc, "", static_cast<int>(li));
            n->add("array", std::move(e));
            n->add("index", std::move(index));
            e = std::move(n);
        } else if (at(TokenType::LPAREN)) {
            std::size_t li = curIndex();
            advance();
            auto n = mk(NodeKind::CallExpr, e->loc, e->kind == NodeKind::Identifier ? e->text : "", static_cast<int>(li));
            n->add("callee", std::move(e));
            if (!at(TokenType::RPAREN)) {
                do {
                    n->addItem("arg", parseExpr());
                } while (match(TokenType::COMMA));
            }
            expectSoft(TokenType::RPAREN, "')'");
            n->endLoc = locAfterPrevious();
            e = std::move(n);
        } else if (at(TokenType::INC) || at(TokenType::DEC)) {
            std::size_t op = curIndex();
            auto n = mk(NodeKind::PostfixExpr, e->loc, cur().lexeme, static_cast<int>(op));
            advance();
            n->add("operand", std::move(e));
            e = std::move(n);
        } else {
            return e;
        }
    }
}

bool Parser::invalidStandsForOperand() {
    if (static_cast<long>(p_) == invalidSubstPos_ || !skippedInvalidBefore() || p_ == 0) return false;
    switch (toks_[idx_[p_ - 1]].type) {
        case TokenType::IDENT:
        case TokenType::INT_LIT:
        case TokenType::BOOL_LIT:
        case TokenType::STRING_LIT:
        case TokenType::CHAR_LIT:
        case TokenType::RPAREN:
        case TokenType::RBRACKET:
        case TokenType::INC:
        case TokenType::DEC:
            return false;
        default:
            break;
    }
    invalidSubstPos_ = static_cast<long>(p_);
    return true;
}

NodePtr Parser::parsePrimary() {
    if (invalidStandsForOperand()) return errorNode(cur().loc);
    const Token& t = cur();
    std::size_t i = curIndex();
    NodeKind k;
    switch (t.type) {
        case TokenType::INT_LIT:
            k = NodeKind::IntLiteral;
            break;
        case TokenType::BOOL_LIT:
            k = NodeKind::BoolLiteral;
            break;
        case TokenType::STRING_LIT:
            k = NodeKind::StringLiteral;
            break;
        case TokenType::CHAR_LIT:
            k = NodeKind::CharLiteral;
            break;
        case TokenType::IDENT:
            k = NodeKind::Identifier;
            break;
        case TokenType::LPAREN: {
            advance();
            auto e = parseExpr();
            expectSoft(TokenType::RPAREN, "')'");
            return e;
        }
        default:
            fail("expected an expression, got " + describeCur());
    }
    advance();
    return mk(k, t.loc, t.lexeme, static_cast<int>(i));
}

}