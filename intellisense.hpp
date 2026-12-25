#pragma once
#include <optional>
#include <string>
#include <vector>
#include "ast.hpp"
#include "symbol_table.hpp"
#include "token.hpp"

namespace bminor {

enum class CompletionContextKind {
    Expression,
    Argument,
    Type
};

struct CompletionItem {
    std::string label;
    std::string kind;    // "variable", "parameter", "function", "type"
    std::string detail;  // type or function signature
    int score = 0;
    bool matchesExpectedType = false;

    std::string toJson() const;
};

struct HoverInfo {
    std::string name;
    std::string kind;
    std::string type;
    std::string signature;
    SourceLocation definitionLoc;
    std::size_t referenceCount = 0;
    bool isInitialized = false;
    bool isUsed = false;

    std::string format() const;
    std::string toJson() const;
};

class IntelliSense {
public:
    IntelliSense(const std::string& source,
                 const std::vector<Token>& tokens,
                 const Node* ast,
                 const SymbolTable& symtab);

    std::vector<CompletionItem> complete(int line, int column) const;
    std::optional<HoverInfo> hover(int line, int column) const;
    static std::string jsonEscape(const std::string& s);

private:
    const std::string& src_;
    const std::vector<Token>& toks_;
    const Node* ast_;
    const SymbolTable& symtab_;

    std::string lineText(int line) const;
    std::string extractPrefix(int line, int column) const;
    CompletionContextKind detectContext(int line,
                                        int column,
                                        const std::string& prefix,
                                        TypePtr& expectedType) const;
    static int matchScore(const std::string& candidate, const std::string& prefix);
    const Node* findNodeAt(const Node* node, int line, int column) const;
};

}
