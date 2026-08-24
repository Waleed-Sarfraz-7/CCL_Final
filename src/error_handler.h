#ifndef MINI_ERROR_HANDLER_H
#define MINI_ERROR_HANDLER_H

// ============================================================================
// Central diagnostic collector.
//
// Every diagnostic is printed immediately in a readable multi-line block and
// stored so the driver can print a summary (including how often each error-
// recovery technique fired) at the end of the run.
//
// Output format example:
//
//   Syntax Error at line 3:
//     Unexpected token '*'.
//     Expected NUMBER, IDENTIFIER, or '('.
//     Recovery: Phrase-level recovery.
//     Action: Inserted missing operand 0.
//     Parsing continued.
//
// The three implemented parser recovery techniques are PANIC_MODE,
// PHRASE_LEVEL and ERROR_PRODUCTION. Global correction is deliberately NOT
// implemented in this project.
// ============================================================================

#include <iostream>
#include <string>
#include <vector>

namespace mini {

enum class ErrorCategory { LEXICAL, SYNTAX, EVALUATION };

enum class RecoveryTechnique {
    NONE,
    PANIC_MODE,          // discard tokens until a synchronization token
    PHRASE_LEVEL,        // small local fix (insert/delete/replace one token)
    ERROR_PRODUCTION     // dedicated grammar rule for a known mistake pattern
};

inline const char* techniqueName(RecoveryTechnique t) {
    switch (t) {
        case RecoveryTechnique::NONE:             return "None";
        case RecoveryTechnique::PANIC_MODE:       return "Panic-mode recovery";
        case RecoveryTechnique::PHRASE_LEVEL:     return "Phrase-level recovery";
        case RecoveryTechnique::ERROR_PRODUCTION: return "Error production";
    }
    return "Unknown";
}

struct Diagnostic {
    ErrorCategory category;
    int line = 0;
    std::string found;      // what was encountered ("Unexpected token '*'")
    std::string expected;   // what was expected ("Expected NUMBER or '('")
    std::string action;     // what the recover step did
    RecoveryTechnique technique = RecoveryTechnique::NONE;
    bool recovered = true;  // did compilation continue after this error?
};

class ErrorHandler {
public:
    // Lexical error: message + short recovery note.
    void lexicalError(int line, const std::string& problem,
                      const std::string& action) {
        Diagnostic d;
        d.category = ErrorCategory::LEXICAL;
        d.line = line;
        d.found = problem;
        d.action = action;
        print(d);
        diags_.push_back(std::move(d));
    }

    // Syntax error raised by the parser, tagged with the recovery technique.
    void syntaxError(int line, const std::string& found,
                     const std::string& expected, RecoveryTechnique tech,
                     const std::string& action, bool recovered = true) {
        Diagnostic d;
        d.category = ErrorCategory::SYNTAX;
        d.line = line;
        d.found = found;
        d.expected = expected;
        d.technique = tech;
        d.action = action;
        d.recovered = recovered;
        print(d);
        diags_.push_back(std::move(d));
    }

    // Runtime/evaluation error (division by zero, undefined variable, ...).
    void evaluationError(int line, const std::string& problem) {
        Diagnostic d;
        d.category = ErrorCategory::EVALUATION;
        d.line = line;
        d.found = problem;
        d.recovered = true;   // evaluation moves on to the next statement
        print(d);
        diags_.push_back(std::move(d));
    }

    bool hasErrors() const { return !diags_.empty(); }

    void printSummary(std::ostream& os) const {
        size_t lex = 0, syn = 0, ev = 0;
        size_t panic = 0, phrase = 0, prod = 0;
        for (const auto& d : diags_) {
            switch (d.category) {
                case ErrorCategory::LEXICAL:     lex++; break;
                case ErrorCategory::EVALUATION:  ev++;  break;
                case ErrorCategory::SYNTAX:
                    syn++;
                    if (d.technique == RecoveryTechnique::PANIC_MODE) panic++;
                    else if (d.technique == RecoveryTechnique::PHRASE_LEVEL) phrase++;
                    else if (d.technique == RecoveryTechnique::ERROR_PRODUCTION) prod++;
                    break;
            }
        }
        os << "================ COMPILATION SUMMARY ================\n";
        os << "Lexical errors:     " << lex << "\n";
        os << "Syntax errors:      " << syn
           << "  (panic-mode: " << panic
           << ", phrase-level: " << phrase
           << ", error-productions: " << prod << ")\n";
        os << "Evaluation errors:  " << ev << "\n";
        if (diags_.empty()) {
            os << "Result: input processed successfully with no errors.\n";
        } else {
            os << "Result: finished with " << diags_.size()
               << " error(s); parsing recovered and continued.\n";
        }
        os << "=====================================================\n";
    }

private:
    static void print(const Diagnostic& d) {
        const char* title =
            d.category == ErrorCategory::LEXICAL ? "Lexical Error" :
            d.category == ErrorCategory::SYNTAX  ? "Syntax Error"  :
                                                   "Evaluation Error";
        std::cout << "\n" << title << " at line " << d.line << ":\n";
        if (!d.found.empty())    std::cout << "  " << d.found << "\n";
        if (!d.expected.empty()) std::cout << "  Expected " << d.expected << ".\n";
        if (d.technique != RecoveryTechnique::NONE)
            std::cout << "  Recovery: " << techniqueName(d.technique) << ".\n";
        if (!d.action.empty())   std::cout << "  Action: " << d.action << "\n";
        std::cout << (d.recovered ? "  Parsing continued.\n"
                                  : "  Parsing stopped.\n");
    }

    std::vector<Diagnostic> diags_;
};

} // namespace mini

#endif // MINI_ERROR_HANDLER_H
