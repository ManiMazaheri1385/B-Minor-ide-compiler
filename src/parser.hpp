#pragma once
#include <vector>
#include "ast.hpp"
#include "diagnostic.hpp"
#include "token.hpp"

namespace bminor {

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens);

    NodePtr parseProgram();
    const std::vector<Diagnostic>& diagnostics() const {
        return diags_;
    }

private:
    struct ParseError {};

    const std::vector<Token>& toks_;
    std::vector<std::size_t> idx_;
    std::size_t p_ = 0;
    long invalidSubstPos_ = -1;
    long lastErrorPos_ = -1;
    std::vector<Diagnostic> diags_;

    // token access
    const Token& cur() const {
        return toks_[idx_[p_]];
    }
    const Token& peekTok(std::size_t k) const;
    bool at(TokenType t) const {
        return cur().type == t;
    }
    std::size_t curIndex() const {
        return idx_[p_];
    }
    void advance();
    bool match(TokenType t);
    std::string describeCur() const;
    SourceLocation locAfterPrevious() const;

    // errors
    bool skippedInvalidBefore() const;
    bool invalidStandsForOperand();
    void report(const SourceLocation& loc, const std::string& msg);
    [[noreturn]] void fail(const std::string& msg);
    std::size_t expect(TokenType t, const std::string& what);
    void expectSoft(TokenType t, const std::string& what);
    void synchronizeTopLevel();
    void synchronizeStatement();

    // node helpers
    NodePtr mk(NodeKind k, const SourceLocation& loc, const std::string& text = "", int tok = -1) const;
    NodePtr errorNode(const SourceLocation& loc) const;
    NodePtr makeBinary(NodeKind k, std::size_t opIdx, NodePtr l, NodePtr r) const;

    // grammar
    NodePtr parseDeclaration(bool topLevel);
    NodePtr parseParam();
    NodePtr parseType();
    NodePtr parseInitializer();
    NodePtr parseBlock();
    NodePtr parseStatementRecovering();
    NodePtr parseStatement();
    NodePtr parseExpr();
    NodePtr parseAssign();
    NodePtr parseLeftAssoc(NodePtr (Parser::*next)(), std::initializer_list<TokenType> ops);
    NodePtr parseOr();
    NodePtr parseAnd();
    NodePtr parseComparison();
    NodePtr parseAdditive();
    NodePtr parseMultiplicative();
    NodePtr parseExponent();
    NodePtr parseUnary();
    NodePtr parsePostfix();
    NodePtr parsePrimary();
};

}