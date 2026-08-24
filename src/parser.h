#ifndef MINI_PARSER_H
#define MINI_PARSER_H

// ============================================================================
// Recursive-descent parser for the Mini Compiler expression language.
//
// Grammar (left recursion eliminated; primes are parsed by functions whose
// names mirror the grammar exactly):
//
//   program      -> statement* EOF
//   statement    -> assignment
//                 | expression                    each followed by NEWLINE/EOF
//   assignment   -> IDENTIFIER '=' expression
//   expression   -> term expr'
//   expr'        -> '+' term expr' | '-' term expr' | epsilon
//   term         -> factor term'
//   term'        -> '*' factor term' | '/' factor term' | epsilon
//   factor       -> '(' expression ')' | NUMBER | IDENTIFIER
//
// Precedence emerges from the level structure: '(' > '*' '/' > '+' '-'.
//
// ---------------------------------------------------------------------------
// Error recovery - EXACTLY three techniques are implemented:
//
// 1. PANIC-MODE RECOVERY
//    Used when a statement cannot even begin (first token is not something
//    that may start a statement/expression). Tokens are discarded until a
//    synchronization token: NEWLINE or END_OF_FILE (the language has one
//    statement per line, so the newline is the natural sync point).
//
// 2. PHRASE-LEVEL RECOVERY
//    Small local corrections applied at the error site:
//      - missing closing parenthesis  -> insert virtual ')'
//      - missing operand              -> insert default operand 0
//      - stray/unexpected token       -> delete it and retry the rule
//      - junk after a complete expr   -> delete up to end of line
//
// 3. ERROR PRODUCTIONS (dedicated grammar handling for known mistakes)
//      EP1: '()' empty parentheses        -> placeholder value 0
//      EP2: unary +/- in operand position ('3 + + 4', '-5') -> signed factor
//      EP3: misplaced assignment ('x + y = 7', '2 = 3')     -> RHS parsed,
//           diagnostic issued, assignment side effect ignored
//
// GLOBAL CORRECTION IS NOT IMPLEMENTED IN THIS PROJECT.
// ============================================================================

#include <memory>
#include <vector>

#include "ast.h"
#include "error_handler.h"
#include "lexer.h"

namespace mini {

struct Statement {
    ASTPtr node;      // null if the statement was skipped by panic mode
    int line = 0;
};

class Parser {
public:
    Parser(std::vector<Token> tokens, ErrorHandler& errors);

    std::vector<Statement> parseProgram();

private:
    std::vector<Token> toks_;
    size_t pos_ = 0;
    ErrorHandler& err_;

    // Token-stream helpers.
    const Token& cur() const;
    const Token& peek(size_t ahead) const;
    bool check(TokenType t) const;
    bool match(TokenType t);
    Token advance();

    // Recovery helpers.
    void skipNewlines();
    void synchronizeStatement();

    // Grammar rules.
    Statement parseStatement();
    ASTPtr parseAssignment();
    ASTPtr parseExpression();
    ASTPtr parseExpressionPrime(ASTPtr lhs);   // expr'
    ASTPtr parseTerm();
    ASTPtr parseTermPrime(ASTPtr lhs);         // term'
    ASTPtr parseFactor();
    void finishStatement(int stmtLine);
};

} // namespace mini

#endif // MINI_PARSER_H
