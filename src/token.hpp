#pragma once

#include <cstddef>
#include <string>

namespace bminor {

struct SourceLocation {
    std::string file;
    int line = 1;
    int column = 1;

    std::string str() const {
        return (file.empty() ? "<input>" : file) + ":" + std::to_string(line) + ":" + std::to_string(column);
    }
};

enum class TokenType {
    KW_ARRAY,         // array
    KW_BOOLEAN,       // boolean
    KW_CHAR,          // char
    KW_ELSE,          // else
    KW_FOR,           // for
    KW_FUNCTION,      // function
    KW_IF,            // if
    KW_INTEGER,       // integer
    KW_PRINT,         // print
    KW_RETURN,        // return
    KW_STRING,        // string
    KW_VOID,          // void
    KW_WHILE,         // while

    IDENT,            // identifier (e.g., x, factorial)
    INT_LIT,          // integer literal (e.g., 42, 0)
    BOOL_LIT,         // true, false
    STRING_LIT,       // "hello\n"
    CHAR_LIT,         // 'a', '\n'

    PLUS,             // +
    MINUS,            // -
    STAR,             // *
    SLASH,            // /
    PERCENT,          // %
    CARET,            // ^
    INC,              // ++
    DEC,              // --
    NOT,              // !
    AND_AND,          // &&
    OR_OR,            // ||
    EQ_EQ,            // ==
    NOT_EQ,           // !=
    LT,               // <
    LE,               // <=
    GT,               // >
    GE,               // >=
    ASSIGN,           // =

    LPAREN,           // (
    RPAREN,           // )
    LBRACKET,         // [
    RBRACKET,         // ]
    LBRACE,           // {
    RBRACE,           // }
    COMMA,            // ,
    SEMI,             // ;
    COLON,            // :

    LINE_COMMENT,     // // ...
    BLOCK_COMMENT,    // /* ... */
    INVALID,          // invalid
    END_OF_FILE,      // EOF

    TOKEN_TYPE_COUNT_
};

struct Token {
    TokenType type = TokenType::INVALID;
    std::string lexeme;
    SourceLocation loc;
    std::size_t offset = 0;
    std::size_t length = 0;
};

const char* tokenTypeName(TokenType t);
bool isKeyword(TokenType t);
bool isTypeKeyword(TokenType t);
bool isLiteral(TokenType t);
bool isOperator(TokenType t);
bool isDelimiter(TokenType t);
bool isComment(TokenType t);
std::string describeToken(const Token& t);

}