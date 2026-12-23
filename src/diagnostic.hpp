#pragma once
#include <cstddef>
#include <string>
#include "token.hpp"

namespace bminor {

struct Diagnostic {
    enum class Phase { Lexical, Syntax, Semantic };
    enum class Severity { Error, Warning, Info };

    Phase phase = Phase::Lexical;
    Severity severity = Severity::Error;
    SourceLocation loc;
    std::size_t length = 0;
    std::string code;
    std::string message;

    const char* phaseName() const {
        switch (phase) {
            case Phase::Lexical:  return "lexical";
            case Phase::Syntax:   return "syntax";
            case Phase::Semantic: return "semantic";
        }
        return "unknown";
    }

    const char* severityName() const {
        switch (severity) {
            case Severity::Error:   return "error";
            case Severity::Warning: return "warning";
            case Severity::Info:    return "info";
        }
        return "error";
    }

    std::string format() const {
        std::string head = loc.str() + ": " + phaseName() + " " + severityName();
        if (!code.empty()) head += " [" + code + "]";
        return head + ": " + message;
    }

    std::string toJson() const {
        auto esc = [](const std::string& s) {
            std::string o;
            o.reserve(s.size());
            for (char c : s) {
                switch (c) {
                    case '\\': o += "\\\\"; break;
                    case '"':  o += "\\\""; break;
                    case '\n': o += "\\n";  break;
                    case '\r': o += "\\r";  break;
                    case '\t': o += "\\t";  break;
                    default:   o += c;
                }
            }
            return o;
        };
        const std::string file = loc.file.empty() ? "<input>" : loc.file;
        return std::string("{\"phase\":\"") + phaseName() +
               "\",\"severity\":\"" + severityName() +
               "\",\"code\":\"" + esc(code) +
               "\",\"file\":\"" + esc(file) +
               "\",\"line\":" + std::to_string(loc.line) +
               ",\"column\":" + std::to_string(loc.column) +
               ",\"length\":" + std::to_string(length == 0 ? 1 : length) +
               ",\"message\":\"" + esc(message) + "\"}";
    }
};

}
