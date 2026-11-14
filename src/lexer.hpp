#pragma once
#include <string>
#include <vector>
#include "diagnostic.hpp"
#include "token.hpp"

namespace bminor {

class Lexer {
public:
    Lexer(std::string source, std::string filename);

    std::vector<Token> tokenize();
    const std::vector<Diagnostic>& diagnostics() const {
        return diags_;
    }

private:
    std::string src_, file_;
    std::size_t pos_ = 0;
    int line_ = 1, col_ = 1;
    std::vector<Token> tokens_;
    std::vector<Diagnostic> diags_;

    bool atEnd() const {
        return pos_ >= src_.size();
    }
    char peek(std::size_t k = 0) const {
        return pos_ + k < src_.size() ? src_[pos_ + k] : '\0';
    }
    
    char advance();
    SourceLocation here() const;
    void error(const SourceLocation& loc, const std::string& msg);
    void emit(TokenType t, std::size_t start, const SourceLocation& loc);

    void skipWhitespace();
    void scanToken();
    void scanIdentOrKeyword(std::size_t start, const SourceLocation& loc);
    void scanNumber(std::size_t start, const SourceLocation& loc);
    void scanString(std::size_t start, const SourceLocation& loc);
    void scanChar(std::size_t start, const SourceLocation& loc);
    void scanBlockComment(std::size_t start, const SourceLocation& loc);
    void scanSymbol(std::size_t start, const SourceLocation& loc);
    void emitInvalidChar(std::size_t start, const SourceLocation& loc, const std::string& hint = "");
    bool scanEscape();
};

}
