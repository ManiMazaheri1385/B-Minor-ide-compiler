// bminor - command line driver: lexer -> parser -> AST -> highlighter.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include "highlighter.hpp"
#include "lexer.hpp"
#include "parser.hpp"

using namespace bminor;

static void usage() {
    std::cerr <<
        "usage: bminor [options] <file.bm>\n"
        "  --tokens        print the token stream\n"
        "  --ast           print the abstract syntax tree\n"
        "  --ansi          print the source highlighted for an ANSI terminal (default)\n"
        "  --html <file>   write a standalone highlighted HTML page\n"
        "  --no-diag       do not print diagnostics\n"
        "exit status: 0 = no errors, 1 = lexical/syntax errors found, 2 = usage / I/O error\n";
}

static std::string sourceLine(const std::string& src, int line) {
    std::istringstream in(src);
    std::string s;
    for (int i = 1; std::getline(in, s); ++i)
        if (i == line) {
            if (!s.empty() && s.back() == '\r') s.pop_back();
            return s;
        }
    return "";
}

static void printDiagnostics(const std::vector<Diagnostic>& diags, const std::string& src) {
    for (const auto& d : diags) {
        std::cerr << d.format() << "\n";
        std::string line = sourceLine(src, d.loc.line);
        if (line.empty()) continue;
        std::cerr << "    " << line << "\n    ";
        for (int i = 1; i < d.loc.column; ++i) std::cerr << (static_cast<std::size_t>(i) <= line.size() && line[static_cast<std::size_t>(i) - 1] == '\t' ? '\t' : ' ');
        std::cerr << "^\n";
    }
}

int main(int argc, char** argv) {
    std::string path, htmlOut;
    bool tokens = false, ast = false, ansi = false, noDiag = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tokens") tokens = true;
        else if (a == "--ast") ast = true;
        else if (a == "--ansi") ansi = true;
        else if (a == "--no-diag") noDiag = true;
        else if (a == "--html") {
            if (++i >= argc) {
            usage(); return 2;
        }
            htmlOut = argv[i];
        }
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else if (a.size() > 1 && a[0] == '-') { std::cerr << "unknown option: " << a << "\n"; usage(); return 2; }
        else path = a;
    }
    if (path.empty()) { usage(); return 2; }

    std::ifstream in(path, std::ios::binary);
    if (!in) { std::cerr << "cannot open '" << path << "'\n"; return 2; }
    std::stringstream buf; buf << in.rdbuf();
    const std::string src = buf.str();

    Lexer lexer(src, path);
    std::vector<Token> toks = lexer.tokenize();
    Parser parser(toks);
    NodePtr tree = parser.parseProgram();

    std::vector<Diagnostic> diags = lexer.diagnostics();
    diags.insert(diags.end(), parser.diagnostics().begin(), parser.diagnostics().end());
    std::stable_sort(diags.begin(), diags.end(), [](const Diagnostic& a, const Diagnostic& b) {
        return a.loc.line != b.loc.line ? a.loc.line < b.loc.line : a.loc.column < b.loc.column;
    });

    if (!tokens && !ast && htmlOut.empty()) ansi = true;
    if (tokens)
        for (const Token& t : toks) std::cout << t.loc.line << ":" << t.loc.column << "\t" << describeToken(t) << "\n";
    if (ast) dumpAst(*tree, std::cout);

    Highlighter hl(src, toks, tree.get());
    if (ansi) {
        std::string out = hl.renderAnsi();
        std::cout << out;
        if (out.empty() || out.back() != '\n') std::cout << "\n";
    }
    if (!htmlOut.empty()) {
        std::ofstream o(htmlOut, std::ios::binary);
        if (!o) {
            std::cerr << "cannot write '" << htmlOut << "'\n";
            return 2;
        }
        o << hl.renderHtml(path, diags);
    }
    if (!noDiag) printDiagnostics(diags, src);
    return diags.empty() ? 0 : 1;
}
