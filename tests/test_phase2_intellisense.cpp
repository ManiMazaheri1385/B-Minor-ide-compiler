#include <iostream>
#include "diagnostic.hpp"
#include "intellisense.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

using namespace bminor;

static int g_total = 0, g_failed = 0;
#define CHECK(cond) do { ++g_total; if (!(cond)) { ++g_failed; std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; } } while (0)
#define CHECK_EQ(a, b) do { ++g_total; auto va = (a); auto vb = (b); if (!(va == vb)) { ++g_failed; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed\n  left : " << va << "\n  right: " << vb << "\n"; } } while (0)

static bool hasLabel(const std::vector<CompletionItem>& items, const std::string& label) {
    for (const auto& it : items) if (it.label == label) return true;
    return false;
}

static void testCompletionAndHover() {
    const std::string src =
        "sum: function integer (a: integer, b: integer) = {\n"
        "    result: integer = a + b;\n"
        "    res\n"
        "    return result;\n"
        "}\n"
        "main: function integer () = {\n"
        "    count: integer = 5;\n"
        "    msg: string = \"hi\";\n"
        "    x: integer = sum(c\n"
        "    return count;\n"
        "}\n";

    Lexer lx(src, "demo.bm");
    auto toks = lx.tokenize();
    Parser p(toks);
    auto ast = p.parseProgram();
    SemanticAnalyzer sema;
    sema.analyze(*ast);
    IntelliSense ide(src, toks, ast.get(), sema.symbolTable());

    // 1. Prefix completion inside incomplete statement ("res|")
    auto c1 = ide.complete(3, 8);
    CHECK(!c1.empty());
    CHECK_EQ(c1[0].label, std::string("result"));
    CHECK(!hasLabel(c1, "count")); // out of scope!

    // 2. Argument completion prioritizes type-matching symbols (integer)
    auto c2 = ide.complete(9, 23);
    CHECK(!c2.empty());
    CHECK_EQ(c2[0].label, std::string("count"));
    CHECK(c2[0].matchesExpectedType);

    // 3. Hover on 'result' in `return result;` (line 4, col 13)
    auto h = ide.hover(4, 13);
    CHECK(h.has_value());
    CHECK_EQ(h->name, std::string("result"));
    CHECK_EQ(h->kind, std::string("variable"));
    CHECK_EQ(h->type, std::string("integer"));
    CHECK(h->definitionLoc.line == 2);

    // 4. Hover on function call 'sum' (line 9, col 19)
    auto hf = ide.hover(9, 19);
    CHECK(hf.has_value());
    CHECK_EQ(hf->kind, std::string("function"));
    CHECK(hf->signature.find("-> integer") != std::string::npos);

    // 5. Type context completion after ':'
    const std::string tsrc = "x: int\n";
    Lexer tlx(tsrc, "t.bm");
    auto ttoks = tlx.tokenize();
    Parser tp(ttoks);
    auto tast = tp.parseProgram();
    SemanticAnalyzer ts;
    ts.analyze(*tast);
    IntelliSense tide(tsrc, ttoks, tast.get(), ts.symbolTable());
    auto tc = tide.complete(1, 7);
    CHECK(!tc.empty());
    CHECK_EQ(tc[0].label, std::string("integer"));
    CHECK_EQ(tc[0].kind, std::string("type"));

    // 6. Fuzzy matching ("fctl" -> "factorial")
    const std::string fsrc = "factorial: function integer (n: integer) = { return n; }\nmain: function integer () = { return fctl; }\n";
    Lexer flx(fsrc, "f.bm");
    auto ftoks = flx.tokenize();
    Parser fp(ftoks);
    auto fast = fp.parseProgram();
    SemanticAnalyzer fs;
    fs.analyze(*fast);
    IntelliSense fide(fsrc, ftoks, fast.get(), fs.symbolTable());
    auto fc = fide.complete(2, 42);
    CHECK(hasLabel(fc, "factorial"));
}

static void testDiagnosticJson() {
    Diagnostic d;
    d.phase = Diagnostic::Phase::Semantic;
    d.severity = Diagnostic::Severity::Warning;
    d.loc = {"a.bm", 3, 5};
    d.length = 4;
    d.code = "W2001";
    d.message = "variable \"x\" shadows outer";
    std::string j = d.toJson();
    CHECK(j.find("\"phase\":\"semantic\"") != std::string::npos);
    CHECK(j.find("\"severity\":\"warning\"") != std::string::npos);
    CHECK(j.find("\"code\":\"W2001\"") != std::string::npos);
    CHECK(j.find("\"length\":4") != std::string::npos);
    CHECK(j.find("\\\"x\\\"") != std::string::npos);
}

int main() {
    testCompletionAndHover();
    testDiagnosticJson();
    std::cout << (g_total - g_failed) << "/" << g_total << " phase2 intellisense checks passed\n";
    return g_failed == 0 ? 0 : 1;
}
