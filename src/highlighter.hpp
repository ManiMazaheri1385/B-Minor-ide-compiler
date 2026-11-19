#pragma once
#include <string>
#include <vector>
#include "ast.hpp"
#include "diagnostic.hpp"
#include "token.hpp"

namespace bminor {

enum class Category { Default, Keyword, TypeName, Variable, Function, Integer, String, Boolean, Operator, Comment, Error };

class Highlighter {
public:
    
    Highlighter(const std::string& source, const std::vector<Token>& tokens, const Node* ast);

    const std::vector<Category>& categories() const {
        return cats_;
    }
    std::string renderAnsi() const;
    std::string renderHtml(const std::string& title, const std::vector<Diagnostic>& diags) const;

private:
    const std::string& src_;
    const std::vector<Token>& toks_;
    std::vector<Category> cats_;
    void refineFromAst(const Node& root);
    void set(int tokenIndex, Category c);
};

const char* categoryCssClass(Category c);

}
