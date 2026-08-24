#include "lexer.h"

#include <cctype>
#include <cstdlib>

namespace mini {

const char* tokenTypeName(TokenType t) {
    switch (t) {
        case TokenType::NUMBER:     return "NUMBER";
        case TokenType::IDENTIFIER: return "IDENTIFIER";
        case TokenType::PLUS:       return "PLUS";
        case TokenType::MINUS:      return "MINUS";
        case TokenType::MULTIPLY:   return "MULTIPLY";
        case TokenType::DIVIDE:     return "DIVIDE";
        case TokenType::LPAREN:     return "LPAREN";
        case TokenType::RPAREN:     return "RPAREN";
        case TokenType::ASSIGN:     return "ASSIGN";
        case TokenType::NEWLINE:    return "NEWLINE";
        case TokenType::END_OF_FILE:return "EOF";
    }
    return "UNKNOWN";
}

Lexer::Lexer(CharSource& source, ErrorHandler& errors)
    : src_(source), errors_(errors) {}

// Fetch the next character. Pushed-back characters are served first.
int Lexer::getc() {
    if (heldCount_ > 0) return held_[--heldCount_];
    return src_.next();
}

void Lexer::ungetc(int c) {
    if (heldCount_ < 2) held_[heldCount_++] = c;
}

void Lexer::skipSpaces() {
    while (true) {
        int c = getc();
        if (c == ' ' || c == '\t' || c == '\r') continue;
        ungetc(c);
        return;
    }
}

Token Lexer::makeToken(TokenType t, std::string lexeme, int line, double value) {
    Token tok;
    tok.type = t;
    tok.lexeme = std::move(lexeme);
    tok.line = line;
    tok.numberValue = value;
    return tok;
}

Token Lexer::nextToken() {
skipLoop:
    skipSpaces();
    int c = getc();

    if (c == -1) {
        return makeToken(TokenType::END_OF_FILE, "<EOF>", src_.line());
    }

    int startLine = src_.line();   // line of the token's first character

    // Comment: '#' ... end of line. The terminating NEWLINE is NOT consumed:
    // it is pushed back so it still separates statements.
    if (c == '#') {
        while (true) {
            int k = getc();
            if (k == -1 || k == '\n') {
                ungetc(k);          // newline (or EOF) handled next round
                break;
            }
        }
        goto skipLoop;
    }

    // Statement separator.
    if (c == '\n') {
        return makeToken(TokenType::NEWLINE, "\\n", startLine);
    }

    // NUMBER: integer or floating point literal.
    if (std::isdigit(static_cast<unsigned char>(c))) {
        std::string lex(1, static_cast<char>(c));
        bool hasDot = false;
        while (true) {
            int k = getc();
            if (k != -1 && std::isdigit(static_cast<unsigned char>(k))) {
                lex.push_back(static_cast<char>(k));
            } else if (k == '.' && !hasDot) {
                int after = getc();
                if (after != -1 && std::isdigit(static_cast<unsigned char>(after))) {
                    hasDot = true;
                    lex.push_back('.');
                    lex.push_back(static_cast<char>(after));
                } else {
                    // "12." or "12.x": the dot does not belong to the number.
                    ungetc(after);
                    ungetc(k);
                    break;
                }
            } else {
                ungetc(k);
                break;
            }
        }

        // Lexical error recovery for malformed numbers like "3.4.5" or
        // "12abc": report once, swallow the malformed tail, keep the valid
        // numeric prefix so parsing can continue.
        bool malformed = false;
        int k = getc();
        if (k == '.' || std::isalpha(static_cast<unsigned char>(k)) || k == '_') {
            malformed = true;
            lex.push_back(static_cast<char>(k));
            while (true) {
                int j = getc();
                if (j != -1 &&
                    (std::isalnum(static_cast<unsigned char>(j)) || j == '_' || j == '.')) {
                    lex.push_back(static_cast<char>(j));
                } else {
                    ungetc(j);
                    break;
                }
            }
        } else if (k != -1) {
            ungetc(k);
        }
        if (malformed) {
            errors_.lexicalError(startLine,
                                 "Malformed number '" + lex + "'.", 
                                 "Invalid digit sequence discarded; kept numeric prefix.");
        }

        double value = std::strtod(lex.c_str(), nullptr);
        return makeToken(TokenType::NUMBER, lex, startLine, value);
    }

    // IDENTIFIER: letter or underscore, then letters/digits/underscores.
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        std::string lex(1, static_cast<char>(c));
        while (true) {
            int k = getc();
            if (k != -1 &&
                (std::isalnum(static_cast<unsigned char>(k)) || k == '_')) {
                lex.push_back(static_cast<char>(k));
            } else {
                ungetc(k);
                break;
            }
        }
        return makeToken(TokenType::IDENTIFIER, lex, startLine);
    }

    // Operators and parentheses.
    switch (c) {
        case '+': return makeToken(TokenType::PLUS, "+", startLine);
        case '-': return makeToken(TokenType::MINUS, "-", startLine);
        case '*': return makeToken(TokenType::MULTIPLY, "*", startLine);
        case '/': return makeToken(TokenType::DIVIDE, "/", startLine);
        case '(': return makeToken(TokenType::LPAREN, "(", startLine);
        case ')': return makeToken(TokenType::RPAREN, ")", startLine);
        case '=': return makeToken(TokenType::ASSIGN, "=", startLine);
        default: break;
    }

    // Lexical error: illegal character. Recovery = skip it and rescan.
    std::string ch(1, static_cast<char>(c));
    errors_.lexicalError(startLine,
                         "Illegal character '" + ch + "'.",
                         "Character skipped; lexing continued.");
    goto skipLoop;
}

// ---------------------------------------------------------------------------
// tokenizeFile helper
// ---------------------------------------------------------------------------

std::vector<Token> tokenizeFile(const std::string& path,
                                const std::string& strategy,
                                ErrorHandler& errors,
                                size_t* buffersFilled) {
    std::vector<Token> tokens;

    if (strategy == "single") {
        SingleBufferSource source(path);
        Lexer lexer(source, errors);
        while (true) {
            Token t = lexer.nextToken();
            bool stop = (t.type == TokenType::END_OF_FILE);
            tokens.push_back(std::move(t));
            if (stop) break;
        }
        if (buffersFilled) *buffersFilled = 1;
        return tokens;
    }

    DoubleBufferSource source(path);
    Lexer lexer(source, errors);
    while (true) {
        Token t = lexer.nextToken();
        bool stop = (t.type == TokenType::END_OF_FILE);
        tokens.push_back(std::move(t));
        if (stop) break;
    }
    if (buffersFilled) *buffersFilled = source.buffersFilled();
    return tokens;
}

} // namespace mini
