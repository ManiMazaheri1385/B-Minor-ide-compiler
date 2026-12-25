#include <fstream>
#include <iostream>
#include <sstream>
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

using namespace bminor;

static int g_total = 0, g_failed = 0;
#define CHECK(cond) do { ++g_total; if (!(cond)) { ++g_failed; std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; } } while (0)
#define CHECK_EQ(a, b) do { ++g_total; auto va = (a); auto vb = (b); if (!(va == vb)) { ++g_failed; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed\n  left : " << va << "\n  right: " << vb << "\n"; } } while (0)

struct Analyzed {
    NodePtr ast;
    SemanticAnalyzer sema;
    std::vector<Diagnostic> errors, warnings, infos;

    bool hasError(const std::string& sub) const {
        for (const auto& d : errors) if (d.message.find(sub) != std::string::npos) return true;
        return false;
    }
    bool hasWarning(const std::string& sub) const {
        for (const auto& d : warnings) if (d.message.find(sub) != std::string::npos) return true;
        return false;
    }
    bool hasInfo(const std::string& sub) const {
        for (const auto& d : infos) if (d.message.find(sub) != std::string::npos) return true;
        return false;
    }
    std::string dumpAstStr() const { std::ostringstream o; dumpAst(*ast, o); return o.str(); }
};

static Analyzed analyze(const std::string& src) {
    Analyzed r;
    Lexer lx(src, "test.bm");
    auto toks = lx.tokenize();
    Parser p(toks);
    r.ast = p.parseProgram();
    r.sema.analyze(*r.ast);
    for (const auto& d : r.sema.diagnostics()) {
        if (d.severity == Diagnostic::Severity::Error) r.errors.push_back(d);
        else if (d.severity == Diagnostic::Severity::Warning) r.warnings.push_back(d);
        else r.infos.push_back(d);
    }
    return r;
}

static std::string readFile(const std::string& p) {
    std::ifstream in(p, std::ios::binary); std::stringstream b; b << in.rdbuf(); return b.str();
}

static void testTypes() {
    auto i = makeIntegerType();
    auto b = makeBooleanType();
    auto c = makeCharType();
    auto s = makeStringType();
    auto v = makeVoidType();
    auto a5 = makeArrayType(i, 5);
    auto a3 = makeArrayType(i, 3);
    auto au = makeArrayType(i, -1);

    CHECK(typeEquals(i, makeIntegerType()));
    CHECK(!typeEquals(i, b));
    CHECK(!typeEquals(a5, a3));
    CHECK(isParamCompatible(au, a5));
    CHECK(isParamCompatible(au, a3));
    CHECK(!isParamCompatible(a5, a3));
    CHECK(isEqualityComparable(i) && isEqualityComparable(b) && isEqualityComparable(c) && isEqualityComparable(s));
    CHECK(!isEqualityComparable(v) && !isEqualityComparable(a5));
    CHECK(isPrintableType(i) && isPrintableType(s) && !isPrintableType(a5) && !isPrintableType(v));
    CHECK_EQ(a5->str(), std::string("array [5] integer"));
    CHECK_EQ(au->str(), std::string("array [] integer"));
}

static void testScopesAndForwardRefs() {
    // Two-pass forward reference via prototype
    auto r = analyze(
        "main: function integer () = { return square(4); }\n"
        "square: function integer (n: integer);\n"
        "square: function integer (n: integer) = { return n * n; }\n"
    );
    CHECK(r.errors.empty());
    CHECK(r.warnings.empty());
    CHECK(r.dumpAstStr().find(": integer") != std::string::npos);

    // Shadowing outer scope -> warning, NOT error
    auto sh = analyze(
        "x: integer = 10;\n"
        "main: function integer () = {\n"
        "    x: integer = 20;\n"
        "    if (x > 0) { print x; }\n"
        "    return 0;\n"
        "}\n"
    );
    CHECK(sh.errors.empty());
    CHECK(sh.hasWarning("shadows"));
    Scope* ifScope = sh.sema.symbolTable().findScopeAt(4, 15);
    Symbol* resolvedX = sh.sema.symbolTable().lookup("x", ifScope);
    CHECK(resolvedX != nullptr && resolvedX->definitionLoc.line == 3);

    // Duplicate declaration in same scope -> error
    auto dup = analyze("x: integer = 1;\nx: integer = 2;\n");
    CHECK(dup.hasError("duplicate declaration"));

    // Prototype signature mismatch -> error
    auto mis = analyze(
        "f: function integer (a: integer);\n"
        "f: function integer (a: boolean) = { return 0; }\n"
    );
    CHECK(mis.hasError("signature does not match"));

    // Undefined symbol -> error
    auto und = analyze("main: function integer () = { return nope; }\n");
    CHECK(und.hasError("undefined symbol 'nope'"));

    // Nested function definition -> semantic error
    auto nest = analyze("main: function integer () = { inner: function void () = {} return 0; }\n");
    CHECK(nest.hasError("nested function"));
}

static void testStrictTypeChecking() {
    // Arithmetic, logical, ordering, equality
    auto bad = analyze(
        "main: function integer () = {\n"
        "    a: integer = 1 + true;\n"
        "    b: boolean = 1 && true;\n"
        "    c: boolean = 'a' < 'b';\n"
        "    d: boolean = 1 == '1';\n"
        "    e: integer = \"hi\";\n"
        "    arr: array [2] integer = {1, 2};\n"
        "    f: boolean = arr == arr;\n"
        "    if (a) print arr;\n"
        "    return true;\n"
        "}\n"
    );
    CHECK(bad.hasError("arithmetic operator '+'"));
    CHECK(bad.hasError("logical operator '&&'"));
    CHECK(bad.hasError("ordering operator '<'"));
    CHECK(bad.hasError("cannot compare 'integer' and 'char'"));
    CHECK(bad.hasError("type mismatch in initializer"));
    CHECK(bad.hasError("not allowed on type 'array [2] integer'"));
    CHECK(bad.hasError("if condition must be of type 'boolean'"));
    CHECK(bad.hasError("cannot print expression of type 'array [2] integer'"));
    CHECK(bad.hasError("return type mismatch"));

    // Void function returning value & void variable
    auto vf = analyze(
        "v: void;\n"
        "foo: function void () = { return 5; }\n"
    );
    CHECK(vf.hasError("cannot have type 'void'"));
    CHECK(vf.hasError("void function cannot return a value"));

    // Function calls: arg count & arg type & array [] compatibility
    auto fc = analyze(
        "take: function void (a: array [] integer, c: char) = { print a[0], c; }\n"
        "main: function integer () = {\n"
        "    nums: array [3] integer = {1, 2, 3};\n"
        "    take(nums, 'x');\n"
        "    take(nums, 65);\n"
        "    take(nums);\n"
        "    return 0;\n"
        "}\n"
    );
    CHECK(fc.errors.size() == 2);
    CHECK(fc.hasError("expected 'char', got 'integer'"));
    CHECK(fc.hasError("expects 2 argument(s), got 1"));

    // Unsized non-param array & wrong initializer count & non-int index
    auto ar = analyze(
        "g: array [] integer;\n"
        "main: function integer () = {\n"
        "    a: array [2] integer = {1, 2, 3};\n"
        "    x: integer = a[true];\n"
        "    return x;\n"
        "}\n"
    );
    CHECK(ar.hasError("must specify a constant size"));
    CHECK(ar.hasError("expected 2"));
    CHECK(ar.hasError("array index must be of type 'integer'"));

    // Use before initialization (warning) & unused variable (info)
    auto ui = analyze(
        "main: function integer () = {\n"
        "    x: integer;\n"
        "    unused: integer = 99;\n"
        "    return x;\n"
        "}\n"
    );
    CHECK(ui.errors.empty());
    CHECK(ui.hasWarning("used before initialization"));
    CHECK(ui.hasInfo("never used"));

    // Full Phase 1 sample must pass with ZERO semantic errors!
    auto full = analyze(readFile(std::string(SAMPLES_DIR) + "/valid_full.bm"));
    CHECK(full.errors.empty());
    CHECK(full.warnings.empty());
}

int main() {
    testTypes();
    testScopesAndForwardRefs();
    testStrictTypeChecking();
    std::cout << (g_total - g_failed) << "/" << g_total << " phase2 semantic checks passed\n";
    return g_failed == 0 ? 0 : 1;
}
