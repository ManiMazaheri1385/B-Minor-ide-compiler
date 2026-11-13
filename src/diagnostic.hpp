#pragma once
#include <string>
#include "token.hpp"

namespace bminor {

struct Diagnostic {
    enum class Phase { Lexical, Syntax };
    Phase phase = Phase::Lexical;
    SourceLocation loc;
    std::string message;

    std::string format() const {
        return loc.str() + ": " + (phase == Phase::Lexical ? "lexical error: " : "syntax error: ") + message;
    }
};

}