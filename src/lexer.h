#ifndef MINI_LEXER_H
#define MINI_LEXER_H

// ============================================================================
// Tokenizer for the Mini Compiler expression language.
//
// The Lexer reads characters through a CharSource (single-buffer or
// double-buffered) and produces the token stream consumed by the recursive-
// descent parser.
//
// Token set:
//   NUMBER      integer or floating-point literal   e.g.  42   3.14
//   IDENTIFIER  variable name                       e.g.  x   rate_1
//   PLUS        +
//   MINUS       -
//   MULTIPLY    *
//   DIVIDE      /
//   LPAREN      (
//   RPAREN      )
//   ASSIGN      =
//   NEWLINE     statement separator (one statement per line)
//   END_OF_FILE end of input
//
// '#' starts a comment that runs to the end of the line.
// ============================================================================

#include <string>
#include <vector>

#include "buffer.h"
#include "error_handler.h"

namespace mini {

enum class TokenType {
    NUMBER,
    IDENTIFIER,
    PLUS,
    MINUS,
    MULTIPLY,
    DIVIDE,
    LPAREN,
    RPAREN,
    ASSIGN,
    NEWLINE,
    END_OF_FILE
};

struct Token {
    TokenType type = TokenType::END_OF_FILE;
    std::string lexeme;
    double numberValue = 0.0;   // valid only for NUMBER
    int line = 1;

    bool operator==(const Token& other) const {
        return type == other.type && lexeme == other.lexeme &&
               numberValue == other.numberValue && line == other.line;
    }
    bool operator!=(const Token& other) const { return !(*this == other); }
};

const char* tokenTypeName(TokenType t);

class Lexer {
public:
    Lexer(CharSource& source, ErrorHandler& errors);

    // Returns the next token. At end of input it returns END_OF_FILE forever.
    Token nextToken();

private:
    CharSource& src_;
    ErrorHandler& errors_;

    // Two-character pushback register (the number scanner needs at most 2).
    // The register lives in the LEXER, not in the CharSource, so the
    // buffering layer only ever moves forward across buffer switches.
    int held_[2] = {-2, -2};
    int heldCount_ = 0;

    int getc();             // fetch next char (pushback-aware)
    void ungetc(int c);     // push back one character (max 2 in flight)
    int peek() { int c = getc(); ungetc(c); return c; }

    void skipSpaces();
    Token makeToken(TokenType t, std::string lexeme, int line, double value = 0.0);
};

// Convenience helper: tokenize an entire file with the given buffering strategy.
// Strategy: "single" or "double".
std::vector<Token> tokenizeFile(const std::string& path,
                                const std::string& strategy,
                                ErrorHandler& errors,
                                size_t* buffersFilled = nullptr);

} // namespace mini

#endif // MINI_LEXER_H
