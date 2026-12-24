#pragma once
#include <iosfwd>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "token.hpp"
#include "types.hpp"

namespace bminor {

enum class SymbolKind {
    Variable,
    Function,
    Parameter
};

const char* symbolKindName(SymbolKind k);

struct Scope;

struct Symbol {
    int id = -1;
    std::string name;
    SymbolKind kind = SymbolKind::Variable;
    TypePtr type;
    Scope* scope = nullptr;
    SourceLocation definitionLoc;
    std::vector<SourceLocation> references;
    std::string signature;       // formatted signature for functions
    bool isPrototype = false;    // true until matching function body is seen
    bool isDefined = false;      // true once function body or variable decl exists
    bool isInitialized = false;
    bool isUsed = false;
    bool isGlobal = false;
};

struct Scope {
    int id = 0;
    std::string label;
    Scope* parent = nullptr;
    SourceLocation startLoc;
    SourceLocation endLoc;
    std::vector<std::unique_ptr<Scope>> children;
    std::unordered_map<std::string, Symbol*> entries;
    std::vector<Symbol*> ordered;

    int depth() const;
    bool contains(int line, int column) const;
};

class SymbolTable {
public:
    SymbolTable();

    Scope* globalScope() const { return global_.get(); }
    Scope* currentScope() const { return current_; }

    Scope* enterScope(const std::string& label, const SourceLocation& startLoc, const SourceLocation& endLoc);
    void exitScope();

    Symbol* bind(const std::string& name,
                 SymbolKind kind,
                 TypePtr type,
                 const SourceLocation& defLoc,
                 bool initialized = false);

    Symbol* lookup(const std::string& name, Scope* from = nullptr) const;
    Symbol* lookupCurrent(const std::string& name, Scope* from = nullptr) const;
    Symbol* findOuter(const std::string& name, Scope* from = nullptr) const;
    Symbol* getById(int id) const;

    Scope* findScopeAt(int line, int column) const;
    std::vector<const Symbol*> visibleSymbols(const Scope* from) const;
    const std::vector<std::unique_ptr<Symbol>>& allSymbols() const { return symbols_; }

    void dump(std::ostream& os) const;

private:
    std::unique_ptr<Scope> global_;
    Scope* current_ = nullptr;
    int nextScopeId_ = 1;
    std::vector<std::unique_ptr<Symbol>> symbols_;

    static void dumpScope(const Scope& scope, std::ostream& os, int indent);
    static Scope* findScopeAtRec(Scope* scope, int line, int column);
};

}
