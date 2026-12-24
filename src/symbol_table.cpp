#include "symbol_table.hpp"
#include <ostream>
#include <unordered_set>

namespace bminor {

const char* symbolKindName(SymbolKind k) {
    switch (k) {
        case SymbolKind::Variable:  return "variable";
        case SymbolKind::Function:  return "function";
        case SymbolKind::Parameter: return "parameter";
    }
    return "symbol";
}

int Scope::depth() const {
    int d = 0;
    for (const Scope* p = parent; p; p = p->parent) ++d;
    return d;
}

static bool posLessOrEq(int l1, int c1, int l2, int c2) {
    return l1 != l2 ? l1 < l2 : c1 <= c2;
}

bool Scope::contains(int line, int column) const {
    if (!parent) return true; // global scope covers the entire file
    if (!posLessOrEq(startLoc.line, startLoc.column, line, column)) return false;
    if (endLoc.line <= 0) return true;
    return posLessOrEq(line, column, endLoc.line, endLoc.column);
}

SymbolTable::SymbolTable() {
    global_ = std::make_unique<Scope>();
    global_->id = 0;
    global_->label = "Global Scope";
    current_ = global_.get();
}

Scope* SymbolTable::enterScope(const std::string& label,
                               const SourceLocation& startLoc,
                               const SourceLocation& endLoc) {
    auto s = std::make_unique<Scope>();
    s->id = nextScopeId_++;
    s->label = label;
    s->parent = current_;
    s->startLoc = startLoc;
    s->endLoc = endLoc;
    Scope* raw = s.get();
    current_->children.push_back(std::move(s));
    current_ = raw;
    return raw;
}

void SymbolTable::exitScope() {
    if (current_ && current_->parent) {
        current_ = current_->parent;
    }
}

Symbol* SymbolTable::bind(const std::string& name,
                          SymbolKind kind,
                          TypePtr type,
                          const SourceLocation& defLoc,
                          bool initialized) {
    auto sym = std::make_unique<Symbol>();
    sym->id = static_cast<int>(symbols_.size());
    sym->name = name;
    sym->kind = kind;
    sym->type = std::move(type);
    sym->scope = current_;
    sym->definitionLoc = defLoc;
    sym->isGlobal = (current_ == global_.get());
    sym->isInitialized = initialized;
    if (sym->type && sym->type->kind == TypeKind::Function) {
        sym->signature = sym->type->signatureStr();
    }
    Symbol* raw = sym.get();
    symbols_.push_back(std::move(sym));
    current_->entries[name] = raw;
    current_->ordered.push_back(raw);
    return raw;
}

Symbol* SymbolTable::lookup(const std::string& name, Scope* from) const {
    for (Scope* s = from ? from : current_; s; s = s->parent) {
        auto it = s->entries.find(name);
        if (it != s->entries.end()) return it->second;
    }
    return nullptr;
}

Symbol* SymbolTable::lookupCurrent(const std::string& name, Scope* from) const {
    Scope* s = from ? from : current_;
    if (!s) return nullptr;
    auto it = s->entries.find(name);
    return it != s->entries.end() ? it->second : nullptr;
}

Symbol* SymbolTable::findOuter(const std::string& name, Scope* from) const {
    Scope* s = from ? from : current_;
    if (!s || !s->parent) return nullptr;
    return lookup(name, s->parent);
}

Symbol* SymbolTable::getById(int id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= symbols_.size()) return nullptr;
    return symbols_[static_cast<std::size_t>(id)].get();
}

Scope* SymbolTable::findScopeAtRec(Scope* scope, int line, int column) {
    if (!scope || !scope->contains(line, column)) return nullptr;
    for (const auto& child : scope->children) {
        if (Scope* deeper = findScopeAtRec(child.get(), line, column)) {
            return deeper;
        }
    }
    return scope;
}

Scope* SymbolTable::findScopeAt(int line, int column) const {
    Scope* found = findScopeAtRec(global_.get(), line, column);
    return found ? found : global_.get();
}

std::vector<const Symbol*> SymbolTable::visibleSymbols(const Scope* from) const {
    std::vector<const Symbol*> out;
    std::unordered_set<std::string> seen;
    for (const Scope* s = from ? from : global_.get(); s; s = s->parent) {
        for (const Symbol* sym : s->ordered) {
            if (seen.insert(sym->name).second) {
                out.push_back(sym);
            }
        }
    }
    return out;
}

void SymbolTable::dumpScope(const Scope& scope, std::ostream& os, int indent) {
    std::string pad(static_cast<std::size_t>(indent) * 2, ' ');
    os << pad << scope.label;
    if (scope.parent && scope.startLoc.line > 0) {
        os << " @" << scope.startLoc.line << ":" << scope.startLoc.column;
        if (scope.endLoc.line > 0) {
            os << "-" << scope.endLoc.line << ":" << scope.endLoc.column;
        }
    }
    os << "\n";
    for (const Symbol* sym : scope.ordered) {
        os << pad << "  [" << symbolKindName(sym->kind) << "] '" << sym->name << "' : "
           << (sym->type ? sym->type->str() : "<unknown>")
           << "  defined at " << sym->definitionLoc.line << ":" << sym->definitionLoc.column;
        if (sym->isPrototype && !sym->isDefined) os << " (prototype)";
        if (!sym->references.empty()) {
            os << "  refs=" << sym->references.size();
        }
        os << "\n";
    }
    for (const auto& child : scope.children) {
        dumpScope(*child, os, indent + 1);
    }
}

void SymbolTable::dump(std::ostream& os) const {
    dumpScope(*global_, os, 0);
}

}
