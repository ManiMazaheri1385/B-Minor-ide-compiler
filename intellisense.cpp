#include "intellisense.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace bminor {

namespace {

bool isIdentChar(char c) {
    return ('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z') ||
           ('0' <= c && c <= '9') || c == '_';
}

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool posLessOrEq(int l1, int c1, int l2, int c2) {
    return l1 != l2 ? l1 < l2 : c1 <= c2;
}

}

std::string IntelliSense::jsonEscape(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '\\': o += "\\\\"; break;
            case '"':  o += "\\\""; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:   o += c;
        }
    }
    return o;
}

std::string CompletionItem::toJson() const {
    return "{\"label\":\"" + IntelliSense::jsonEscape(label) +
           "\",\"kind\":\"" + IntelliSense::jsonEscape(kind) +
           "\",\"detail\":\"" + IntelliSense::jsonEscape(detail) +
           "\",\"matchesExpectedType\":" + (matchesExpectedType ? "true" : "false") +
           ",\"score\":" + std::to_string(score) + "}";
}

std::string HoverInfo::format() const {
    std::string out = "[" + kind + "] " + name + " : ";
    out += !signature.empty() ? ("function " + signature) : type;
    out += "\ndefined at " + definitionLoc.str();
    out += " | refs: " + std::to_string(referenceCount);
    if (kind != "function") {
        out += std::string(" | initialized: ") + (isInitialized ? "yes" : "no");
        out += std::string(" | used: ") + (isUsed ? "yes" : "no");
    }
    return out;
}

std::string HoverInfo::toJson() const {
    return "{\"name\":\"" + IntelliSense::jsonEscape(name) +
           "\",\"kind\":\"" + IntelliSense::jsonEscape(kind) +
           "\",\"type\":\"" + IntelliSense::jsonEscape(type) +
           "\",\"signature\":\"" + IntelliSense::jsonEscape(signature) +
           "\",\"definitionFile\":\"" + IntelliSense::jsonEscape(definitionLoc.file) +
           "\",\"definitionLine\":" + std::to_string(definitionLoc.line) +
           ",\"definitionColumn\":" + std::to_string(definitionLoc.column) +
           ",\"references\":" + std::to_string(referenceCount) +
           ",\"initialized\":" + (isInitialized ? "true" : "false") +
           ",\"used\":" + (isUsed ? "true" : "false") + "}";
}

IntelliSense::IntelliSense(const std::string& source,
                           const std::vector<Token>& tokens,
                           const Node* ast,
                           const SymbolTable& symtab)
    : src_(source), toks_(tokens), ast_(ast), symtab_(symtab) {}

std::string IntelliSense::lineText(int line) const {
    std::istringstream in(src_);
    std::string s;
    for (int i = 1; std::getline(in, s); ++i) {
        if (i == line) {
            if (!s.empty() && s.back() == '\r') s.pop_back();
            return s;
        }
    }
    return "";
}

std::string IntelliSense::extractPrefix(int line, int column) const {
    std::string text = lineText(line);
    if (text.empty() || column <= 1) return "";
    int end = std::min<int>(column - 1, static_cast<int>(text.size()));
    int start = end;
    while (start > 0 && isIdentChar(text[static_cast<std::size_t>(start - 1)])) {
        --start;
    }
    return text.substr(static_cast<std::size_t>(start), static_cast<std::size_t>(end - start));
}

CompletionContextKind IntelliSense::detectContext(int line,
                                                  int column,
                                                  const std::string& prefix,
                                                  TypePtr& expectedType) const {
    expectedType = nullptr;
    std::string text = lineText(line);
    int end = std::min<int>(std::max(0, column - 1), static_cast<int>(text.size()));
    int beforePrefix = std::max(0, end - static_cast<int>(prefix.size()));
    int p = beforePrefix;
    while (p > 0 && (text[static_cast<std::size_t>(p - 1)] == ' ' || text[static_cast<std::size_t>(p - 1)] == '\t')) {
        --p;
    }

    // 1. Type context: after ':', "function", or "array [...]"
    if (p > 0 && text[static_cast<std::size_t>(p - 1)] == ':') {
        return CompletionContextKind::Type;
    }
    if (p > 0 && text[static_cast<std::size_t>(p - 1)] == ']') {
        // Check whether this bracket closes an array type declaration (array [N] <here>)
        std::string left = text.substr(0, static_cast<std::size_t>(p));
        if (left.find("array") != std::string::npos) return CompletionContextKind::Type;
    }
    {
        int wEnd = p;
        int wStart = wEnd;
        while (wStart > 0 && isIdentChar(text[static_cast<std::size_t>(wStart - 1)])) --wStart;
        std::string prevWord = text.substr(static_cast<std::size_t>(wStart), static_cast<std::size_t>(wEnd - wStart));
        if (prevWord == "function") return CompletionContextKind::Type;
    }

    // 2. Argument context: walk tokens before cursor to find an unclosed function call '('
    struct OpenCall {
        std::string name;
        int argIndex = 0;
    };
    std::vector<OpenCall> stack;
    for (std::size_t i = 0; i < toks_.size(); ++i) {
        const Token& t = toks_[i];
        if (t.type == TokenType::END_OF_FILE) break;
        if (isComment(t.type)) continue;
        if (!posLessOrEq(t.loc.line, t.loc.column, line, column - 1)) break;
        if (t.type == TokenType::LPAREN) {
            std::string callee;
            if (i > 0) {
                std::size_t prev = i;
                while (prev > 0 && isComment(toks_[prev - 1].type)) --prev;
                if (prev > 0 && toks_[prev - 1].type == TokenType::IDENT) {
                    callee = toks_[prev - 1].lexeme;
                }
            }
            stack.push_back({callee, 0});
        } else if (t.type == TokenType::RPAREN) {
            if (!stack.empty()) stack.pop_back();
        } else if (t.type == TokenType::COMMA) {
            if (!stack.empty()) ++stack.back().argIndex;
        }
    }

    if (!stack.empty() && !stack.back().name.empty()) {
        Scope* scope = symtab_.findScopeAt(line, column);
        Symbol* fn = symtab_.lookup(stack.back().name, scope);
        if (fn && fn->kind == SymbolKind::Function && fn->type && fn->type->kind == TypeKind::Function) {
            std::size_t idx = static_cast<std::size_t>(stack.back().argIndex);
            if (idx < fn->type->paramTypes.size()) {
                expectedType = fn->type->paramTypes[idx];
            }
            return CompletionContextKind::Argument;
        }
    }

    return CompletionContextKind::Expression;
}

int IntelliSense::matchScore(const std::string& candidate, const std::string& prefix) {
    if (prefix.empty()) return 10;
    std::string lc = toLower(candidate);
    std::string lp = toLower(prefix);

    if (candidate.rfind(prefix, 0) == 0) return 100 - static_cast<int>(candidate.size() - prefix.size());
    if (lc.rfind(lp, 0) == 0) return 80 - static_cast<int>(candidate.size() - prefix.size());

    // Subsequence fuzzy match (e.g. "fctl" -> "factorial")
    std::size_t pi = 0;
    for (std::size_t ci = 0; ci < lc.size() && pi < lp.size(); ++ci) {
        if (lc[ci] == lp[pi]) ++pi;
    }
    if (pi == lp.size()) return 40 - static_cast<int>(candidate.size() - prefix.size());
    return -1;
}

std::vector<CompletionItem> IntelliSense::complete(int line, int column) const {
    std::string prefix = extractPrefix(line, column);
    TypePtr expectedType;
    CompletionContextKind ctx = detectContext(line, column, prefix, expectedType);
    std::vector<CompletionItem> items;

    if (ctx == CompletionContextKind::Type) {
        static const char* const kTypes[] = {"integer", "boolean", "char", "string", "void", "array"};
        for (const char* t : kTypes) {
            int sc = matchScore(t, prefix);
            if (sc >= 0) {
                items.push_back({t, "type", "built-in B-Minor type", sc, true});
            }
        }
    } else {
        Scope* scope = symtab_.findScopeAt(line, column);
        auto visible = symtab_.visibleSymbols(scope);
        for (const Symbol* sym : visible) {
            int sc = matchScore(sym->name, prefix);
            if (sc < 0) continue;

            bool typeMatch = false;
            if (ctx == CompletionContextKind::Argument && expectedType) {
                if (sym->kind == SymbolKind::Function && sym->type && sym->type->returnType) {
                    typeMatch = isParamCompatible(expectedType, sym->type->returnType);
                } else {
                    typeMatch = isParamCompatible(expectedType, sym->type);
                }
                if (typeMatch) sc += 50;
            }
            // Prefer symbols from closer (inner) scopes
            if (sym->scope) sc += sym->scope->depth() * 2;

            CompletionItem item;
            item.label = sym->name;
            item.kind = symbolKindName(sym->kind);
            item.detail = sym->kind == SymbolKind::Function
                              ? ("function " + sym->signature)
                              : (sym->type ? sym->type->str() : "");
            item.matchesExpectedType = typeMatch;
            item.score = sc;
            items.push_back(std::move(item));
        }
    }

    std::sort(items.begin(), items.end(), [](const CompletionItem& a, const CompletionItem& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.label < b.label;
    });
    return items;
}

const Node* IntelliSense::findNodeAt(const Node* node, int line, int column) const {
    if (!node) return nullptr;
    // Search children first so the tightest matching node wins.
    for (const auto& ch : node->children) {
        if (const Node* hit = findNodeAt(ch.second.get(), line, column)) {
            return hit;
        }
    }
    if (node->symbolId >= 0 && !node->text.empty() && node->loc.line == line) {
        int start = node->loc.column;
        int end = start + static_cast<int>(node->text.size());
        if (column >= start && column < end) return node;
    }
    return nullptr;
}

std::optional<HoverInfo> IntelliSense::hover(int line, int column) const {
    const Node* hit = findNodeAt(ast_, line, column);
    if (!hit) return std::nullopt;
    const Symbol* sym = symtab_.getById(hit->symbolId);
    if (!sym) return std::nullopt;

    HoverInfo info;
    info.name = sym->name;
    info.kind = symbolKindName(sym->kind);
    info.type = sym->type ? sym->type->str() : "<unknown>";
    info.signature = sym->signature;
    info.definitionLoc = sym->definitionLoc;
    info.referenceCount = sym->references.size();
    info.isInitialized = sym->isInitialized;
    info.isUsed = sym->isUsed;
    return info;
}

}
