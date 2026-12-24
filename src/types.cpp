#include "types.hpp"

namespace bminor {

std::string Type::str() const {
    switch (kind) {
        case TypeKind::Integer: return "integer";
        case TypeKind::Boolean: return "boolean";
        case TypeKind::Char:    return "char";
        case TypeKind::String:  return "string";
        case TypeKind::Void:    return "void";
        case TypeKind::Error:   return "<error>";
        case TypeKind::Array: {
            std::string s = "array [";
            if (arraySize >= 0) s += std::to_string(arraySize);
            s += "] " + (element ? element->str() : "<unknown>");
            return s;
        }
        case TypeKind::Function:
            return "function " + signatureStr();
    }
    return "<unknown>";
}

std::string Type::signatureStr() const {
    std::string s = "(";
    for (std::size_t i = 0; i < paramTypes.size(); ++i) {
        if (i > 0) s += ", ";
        if (i < paramNames.size() && !paramNames[i].empty()) {
            s += paramNames[i] + ": ";
        }
        s += paramTypes[i] ? paramTypes[i]->str() : "<unknown>";
    }
    s += ") -> " + (returnType ? returnType->str() : "void");
    return s;
}

static TypePtr makePrimitive(TypeKind k) {
    auto t = std::make_shared<Type>();
    t->kind = k;
    return t;
}

TypePtr makeIntegerType() {
    static const TypePtr t = makePrimitive(TypeKind::Integer);
    return t;
}

TypePtr makeBooleanType() {
    static const TypePtr t = makePrimitive(TypeKind::Boolean);
    return t;
}

TypePtr makeCharType() {
    static const TypePtr t = makePrimitive(TypeKind::Char);
    return t;
}

TypePtr makeStringType() {
    static const TypePtr t = makePrimitive(TypeKind::String);
    return t;
}

TypePtr makeVoidType() {
    static const TypePtr t = makePrimitive(TypeKind::Void);
    return t;
}

TypePtr makeErrorType() {
    static const TypePtr t = makePrimitive(TypeKind::Error);
    return t;
}

TypePtr makeArrayType(TypePtr element, int size) {
    auto t = std::make_shared<Type>();
    t->kind = TypeKind::Array;
    t->element = std::move(element);
    t->arraySize = size;
    return t;
}

TypePtr makeFunctionType(TypePtr returnType,
                         std::vector<TypePtr> paramTypes,
                         std::vector<std::string> paramNames) {
    auto t = std::make_shared<Type>();
    t->kind = TypeKind::Function;
    t->returnType = std::move(returnType);
    t->paramTypes = std::move(paramTypes);
    t->paramNames = std::move(paramNames);
    return t;
}

TypePtr simpleTypeFromName(const std::string& name) {
    if (name == "integer") return makeIntegerType();
    if (name == "boolean") return makeBooleanType();
    if (name == "char")    return makeCharType();
    if (name == "string")  return makeStringType();
    if (name == "void")    return makeVoidType();
    return makeErrorType();
}

bool typeEquals(const TypePtr& a, const TypePtr& b) {
    if (!a || !b) return false;
    if (a->isError() || b->isError()) return true; // suppress cascading errors
    if (a->kind != b->kind) return false;

    if (a->kind == TypeKind::Array) {
        // Unsized array types (e.g. array [] integer) match any size only if checked
        // via isParamCompatible; strict equality checks size as well when both specify one.
        if (a->arraySize != b->arraySize) return false;
        return typeEquals(a->element, b->element);
    }
    if (a->kind == TypeKind::Function) {
        if (!typeEquals(a->returnType, b->returnType)) return false;
        if (a->paramTypes.size() != b->paramTypes.size()) return false;
        for (std::size_t i = 0; i < a->paramTypes.size(); ++i) {
            if (!isParamCompatible(a->paramTypes[i], b->paramTypes[i])) return false;
            if (!isParamCompatible(b->paramTypes[i], a->paramTypes[i])) return false;
        }
        return true;
    }
    return true;
}

bool isParamCompatible(const TypePtr& expected, const TypePtr& actual) {
    if (!expected || !actual) return false;
    if (expected->isError() || actual->isError()) return true;
    if (expected->kind != actual->kind) return false;

    if (expected->kind == TypeKind::Array) {
        // Parameter 'array [] T' accepts any 'array [N] T' or 'array [] T'.
        if (expected->arraySize >= 0 && actual->arraySize >= 0 &&
            expected->arraySize != actual->arraySize) {
            return false;
        }
        return isParamCompatible(expected->element, actual->element);
    }
    return typeEquals(expected, actual);
}

bool isEqualityComparable(const TypePtr& t) {
    if (!t || t->isError()) return true;
    return t->isAtomic(); // excludes void, array, and function
}

bool isPrintableType(const TypePtr& t) {
    if (!t || t->isError()) return true;
    return t->isAtomic(); // integer, boolean, char, string
}

}
