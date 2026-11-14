#include "lexer.hpp"
#include <stdexcept>
#include <unordered_map>

namespace bminor {
namespace {

bool isAlpha(char c) {
    return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z') || c == '_';
}
bool isDigit(char c) {
    return '0' <= c && c <= '9';
}
bool isAlnum(char c) {
    return isAlpha(c) || isDigit(c);
}
bool isContinuationByte(char c) {
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

const std::unordered_map<std::string, TokenType>& keywordTable() {
    static const std::unordered_map<std::string, TokenType> t = {
        {"array", TokenType::KW_ARRAY},
        {"boolean", TokenType::KW_BOOLEAN},
        {"char", TokenType::KW_CHAR},
        {"else", TokenType::KW_ELSE},
        {"for", TokenType::KW_FOR},
        {"function", TokenType::KW_FUNCTION},
        {"if", TokenType::KW_IF},
        {"integer", TokenType::KW_INTEGER},
        {"print", TokenType::KW_PRINT},
        {"return", TokenType::KW_RETURN},
        {"string", TokenType::KW_STRING},
        {"void", TokenType::KW_VOID},
        {"while", TokenType::KW_WHILE},
        {"true", TokenType::BOOL_LIT},
        {"false", TokenType::BOOL_LIT}};
    return t;
}

std::string hex2(unsigned char c) {
    static const char* d = "0123456789ABCDEF";
    return std::string("0x") + d[c >> 4] + d[c & 15];
}

}

Lexer::Lexer(std::string source, std::string filename) : src_(std::move(source)), file_(std::move(filename)) {}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    }
    else if (!isContinuationByte(c)) ++col_;
    return c;
}

SourceLocation Lexer::here() const {
    SourceLocation l;
    l.file = file_;
    l.line = line_;
    l.column = col_;
    return l;
}

void Lexer::error(const SourceLocation& loc, const std::string& msg) {
    Diagnostic d;
    d.phase = Diagnostic::Phase::Lexical;
    d.loc = loc;
    d.message = msg;
    diags_.push_back(std::move(d));
}

void Lexer::emit(TokenType t, std::size_t start, const SourceLocation& loc) {
    Token tok;
    tok.type = t;
    tok.lexeme = src_.substr(start, pos_ - start);
    tok.loc = loc;
    tok.offset = start;
    tok.length = pos_ - start;
    tokens_.push_back(std::move(tok));
}

void Lexer::skipWhitespace() {
    while (!atEnd()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') advance();
        else break;
    }
}

std::vector<Token> Lexer::tokenize() {
    tokens_.clear();
    diags_.clear();
    pos_ = 0;
    line_ = 1;
    col_ = 1;
    for (;;) {
        skipWhitespace();
        if (atEnd()) break;
        scanToken();
    }
    Token eof;
    eof.type = TokenType::END_OF_FILE;
    eof.loc = here();
    eof.offset = pos_;
    tokens_.push_back(eof);
    return tokens_;
}

void Lexer::scanToken() {
    std::size_t start = pos_;
    SourceLocation loc = here();
    char c = peek();

    if (isAlpha(c)) scanIdentOrKeyword(start, loc);
    else if (isDigit(c)) scanNumber(start, loc);
    else if (c == '"') scanString(start, loc);
    else if (c == '\'') scanChar(start, loc);
    else if (c == '/' && peek(1) == '/') {
        while (!atEnd() && peek() != '\n') advance();
        emit(TokenType::LINE_COMMENT, start, loc);
    } else if (c == '/' && peek(1) == '*') scanBlockComment(start, loc);
    else scanSymbol(start, loc);
}

void Lexer::scanIdentOrKeyword(std::size_t start, const SourceLocation& loc) {
    while (!atEnd() && isAlnum(peek())) advance();
    auto it = keywordTable().find(src_.substr(start, pos_ - start));
    emit(it != keywordTable().end() ? it->second : TokenType::IDENT, start, loc);
}

void Lexer::scanNumber(std::size_t start, const SourceLocation& loc) {
    while (!atEnd() && isDigit(peek())) advance();
    try {
        (void)std::stoll(src_.substr(start, pos_ - start));
    }
    catch (const std::out_of_range&) {
        error(loc, "integer literal out of range (64-bit)");
    }
    emit(TokenType::INT_LIT, start, loc);
}

bool Lexer::scanEscape() {
    SourceLocation loc = here();
    advance();
    if (atEnd() || peek() == '\n') return false;
    char e = advance();
    switch (e) {
        case 'n':
        case 't':
        case 'r':
        case '0':
        case '\\':
        case '"':
        case '\'': break;
        default: error(loc, std::string("invalid escape sequence '\\") + e + "'");
    }
    return true;
}

void Lexer::scanString(std::size_t start, const SourceLocation& loc) {
    advance();
    std::size_t count = 0;
    bool closed = false;
    while (!atEnd()) {
        char c = peek();
        if (c == '\n') break;
        if (c == '"') {
            advance();
            closed = true;
            break;
        }
        if (c == '\\') {
            if (!scanEscape()) break;
            ++count;
            continue;
        }
        advance();
        if (!isContinuationByte(c)) ++count;
    }
    if (!closed) {
        error(loc, "unterminated string literal");
        emit(TokenType::INVALID, start, loc);
        return;
    }
    if (count > 255) error(loc, "string literal is longer than 255 characters");
    emit(TokenType::STRING_LIT, start, loc);
}

void Lexer::scanChar(std::size_t start, const SourceLocation& loc) {
    advance();
    if (atEnd() || peek() == '\n') {
        error(loc, "unterminated character literal");
        emit(TokenType::INVALID, start, loc);
        return;
    }
    if (peek() == '\'') {
        advance();
        error(loc, "empty character literal");
        emit(TokenType::INVALID, start, loc);
        return;
    }
    bool ascii = true;
    if (peek() == '\\') {
        if (!scanEscape()) {
            error(loc, "unterminated character literal");
            emit(TokenType::INVALID, start, loc);
            return;
        }
    } else {
        if (static_cast<unsigned char>(peek()) >= 0x80) ascii = false;
        advance();
        while (!atEnd() && isContinuationByte(peek())) advance();
    }
    if (!atEnd() && peek() == '\'') {
        advance();
        if (!ascii) {
            error(loc, "character literal must be a single ASCII character");
            emit(TokenType::INVALID, start, loc);
        }
        else emit(TokenType::CHAR_LIT, start, loc);
        return;
    }
    while (!atEnd() && peek() != '\n' && peek() != '\'') advance();
    if (!atEnd() && peek() == '\'') {
        advance();
        error(loc, "character literal contains more than one character");
    }
    else error(loc, "unterminated character literal");
    emit(TokenType::INVALID, start, loc);
}

void Lexer::scanBlockComment(std::size_t start, const SourceLocation& loc) {
    advance();
    advance();
    while (!atEnd()) {
        if (peek() == '*' && peek(1) == '/') {
            advance();
            advance();
            emit(TokenType::BLOCK_COMMENT, start, loc);
            return;
        }
        advance();
    }
    error(loc, "unterminated block comment");
    emit(TokenType::INVALID, start, loc);
}

void Lexer::emitInvalidChar(std::size_t start, const SourceLocation& loc, const std::string& hint) {
    unsigned char first = static_cast<unsigned char>(advance());
    while (!atEnd() && isContinuationByte(peek())) advance();
    std::string what;
    if (first >= 0x80) what = "'" + src_.substr(start, pos_ - start) + "'";
    else if (first >= 0x20 && first < 0x7F) what = std::string("'") + static_cast<char>(first) + "'";
    else what = "(byte " + hex2(first) + ")";
    error(loc, "invalid character " + what + hint);
    emit(TokenType::INVALID, start, loc);
}

void Lexer::scanSymbol(std::size_t start, const SourceLocation& loc) {
    char c = peek();
    char n = peek(1);
    auto one = [&](TokenType t) {
        advance();
        emit(t, start, loc);
    };
    auto two = [&](TokenType t) {
        advance();
        advance();
        emit(t, start, loc);
    };
    switch (c) {
        case '+': n == '+' ? two(TokenType::INC) : one(TokenType::PLUS); break;
        case '-': n == '-' ? two(TokenType::DEC) : one(TokenType::MINUS); break;
        case '*': one(TokenType::STAR); break;
        case '/': one(TokenType::SLASH); break;
        case '%': one(TokenType::PERCENT); break;
        case '^': one(TokenType::CARET); break;
        case '!': n == '=' ? two(TokenType::NOT_EQ) : one(TokenType::NOT); break;
        case '=': n == '=' ? two(TokenType::EQ_EQ) : one(TokenType::ASSIGN); break;
        case '<': n == '=' ? two(TokenType::LE) : one(TokenType::LT); break;
        case '>': n == '=' ? two(TokenType::GE) : one(TokenType::GT); break;
        case '&': if (n == '&') two(TokenType::AND_AND); else emitInvalidChar(start, loc, " (did you mean '&&'?)"); break;
        case '|': if (n == '|') two(TokenType::OR_OR); else emitInvalidChar(start, loc, " (did you mean '||'?)"); break;
        case '(': one(TokenType::LPAREN); break;
        case ')': one(TokenType::RPAREN); break;
        case '[': one(TokenType::LBRACKET); break;
        case ']': one(TokenType::RBRACKET); break;
        case '{': one(TokenType::LBRACE); break;
        case '}': one(TokenType::RBRACE); break;
        case ',': one(TokenType::COMMA); break;
        case ';': one(TokenType::SEMI); break;
        case ':': one(TokenType::COLON); break;
        default: emitInvalidChar(start, loc);
    }
}

}
