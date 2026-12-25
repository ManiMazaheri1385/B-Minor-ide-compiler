#include "highlighter.hpp"

namespace bminor {
namespace {

Category baseCategory(TokenType t) {
    if (isTypeKeyword(t)) return Category::TypeName;
    if (isKeyword(t)) return Category::Keyword;
    if (isOperator(t) || isDelimiter(t)) return Category::Operator;
    if (isComment(t)) return Category::Comment;
    switch (t) {
        case TokenType::IDENT:
            return Category::Variable;
        case TokenType::INT_LIT:
            return Category::Integer;
        case TokenType::BOOL_LIT:
            return Category::Boolean;
        case TokenType::STRING_LIT:
        case TokenType::CHAR_LIT:
            return Category::String;
        case TokenType::INVALID:
            return Category::Error;
        default:
            return Category::Default;
    }
}

const char* ansiStyle(Category c) {
    switch (c) {
        case Category::Keyword:
            return "\033[1;34m";          // bold blue
        case Category::TypeName:
            return "\033[36m";           // teal / cyan
        case Category::Variable:
            return "\033[97m";           // white
        case Category::Function:
            return "\033[38;5;220m";     // yellow / gold
        case Category::Integer:
            return "\033[38;5;208m";      // orange
        case Category::Boolean:
            return "\033[38;5;208m";      // orange
        case Category::String:
            return "\033[38;5;71m";        // warm green
        case Category::Operator:
            return "\033[38;5;250m";     // light gray
        case Category::Comment:
            return "\033[3;38;5;242m";    // dim gray, italic
        case Category::Error:
            return "\033[4;31m";            // red underline
        default:
            return "";
    }
}

const char* kReset = "\033[0m";

void appendAnsi(std::string& out, const std::string& text, Category c) {
    const char* style = ansiStyle(c);
    if (!*style) {
        out += text;
        return;
    }
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t nl = text.find('\n', pos);
        std::string part = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        if (!part.empty()) {
            out += style;
            out += part;
            out += kReset;
        }
        if (nl == std::string::npos) break;
        out += '\n';
        pos = nl + 1;
    }
}

std::string htmlEscape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '&':
                o += "&amp;";
                break;
            case '<':
                o += "&lt;";
                break;
            case '>':
                o += "&gt;";
                break;
            case '"':
                o += "&quot;";
                break;
            default:
                o += c;
        }
    }
    return o;
}

const char* kCss =
    "body{background:#1e1f22;color:#d7d7d7;font-family:system-ui,sans-serif;margin:2rem}\n"
    "pre.code{background:#16171a;padding:1rem 1.2rem;border-radius:8px;font:14px/1.5 ui-monospace,Consolas,monospace;overflow-x:auto;color:#f2f2f2}\n"
    ".kw{color:#4f8cff;font-weight:bold}\n"
    ".ty{color:#2ec4b6}\n"
    ".var{color:#f2f2f2}\n"
    ".fn{color:#e6c34a}\n"
    ".lit.num,.lit.bool{color:#ff9d3c}\n"
    ".lit.str{color:#7fbf6a}\n"
    ".op{color:#b4b4b4}\n"
    ".cmt{color:#707070;font-style:italic}\n"
    ".err{color:#ff5555;text-decoration:underline wavy #ff5555}\n"
    "ul.diags{font-family:ui-monospace,Consolas,monospace;font-size:13px}\n"
    "ul.diags li.err{color:#ff8888;text-decoration:none}\n"
    "ul.diags li.warn{color:#f5c542}\n"
    "ul.diags li.info{color:#7cc4ff}\n";

}

const char* categoryCssClass(Category c) {
    switch (c) {
        case Category::Keyword:
            return "kw";
        case Category::TypeName:
            return "ty";
        case Category::Variable:
            return "var";
        case Category::Function:
            return "fn";
        case Category::Integer:
            return "lit num";
        case Category::Boolean:
            return "lit bool";
        case Category::String:
            return "lit str";
        case Category::Operator:
            return "op";
        case Category::Comment:
            return "cmt";
        case Category::Error:
            return "err";
        default:
            return "";
    }
}

Highlighter::Highlighter(const std::string& source, const std::vector<Token>& tokens, const Node* ast)
    : src_(source), toks_(tokens) {
    cats_.reserve(tokens.size());
    for (const Token& t : tokens) cats_.push_back(baseCategory(t.type));
    if (ast) refineFromAst(*ast);
}

void Highlighter::set(int tokenIndex, Category c) {
    if (tokenIndex >= 0 && static_cast<std::size_t>(tokenIndex) < cats_.size()) cats_[static_cast<std::size_t>(tokenIndex)] = c;
}

void Highlighter::refineFromAst(const Node& root) {
    walk(root, [this](const Node& n) {
        switch (n.kind) {
            case NodeKind::FuncDecl:
                set(n.tokenIndex, Category::Function);
                break;
            case NodeKind::CallExpr:
                if (const Node* callee = n.child("callee"))
                    if (callee->kind == NodeKind::Identifier) set(callee->tokenIndex, Category::Function);
                break;
            case NodeKind::VarDecl:
            case NodeKind::Param:
                set(n.tokenIndex, Category::Variable);
                break;
            case NodeKind::SimpleType:
                set(n.tokenIndex, Category::TypeName);
                break;
            case NodeKind::ArrayType:
                set(n.tokenIndex, Category::Keyword);
                break;
            default:
                break;
        }
    });
}

std::string Highlighter::renderAnsi() const {
    std::string out;
    std::size_t pos = 0;
    for (std::size_t i = 0; i < toks_.size(); ++i) {
        const Token& t = toks_[i];
        if (t.type == TokenType::END_OF_FILE) break;
        if (t.offset > pos) out.append(src_, pos, t.offset - pos);
        appendAnsi(out, t.lexeme, cats_[i]);
        pos = t.offset + t.length;
    }
    if (pos < src_.size()) out.append(src_, pos, std::string::npos);
    return out;
}

std::string Highlighter::renderHtml(const std::string& title, const std::vector<Diagnostic>& diags) const {
    std::string out = "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<title>" + htmlEscape(title) +
                      "</title>\n<style>\n" + kCss + "</style>\n</head>\n<body>\n<h3>" + htmlEscape(title) + "</h3>\n<pre class=\"code\">";
    std::size_t pos = 0;
    for (std::size_t i = 0; i < toks_.size(); ++i) {
        const Token& t = toks_[i];
        if (t.type == TokenType::END_OF_FILE) break;
        if (t.offset > pos) out += htmlEscape(src_.substr(pos, t.offset - pos));
        const char* cls = categoryCssClass(cats_[i]);
        if (*cls) out += std::string("<span class=\"") + cls + "\">" + htmlEscape(t.lexeme) + "</span>";
        else out += htmlEscape(t.lexeme);
        pos = t.offset + t.length;
    }
    if (pos < src_.size()) out += htmlEscape(src_.substr(pos));
    out += "</pre>\n";
    if (!diags.empty()) {
        out += "<h4>Diagnostics</h4>\n<ul class=\"diags\">\n";
        for (const auto& d : diags) {
            const char* sevCls = d.severity == Diagnostic::Severity::Error   ? "err" :
                                 d.severity == Diagnostic::Severity::Warning ? "warn" : "info";
            out += std::string("<li class=\"") + sevCls + "\">" + htmlEscape(d.format()) + "</li>\n";
        }
        out += "</ul>\n";
    }
    out += "</body>\n</html>\n";
    return out;
}

}
