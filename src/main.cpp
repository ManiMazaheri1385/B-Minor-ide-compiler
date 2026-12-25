// bminor - command line driver: lexer -> parser -> semantic analyzer -> AST / IntelliSense / highlighter.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include "highlighter.hpp"
#include "intellisense.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

using namespace bminor;

static void usage() {
    std::cerr <<
        "usage: bminor [options] <file.bm>\n"
        "  --tokens               print the token stream\n"
        "  --ast                  print the (type-annotated) abstract syntax tree\n"
        "  --symbols              print the hierarchical symbol table\n"
        "  --ansi                 print the source highlighted for an ANSI terminal (default)\n"
        "  --html <file>          write a standalone highlighted HTML page\n"
        "  --json-diag            print diagnostics as a JSON array\n"
        "  --complete <line:col>  print context-aware completion items as JSON\n"
        "  --hover <line:col>     print hover information for symbol at line:col\n"
        "  --no-diag              do not print diagnostics\n"
        "  --no-warn              suppress warnings\n"
        "  --no-info              suppress info messages\n"
        "exit status: 0 = no errors, 1 = lexical/syntax/semantic errors found, 2 = usage / I/O error\n";
}

static bool parseLineCol(const std::string& spec, int& line, int& col) {
    auto pos = spec.find(':');
    if (pos == std::string::npos) return false;
    try {
        line = std::stoi(spec.substr(0, pos));
        col = std::stoi(spec.substr(pos + 1));
    } catch (...) {
        return false;
    }
    return line >= 1 && col >= 1;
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
        for (int i = 1; i < d.loc.column; ++i)
            std::cerr << (static_cast<std::size_t>(i) <= line.size() && line[static_cast<std::size_t>(i) - 1] == '\t' ? '\t' : ' ');
        std::cerr << "^";
        for (std::size_t i = 1; i < d.length; ++i) std::cerr << "~";
        std::cerr << "\n";
    }
}

static void printDiagnosticsJson(const std::vector<Diagnostic>& diags) {
    std::cout << "[\n";
    for (std::size_t i = 0; i < diags.size(); ++i) {
        std::cout << "  " << diags[i].toJson() << (i + 1 < diags.size() ? "," : "") << "\n";
    }
    std::cout << "]\n";
}

int main(int argc, char** argv) {
    std::string path, htmlOut, completePos, hoverPos;
    bool tokens = false, ast = false, symbols = false, ansi = false;
    bool jsonDiag = false, noDiag = false, noWarn = false, noInfo = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tokens") tokens = true;
        else if (a == "--ast") ast = true;
        else if (a == "--symbols") symbols = true;
        else if (a == "--ansi") ansi = true;
        else if (a == "--json-diag") jsonDiag = true;
        else if (a == "--no-diag") noDiag = true;
        else if (a == "--no-warn") noWarn = true;
        else if (a == "--no-info") noInfo = true;
        else if (a == "--html") {
            if (++i >= argc) { usage(); return 2; }
            htmlOut = argv[i];
        } else if (a == "--complete") {
            if (++i >= argc) { usage(); return 2; }
            completePos = argv[i];
        } else if (a == "--hover") {
            if (++i >= argc) { usage(); return 2; }
            hoverPos = argv[i];
        } else if (a == "-h" || a == "--help") { usage(); return 0; }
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
    SemanticAnalyzer sema;
    sema.analyze(*tree);

    std::vector<Diagnostic> diags = lexer.diagnostics();
    diags.insert(diags.end(), parser.diagnostics().begin(), parser.diagnostics().end());
    for (const auto& d : sema.diagnostics()) {
        if (noWarn && d.severity == Diagnostic::Severity::Warning) continue;
        if (noInfo && d.severity == Diagnostic::Severity::Info) continue;
        diags.push_back(d);
    }
    std::stable_sort(diags.begin(), diags.end(), [](const Diagnostic& a, const Diagnostic& b) {
        return a.loc.line != b.loc.line ? a.loc.line < b.loc.line : a.loc.column < b.loc.column;
    });

    if (!tokens && !ast && !symbols && !jsonDiag && completePos.empty() && hoverPos.empty() && htmlOut.empty()) {
        ansi = true;
    }

    if (tokens)
        for (const Token& t : toks) std::cout << t.loc.line << ":" << t.loc.column << "\t" << describeToken(t) << "\n";
    if (ast) dumpAst(*tree, std::cout);
    if (symbols) sema.symbolTable().dump(std::cout);

    IntelliSense ide(src, toks, tree.get(), sema.symbolTable());
    if (!completePos.empty()) {
        int line = 0, col = 0;
        if (!parseLineCol(completePos, line, col)) { std::cerr << "invalid --complete position\n"; return 2; }
        auto items = ide.complete(line, col);
        std::cout << "[\n";
        for (std::size_t i = 0; i < items.size(); ++i)
            std::cout << "  " << items[i].toJson() << (i + 1 < items.size() ? "," : "") << "\n";
        std::cout << "]\n";
    }
    if (!hoverPos.empty()) {
        int line = 0, col = 0;
        if (!parseLineCol(hoverPos, line, col)) { std::cerr << "invalid --hover position\n"; return 2; }
        if (auto info = ide.hover(line, col)) std::cout << info->format() << "\n";
        else std::cout << "(no symbol at " << line << ":" << col << ")\n";
    }
    if (jsonDiag) printDiagnosticsJson(diags);

    Highlighter hl(src, toks, tree.get());
    if (ansi) {
        std::string out = hl.renderAnsi();
        std::cout << out;
        if (out.empty() || out.back() != '\n') std::cout << "\n";
    }
    if (!htmlOut.empty()) {
        std::ofstream o(htmlOut, std::ios::binary);
        if (!o) { std::cerr << "cannot write '" << htmlOut << "'\n"; return 2; }
        o << hl.renderHtml(path, diags);
    }
    if (!noDiag && !jsonDiag) printDiagnostics(diags, src);

    bool hasErrors = false;
    for (const auto& d : diags) {
        if (d.severity == Diagnostic::Severity::Error) { hasErrors = true; break; }
    }
    return hasErrors ? 1 : 0;
}
