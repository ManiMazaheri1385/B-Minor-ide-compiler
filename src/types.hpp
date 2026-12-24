#pragma once
#include <memory>
#include <string>
#include <vector>

namespace bminor {

enum class TypeKind {
    Integer,
    Boolean,
    Char,
    String,
    Void,
    Array,
    Function,
    Error
};

struct Type;
using TypePtr = std::shared_ptr<Type>;

struct Type {
    TypeKind kind = TypeKind::Error;

    // Used when kind == Array
    TypePtr element;
    int arraySize = -1; // -1 means unsized (allowed only for function parameters)

    // Used when kind == Function
    TypePtr returnType;
    std::vector<TypePtr> paramTypes;
    std::vector<std::string> paramNames;

    bool isError() const { return kind == TypeKind::Error; }
    bool isAtomic() const {
        return kind == TypeKind::Integer || kind == TypeKind::Boolean ||
               kind == TypeKind::Char || kind == TypeKind::String;
    }
    std::string str() const;
    std::string signatureStr() const;
};

TypePtr makeIntegerType();
TypePtr makeBooleanType();
TypePtr makeCharType();
TypePtr makeStringType();
TypePtr makeVoidType();
TypePtr makeErrorType();
TypePtr makeArrayType(TypePtr element, int size = -1);
TypePtr makeFunctionType(TypePtr returnType,
                         std::vector<TypePtr> paramTypes,
                         std::vector<std::string> paramNames = {});
TypePtr simpleTypeFromName(const std::string& name);

bool typeEquals(const TypePtr& a, const TypePtr& b);
bool isParamCompatible(const TypePtr& expected, const TypePtr& actual);
bool isEqualityComparable(const TypePtr& t);
bool isPrintableType(const TypePtr& t);

}
