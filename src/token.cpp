#include "token.hpp"

namespace bminor {

static const char* const kNames[] = {
    // Keywords
    "KW_ARRAY", "KW_BOOLEAN", "KW_CHAR", "KW_ELSE", "KW_FOR", "KW_FUNCTION", "KW_IF",
    "KW_INTEGER", "KW_PRINT", "KW_RETURN", "KW_STRING", "KW_VOID", "KW_WHILE",

    // Identifiers and Literals
    "IDENT", "INT_LIT", "BOOL_LIT", "STRING_LIT", "CHAR_LIT",

    // Operators
    "PLUS", "MINUS", "STAR", "SLASH", "PERCENT", "CARET",
    "INC", "DEC", "NOT", "AND_AND", "OR_OR",
    "EQ_EQ", "NOT_EQ", "LT", "LE", "GT", "GE", "ASSIGN",

    // Delimiters
    "LPAREN", "RPAREN", "LBRACKET", "RBRACKET", "LBRACE", "RBRACE",
    "COMMA", "SEMI", "COLON",

    // Trivia and Special
    "LINE_COMMENT", "BLOCK_COMMENT", "INVALID", "EOF"
};

static_assert(
    sizeof(kNames) / sizeof(kNames[0]) == static_cast<std::size_t>(TokenType::TOKEN_TYPE_COUNT_),
    "kNames must match TokenType"
);

const char* tokenTypeName(TokenType t) {
    const auto idx = static_cast<std::size_t>(t);
    if (idx >= static_cast<std::size_t>(TokenType::TOKEN_TYPE_COUNT_)) {
        return "UNKNOWN";
    }
    return kNames[idx];
}

bool isKeyword(TokenType t) {
    return TokenType::KW_ARRAY <= t && t <= TokenType::KW_WHILE;
}

bool isTypeKeyword(TokenType t) {
    return t == TokenType::KW_BOOLEAN ||
           t == TokenType::KW_CHAR    ||
           t == TokenType::KW_INTEGER ||
           t == TokenType::KW_STRING  ||
           t == TokenType::KW_VOID;
}

bool isLiteral(TokenType t) {
    return TokenType::INT_LIT <= t && t <= TokenType::CHAR_LIT;
}

bool isOperator(TokenType t) {
    return TokenType::PLUS <= t && t <= TokenType::ASSIGN;
}

bool isDelimiter(TokenType t) {
    return TokenType::LPAREN <= t && t <= TokenType::COLON;
}

bool isComment(TokenType t) {
    return t == TokenType::LINE_COMMENT || t == TokenType::BLOCK_COMMENT;
}

std::string describeToken(const Token& t) {
    if (isKeyword(t.type)) {
        return "KW(" + t.lexeme + ")";
    }

    switch (t.type) {
        case TokenType::IDENT:
            return "IDENT(" + t.lexeme + ")";
        case TokenType::INT_LIT:
            return "INT(" + t.lexeme + ")";
        case TokenType::BOOL_LIT:
            return "BOOL(" + t.lexeme + ")";
        case TokenType::STRING_LIT:
            return "STRING(" + t.lexeme + ")";
        case TokenType::CHAR_LIT:
            return "CHAR(" + t.lexeme + ")";
        case TokenType::INVALID:
            return "INVALID(" + t.lexeme + ")";
        case TokenType::ASSIGN:
            return "ASSIGN";
        default:
            break;
    }

    if (isOperator(t.type)) {
        return "OP(" + t.lexeme + ")";
    }

    return tokenTypeName(t.type);
}

}