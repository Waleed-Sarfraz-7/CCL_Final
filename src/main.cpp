// ============================================================================
// Mini Compiler - Compiler Construction lab driver.
//
// Pipeline: input buffering -> tokenizer -> recursive-descent parser (+AST)
//           -> evaluation against the symbol table.
//
// Usage:
//   mini_compiler <source-file> [options]
//
// Options:
//   --lex            print the token stream after lexical analysis
//   --ast            print the AST of every parsed statement
//   --symtab         print the final symbol table
//   --buffer=MODE    buffering strategy for lexing: "double" (default,
//                    multi-threaded) or "single"
//   --bench [N]      benchmark single- vs double-buffer lexing of the file
//                    using N runs each (default 5); does not evaluate
//   --help           show help
// ============================================================================

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "ast.h"
#include "buffer.h"
#include "error_handler.h"
#include "lexer.h"
#include "parser.h"

namespace {

void printHelp(const char* prog) {
    std::cout <<
        "Mini Compiler - arithmetic expression language\n"
        "\n"
        "Usage:\n"
        "  " << prog << " <source-file> [options]\n"
        "\n"
        "Options:\n"
        "  --lex            print the token stream\n"
        "  --ast            print the AST of each statement\n"
        "  --symtab         print the final symbol table\n"
        "  --buffer=MODE    lexing buffer strategy: 'double' (default,\n"
        "                   multi-threaded two-buffer scheme) or 'single'\n"
        "  --bench [N]      benchmark single vs double buffering (N runs\n"
        "                   each, default 5)\n"
        "  --help           show this help\n"
        "\n"
        "Language: numbers (int/float), identifiers, + - * /, parentheses,\n"
        "assignment (x = expr), one statement per line, '#' comments.\n";
}

void printTokenStream(const std::vector<mini::Token>& tokens) {
    std::cout << "================ TOKEN STREAM =================\n";
    std::cout << std::left << std::setw(6) << "LINE" << " "
              << std::setw(12) << "TYPE" << " "
              << std::left << "LEXEME" << "\n";
    std::cout << "-----------------------------------------------\n";
    for (const auto& t : tokens) {
        std::cout << std::left << std::setw(6) << t.line << " "
                  << std::setw(12) << mini::tokenTypeName(t.type) << " "
                  << t.lexeme << "\n";
    }
    std::cout << "===============================================\n";
}

int runCompile(const std::string& path, const std::string& strategy,
               bool dumpLex, bool dumpAst, bool dumpSymtab) {
    mini::ErrorHandler errors;

    // ---- Phase 1: lexical analysis -------------------------------------
    size_t buffersFilled = 0;
    std::vector<mini::Token> tokens =
        mini::tokenizeFile(path, strategy, errors, &buffersFilled);
    std::cout << "Lexical analysis complete (" << strategy
              << "-buffer strategy";
    if (strategy == "double") {
        std::cout << ", producer thread filled " << buffersFilled
                  << " buffer(s)";
    }
    std::cout << "): " << tokens.size() << " tokens.\n";

    if (dumpLex) printTokenStream(tokens);

    // ---- Phase 2: parsing ----------------------------------------------
    mini::Parser parser(std::move(tokens), errors);
    std::vector<mini::Statement> program = parser.parseProgram();
    std::cout << "Parsing complete: " << program.size()
              << " statement(s).\n";

    if (dumpAst && !program.empty()) {
        std::cout << "\n================ ABSTRACT SYNTAX TREE ================\n";
        int index = 1;
        for (const auto& st : program) {
            std::cout << "--- Statement #" << index++
                      << " (line " << st.line << ") ---\n";
            st.node->print(std::cout, 2);
        }
        std::cout << "======================================================\n";
    }

    // ---- Phase 3: evaluation -------------------------------------------
    mini::SymbolTable symtab;
    for (const auto& st : program) {
        try {
            double v = st.node->evaluate(symtab);
            auto* assign = dynamic_cast<mini::AssignNode*>(st.node.get());
            if (assign) {
                std::cout << "Line " << st.line << ": " << assign->name()
                          << " = " << mini::formatNumber(v) << "\n";
            } else {
                std::cout << "Line " << st.line << ": "
                          << mini::formatNumber(v) << "\n";
            }
        } catch (const mini::EvalError& e) {
            errors.evaluationError(st.line, e.what());
        }
    }

    if (dumpSymtab) {
        std::cout << "\n";
        symtab.dump(std::cout);
    }

    errors.printSummary(std::cout);
    return errors.hasErrors() ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Benchmark: same lexer, same file, same work - only the buffering strategy
// differs. Token streams are compared to prove the strategies are equivalent.
// ---------------------------------------------------------------------------

struct BenchRow {
    std::string strategy;
    double avgMs = 0.0;
    double minMs = 0.0;
    size_t tokens = 0;
    double tokensPerSec = 0.0;
};

int runBenchmark(const std::string& path, int runs) {
    std::ifstream probe(path, std::ios::binary | std::ios::ate);
    if (!probe.is_open()) {
        std::cerr << "Error: cannot open '" << path << "'\n";
        return 1;
    }
    std::streamoff fsize = probe.tellg();
    probe.close();

    std::cout << "================ PERFORMANCE BENCHMARK ================\n";
    std::cout << "File: " << path << " (" << fsize << " bytes)\n";
    std::cout << "Runs per strategy: " << runs << "\n";
    std::cout << "Double-buffer capacity: "
              << mini::DoubleBufferSource::DEFAULT_CAPACITY << " bytes x 2\n";
    std::cout << "(double-buffer lexing runs a dedicated producer thread)\n\n";
    std::cout << std::left << std::setw(16) << "STRATEGY"
              << std::right << std::setw(14) << "AVG (ms)"
              << std::setw(12) << "MIN (ms)"
              << std::setw(12) << "TOKENS"
              << std::setw(18) << "TOKENS/SEC" << "\n";
    std::cout << "-------------------------------------------------------\n";

    std::vector<mini::Token> reference;
    bool streamsIdentical = true;

    const char* strategies[2] = {"single", "double"};
    for (const char* strat : strategies) {
        double totalMs = 0.0, minMs = -1.0;
        size_t tokenCount = 0;
        for (int r = 0; r < runs; ++r) {
            auto t0 = std::chrono::steady_clock::now();
            mini::ErrorHandler sink;
            std::vector<mini::Token> toks =
                mini::tokenizeFile(path, strat, sink);
            auto t1 = std::chrono::steady_clock::now();
            double ms =
                std::chrono::duration<double, std::milli>(t1 - t0).count();
            totalMs += ms;
            if (minMs < 0 || ms < minMs) minMs = ms;
            tokenCount = toks.size();
            if (r == 0 && reference.empty()) {
                reference = std::move(toks);
            } else if (toks != reference) {
                streamsIdentical = false;
            }
        }
        double avgMs = totalMs / runs;
        double tps = avgMs > 0.0 ? (static_cast<double>(tokenCount) / avgMs) * 1000.0 : 0.0;
        std::cout << std::left << std::setw(16) << strat
                  << std::right << std::setw(14) << std::fixed
                  << std::setprecision(3) << avgMs
                  << std::setw(12) << minMs
                  << std::setw(12) << tokenCount
                  << std::setw(18) << std::setprecision(0) << tps
                  << "\n";
    }

    std::cout << "\nToken streams identical across strategies: "
              << (streamsIdentical ? "YES" : "NO") << "\n";
    std::cout << "=======================================================\n";
    return streamsIdentical ? 0 : 2;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printHelp(argv[0]);
        return 1;
    }

    std::string path;
    std::string strategy = "double";   // default: multi-threaded double buffer
    bool dumpLex = false, dumpAst = false, dumpSymtab = false;
    bool bench = false;
    int benchRuns = 5;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp(argv[0]);
            return 0;
        } else if (arg == "--lex") {
            dumpLex = true;
        } else if (arg == "--ast") {
            dumpAst = true;
        } else if (arg == "--symtab") {
            dumpSymtab = true;
        } else if (arg.rfind("--buffer=", 0) == 0) {
            strategy = arg.substr(9);
            if (strategy != "single" && strategy != "double") {
                std::cerr << "Unknown buffer mode '" << strategy
                          << "' (use single|double)\n";
                return 1;
            }
        } else if (arg == "--bench") {
            bench = true;
            if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) {
                benchRuns = std::atoi(argv[++i]);
                if (benchRuns < 1) benchRuns = 1;
            }
        } else if (!arg.empty() && arg[0] == '-' && arg != "-") {
            std::cerr << "Unknown option: " << arg << "\n";
            printHelp(argv[0]);
            return 1;
        } else {
            if (!path.empty()) {
                std::cerr << "Multiple input files given ('" << path
                          << "', '" << arg << "')\n";
                return 1;
            }
            path = arg;
        }
    }

    if (path.empty()) {
        printHelp(argv[0]);
        return 1;
    }

    {
        std::ifstream probe(path);
        if (!probe.is_open()) {
            std::cerr << "Error: cannot open source file '" << path << "'\n";
            return 1;
        }
    }

    try {
        if (bench) return runBenchmark(path, benchRuns);
        return runCompile(path, strategy, dumpLex, dumpAst, dumpSymtab);
    } catch (const std::exception& e) {
        std::cerr << "Internal error: " << e.what() << "\n";
        return 2;
    }
}
