#include <fstream>
#include <iostream>
#include <sstream>
#include "highlighter.hpp"
#include "lexer.hpp"
#include "parser.hpp"

using namespace bminor;

static int g_total = 0, g_failed = 0;
#define CHECK(cond) do { ++g_total; if (!(cond)) { ++g_failed; std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; } } while (0)
#define CHECK_EQ(a, b) do { ++g_total; auto va = (a); auto vb = (b); if (!(va == vb)) { ++g_failed; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed\n  left : " << va << "\n  right: " << vb << "\n"; } } while (0)

struct Parsed {
    std::string src;
    std::vector<Token> toks;
    NodePtr ast;
    std::vector<Diagnostic> lexDiags, parseDiags;
    std::string dump() const { std::ostringstream o; dumpAst(*ast, o); return o.str(); }
    bool has(const std::string& s) const { return dump().find(s) != std::string::npos; }
};

static Parsed parse(const std::string& src) {
    Parsed r; r.src = src;
    Lexer lx(src, "test.bm");
    r.toks = lx.tokenize();
    r.lexDiags = lx.diagnostics();
    Parser p(r.toks);
    r.ast = p.parseProgram();
    r.parseDiags = p.diagnostics();
    return r;
}

static std::vector<Token> lex(const std::string& src, std::vector<Diagnostic>* d = nullptr) {
    Lexer lx(src, "test.bm");
    auto t = lx.tokenize();
    if (d) *d = lx.diagnostics();
    return t;
}

static std::string kinds(const std::vector<Token>& t) {
    std::string s;
    for (const auto& k : t) { if (k.type == TokenType::END_OF_FILE) break; s += std::string(s.empty() ? "" : " ") + tokenTypeName(k.type); }
    return s;
}

static std::string readFile(const std::string& p) {
    std::ifstream in(p, std::ios::binary); std::stringstream b; b << in.rdbuf(); return b.str();
}

// ------------------------------------------------------------------ lexer
static void testLexer() {
    CHECK_EQ(kinds(lex("a<=b")), std::string("IDENT LE IDENT"));                 // maximal munch
    CHECK_EQ(kinds(lex("a<b")), std::string("IDENT LT IDENT"));
    CHECK_EQ(kinds(lex("x++ + y")), std::string("IDENT INC PLUS IDENT"));
    CHECK_EQ(kinds(lex("a---b")), std::string("IDENT DEC MINUS IDENT"));
    CHECK_EQ(kinds(lex("a==b!=c&&d||!e")), std::string("IDENT EQ_EQ IDENT NOT_EQ IDENT AND_AND IDENT OR_OR NOT IDENT"));
    CHECK_EQ(kinds(lex("return returned _return return1")), std::string("KW_RETURN IDENT IDENT IDENT")); // keyword priority
    CHECK_EQ(kinds(lex("true false truex")), std::string("BOOL_LIT BOOL_LIT IDENT"));
    CHECK_EQ(kinds(lex("array boolean char else for function if integer print return string void while")),
             std::string("KW_ARRAY KW_BOOLEAN KW_CHAR KW_ELSE KW_FOR KW_FUNCTION KW_IF KW_INTEGER KW_PRINT KW_RETURN KW_STRING KW_VOID KW_WHILE"));
    CHECK_EQ(kinds(lex("( ) [ ] { } , ; :")), std::string("LPAREN RPAREN LBRACKET RBRACKET LBRACE RBRACE COMMA SEMI COLON"));
    CHECK_EQ(kinds(lex("12abc")), std::string("INT_LIT IDENT"));
    CHECK_EQ(kinds(lex("\"hi\\n\" 'a' '\\n' '\\''")), std::string("STRING_LIT CHAR_LIT CHAR_LIT CHAR_LIT"));
    CHECK_EQ(kinds(lex("x // c\ny /* a\nb */ z")), std::string("IDENT LINE_COMMENT IDENT BLOCK_COMMENT IDENT"));

    // locations, lexemes, offsets
    auto t = lex("ab: integer\n  = 42;");
    CHECK_EQ(t[0].lexeme, std::string("ab"));  CHECK(t[0].loc.line == 1 && t[0].loc.column == 1);
    CHECK_EQ(t[2].lexeme, std::string("integer")); CHECK(t[2].loc.column == 5);
    CHECK_EQ(t[3].lexeme, std::string("=")); CHECK(t[3].loc.line == 2 && t[3].loc.column == 3);
    CHECK_EQ(t[4].lexeme, std::string("42")); CHECK(t[4].offset == 16);
    CHECK_EQ(t[4].loc.file, std::string("test.bm"));
    CHECK(t.back().type == TokenType::END_OF_FILE);
    auto bc = lex("/* a\nb */ x");
    CHECK(bc[1].loc.line == 2 && bc[1].loc.column == 6);  // line counting inside block comments

    // error recovery in the lexer
    std::vector<Diagnostic> d;
    auto e = lex("x: integer = 5@;\ny: integer = 10;", &d);
    CHECK_EQ(d.size(), std::size_t(1));
    CHECK(d[0].loc.line == 1 && d[0].loc.column == 15);
    bool sawInvalid = false, sawLater = false;
    for (auto& k : e) {
        if (k.type == TokenType::INVALID) { sawInvalid = true; CHECK_EQ(k.lexeme, std::string("@")); }
        if (k.type == TokenType::INT_LIT && k.lexeme == "10") sawLater = true;   // scanning resumed
    }
    CHECK(sawInvalid && sawLater);
    lex("s: string = \"abc\nnext", &d);   CHECK(d.size() == 1 && d[0].message.find("unterminated string") != std::string::npos);
    lex("/* never closed", &d);           CHECK(d.size() == 1 && d[0].message.find("unterminated block comment") != std::string::npos);
    lex("'ab'", &d);                      CHECK(d.size() == 1);
    lex("''", &d);                        CHECK(d.size() == 1);
    lex("\"a\\qb\"", &d);                 CHECK(d.size() == 1 && d[0].message.find("escape") != std::string::npos);
    lex("a & b | c", &d);                 CHECK(d.size() == 2);
    lex("\xC3\xA9", &d);                  CHECK(d.size() == 1);                 // one error for a whole UTF-8 char
    lex("99999999999999999999", &d);      CHECK(d.size() == 1);
    CHECK(lex("").size() == 1);           // just EOF
}

// ------------------------------------------------------------------ parser / AST
static void testParser() {
    auto f = parse("factorial: function integer ( n: integer ) = {\n if (n <= 1) return 1;\n return n * factorial(n - 1);\n}");
    CHECK(f.lexDiags.empty() && f.parseDiags.empty());
    CHECK(f.has("FuncDecl('factorial') @1:1"));
    CHECK(f.has("returnType: SimpleType('integer')"));
    CHECK(f.has("param[0]: Param('n')"));
    CHECK(f.has("ReturnStmt @3:2"));
    CHECK(f.has("value: BinaryExpr('*') @3:9"));
    CHECK(f.has("CallExpr('factorial')"));
    CHECK(f.has("arg[0]: BinaryExpr('-')"));
    CHECK(f.has("IntLiteral('1')"));

    // type annotation field exists and is empty after parsing
    bool allNull = true;
    walk(*f.ast, [&](const Node& n) { if (n.type.has_value()) allNull = false; });
    CHECK(allNull);

    // precedence and associativity
    auto p1 = parse("x: integer = a + b * c;");
    CHECK(p1.has("BinaryExpr('+')") && p1.has("right: BinaryExpr('*')"));
    auto p2 = parse("x: integer = a ^ b ^ c;");           // right associative
    CHECK(p2.has("right: BinaryExpr('^')"));
    auto p3 = parse("x: integer = a - b - c;");           // left associative
    CHECK(p3.has("left: BinaryExpr('-')"));
    auto p4 = parse("f: function void () = { a = b = c; }");
    CHECK(p4.has("right: AssignExpr('=')"));
    auto p5 = parse("f: function void () = { x = a < b && c == d || !e; }");
    CHECK(p5.has("BinaryExpr('||')") && p5.has("UnaryExpr('!')"));
    CHECK(p5.parseDiags.empty());

    // declarations
    auto d = parse("a: array [3] integer = {1,2,3};\nproto: function void (s: string);\nc: char = 'x';");
    CHECK(d.parseDiags.empty());
    CHECK(d.has("ArrayType('array')") && d.has("ArrayInit") && d.has("item[2]: IntLiteral('3')"));
    CHECK(d.has("FuncDecl('proto')") && !d.has("body:"));
    auto dang = parse("f: function void () = { if (a) if (b) x = 1; else x = 2; }");   // dangling else
    CHECK(dang.parseDiags.empty());
    CHECK(dang.has("then: IfStmt") && dang.has("else: ExprStmt"));

    // the complete sample parses without any diagnostic
    auto full = parse(readFile(std::string(SAMPLES_DIR) + "/valid_full.bm"));
    CHECK(full.lexDiags.empty());
    CHECK(full.parseDiags.empty());
    CHECK(!full.has("Error"));

    // real source locations are kept on nodes
    auto loc = parse("\n\n  x: integer = 1;");
    CHECK(loc.has("VarDecl('x') @3:3"));
}

// ------------------------------------------------------------------ error recovery
static void testRecovery() {
    auto r = parse("x: integer = ;\ny: integer = 42;\n");
    CHECK_EQ(r.parseDiags.size(), std::size_t(1));
    CHECK(r.parseDiags[0].loc.line == 1 && r.parseDiags[0].loc.column == 14);
    CHECK(r.has("Error @1:1"));
    CHECK(r.has("VarDecl('y')"));                     // parsing continued after the error

    auto p = parse("f: function integer (n: integer) = {\n if (n > 0\n {\n return n;\n }\n return 1;\n}\ng: integer = 2;");
    CHECK_EQ(p.parseDiags.size(), std::size_t(1));    // only the missing ')'
    CHECK(p.parseDiags[0].message.find("')'") != std::string::npos);
    CHECK(p.parseDiags[0].loc.line == 2);
    CHECK(p.has("IfStmt") && p.has("VarDecl('g')"));

    auto s = parse("x: integer = 5\ny: integer = 6;");  // missing ';' reported after '5'
    CHECK_EQ(s.parseDiags.size(), std::size_t(1));
    CHECK(s.parseDiags[0].loc.line == 1 && s.parseDiags[0].loc.column == 15);
    CHECK(s.has("VarDecl('x')") && s.has("VarDecl('y')") && !s.has("Error"));

    auto full = parse(readFile(std::string(SAMPLES_DIR) + "/syntax_errors.bm"));
    CHECK(full.parseDiags.size() >= 4);
    CHECK(full.has("VarDecl('y')") && full.has("VarDecl('v')") && full.has("VarDecl('w')"));

    // garbage must never hang or crash
    const char* junk[] = {"}", "{{{{", ")))", "x: ", "x: integer =", "f: function", "f: function integer (", "else", ";;;;",
                          "x: integer = {1,", "if (", "f: function void () = { if", "a b c d e", "x: array [", "\"", "'", "/*", "@@@@"};
    for (const char* j : junk) { auto q = parse(j); CHECK(q.ast != nullptr); }
    auto bad = parse("x = 1;");                       // statement at top level
    CHECK(!bad.parseDiags.empty());
    auto notLv = parse("f: function void () = { 1 = 2; }");
    CHECK(!notLv.parseDiags.empty());
    auto lexbad = parse("x: integer = 5@;\ny: integer = 10;");   // INVALID tokens are skipped by the parser
    CHECK(lexbad.parseDiags.empty() && lexbad.lexDiags.size() == 1);
    auto lexall = parse(readFile(std::string(SAMPLES_DIR) + "/lex_errors.bm"));   // no cascading syntax errors
    CHECK(lexall.parseDiags.empty());
    CHECK(lexall.lexDiags.size() == 7);
    auto inv = parse("f: function void () = {\n @ foo;\n x: integer = @;\n y: integer = 1;\n}");  // must terminate, no cascade
    CHECK(inv.parseDiags.empty() && inv.has("VarDecl('y')"));
    CHECK(lexall.has("VarDecl('x')") && lexall.has("VarDecl('y')") && lexall.has("VarDecl('msg')"));
}

// ------------------------------------------------------------------ highlighter
static Category catOf(const Parsed& p, const std::string& lexeme, int nth = 0) {
    Highlighter h(p.src, p.toks, p.ast.get());
    for (std::size_t i = 0; i < p.toks.size(); ++i)
        if (p.toks[i].lexeme == lexeme && nth-- == 0) return h.categories()[i];
    return Category::Default;
}

static void testHighlighter() {
    auto p = parse("add: function integer (a: integer, b: integer) = {\n return a + b;\n}\nmain: function integer () = {\n x: integer = add(1, 2);\n g(x);\n return x; // done\n}");
    CHECK(catOf(p, "add", 0) == Category::Function);   // declaration
    CHECK(catOf(p, "add", 1) == Category::Function);   // call
    CHECK(catOf(p, "main") == Category::Function);
    CHECK(catOf(p, "g") == Category::Function);
    CHECK(catOf(p, "x", 0) == Category::Variable);
    CHECK(catOf(p, "x", 1) == Category::Variable);     // argument of g(x) is a variable, not a function
    CHECK(catOf(p, "a") == Category::Variable);
    CHECK(catOf(p, "integer") == Category::TypeName);
    CHECK(catOf(p, "return") == Category::Keyword);
    CHECK(catOf(p, "function") == Category::Keyword);
    CHECK(catOf(p, "1") == Category::Integer);
    CHECK(catOf(p, "+") == Category::Operator);
    CHECK(catOf(p, "// done") == Category::Comment);

    auto q = parse("s: string = \"hi\"; b: boolean = true; c: char = 'c'; z: integer = 1 @ 2;");
    CHECK(catOf(q, "\"hi\"") == Category::String);
    CHECK(catOf(q, "'c'") == Category::String);
    CHECK(catOf(q, "true") == Category::Boolean);
    CHECK(catOf(q, "@") == Category::Error);

    // same lexeme, different role: `f` as a call vs. as a plain variable
    auto r = parse("t: function void () = { f(1); f = 2; }");
    CHECK(catOf(r, "f", 0) == Category::Function);
    CHECK(catOf(r, "f", 1) == Category::Variable);

    // rendering must reproduce the source exactly once the styling is removed
    auto strip = [](const std::string& s) {
        std::string o;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\033') { while (i < s.size() && s[i] != 'm') ++i; continue; }
            o += s[i];
        }
        return o;
    };
    auto full = parse(readFile(std::string(SAMPLES_DIR) + "/valid_full.bm"));
    Highlighter h(full.src, full.toks, full.ast.get());
    CHECK_EQ(strip(h.renderAnsi()), full.src);
    auto lexbad = parse(readFile(std::string(SAMPLES_DIR) + "/lex_errors.bm"));
    Highlighter hb(lexbad.src, lexbad.toks, lexbad.ast.get());
    CHECK_EQ(strip(hb.renderAnsi()), lexbad.src);
    CHECK(hb.renderAnsi().find("\033[4;31m") != std::string::npos);   // red underline present

    // multi-line comment never leaks color over a newline
    auto m = parse("/* a\nb */ x: integer;");
    Highlighter hm(m.src, m.toks, m.ast.get());
    CHECK(hm.renderAnsi().find("\033[3;38;5;242ma\033[0m\n") == std::string::npos);  // sanity
    CHECK(hm.renderAnsi().find("/* a\033[0m\n") != std::string::npos);

    // HTML
    auto h2 = parse("f: function boolean (a: integer) = { return a < 1 && true; }");
    Highlighter hh(h2.src, h2.toks, h2.ast.get());
    std::string html = hh.renderHtml("t<1>", {});
    CHECK(html.find("<pre class=\"code\">") != std::string::npos);
    CHECK(html.find("<span class=\"kw\">function</span>") != std::string::npos);
    CHECK(html.find("<span class=\"fn\">f</span>") != std::string::npos);
    CHECK(html.find("<span class=\"op\">&lt;</span>") != std::string::npos);   // escaping
    CHECK(html.find("<span class=\"lit bool\">true</span>") != std::string::npos);
    CHECK(html.find("<style>") != std::string::npos && html.find("<script") == std::string::npos);
    CHECK(html.find("<title>t&lt;1&gt;</title>") != std::string::npos);
}

int main() {
    testLexer();
    testParser();
    testRecovery();
    testHighlighter();
    std::cout << (g_total - g_failed) << "/" << g_total << " checks passed\n";
    return g_failed == 0 ? 0 : 1;
}
