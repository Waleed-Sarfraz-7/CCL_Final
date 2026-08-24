#include "parser.h"

namespace mini {

Parser::Parser(std::vector<Token> tokens, ErrorHandler& errors)
    : toks_(std::move(tokens)), err_(errors) {}

// ---------------------------------------------------------------------------
// Token-stream helpers
// ---------------------------------------------------------------------------

const Token& Parser::cur() const { return toks_[pos_]; }

const Token& Parser::peek(size_t ahead) const {
    size_t i = pos_ + ahead;
    if (i >= toks_.size()) return toks_.back();   // always ends with EOF
    return toks_[i];
}

bool Parser::check(TokenType t) const { return cur().type == t; }

bool Parser::match(TokenType t) {
    if (check(t)) {
        ++pos_;
        return true;
    }
    return false;
}

Token Parser::advance() { return toks_[pos_++]; }

void Parser::skipNewlines() {
    while (check(TokenType::NEWLINE)) ++pos_;
}

// ---------------------------------------------------------------------------
// PANIC-MODE RECOVERY
//
// Discard tokens until a synchronization token is reached. The language has
// one statement per line, so NEWLINE is the natural sync point; END_OF_FILE
// is the ultimate fallback. The newline itself is consumed so parsing can
// resume cleanly with the next statement.
// ---------------------------------------------------------------------------
void Parser::synchronizeStatement() {
    while (!check(TokenType::NEWLINE) && !check(TokenType::END_OF_FILE)) {
        ++pos_;
    }
    if (check(TokenType::NEWLINE)) ++pos_;
}

// ---------------------------------------------------------------------------
// Program / statement level
// ---------------------------------------------------------------------------

std::vector<Statement> Parser::parseProgram() {
    std::vector<Statement> program;
    skipNewlines();
    while (!check(TokenType::END_OF_FILE)) {
        Statement st = parseStatement();
        if (st.node) program.push_back(std::move(st));
        skipNewlines();
    }
    return program;
}

static bool startsExpression(TokenType t) {
    switch (t) {
        case TokenType::NUMBER:
        case TokenType::IDENTIFIER:
        case TokenType::LPAREN:
        case TokenType::PLUS:      // unary sign -> handled as error production
        case TokenType::MINUS:     // unary sign -> handled as error production
            return true;
        default:
            return false;
    }
}

Statement Parser::parseStatement() {
    int line = cur().line;

    // assignment -> IDENTIFIER '=' expression
    if (check(TokenType::IDENTIFIER) && peek(1).type == TokenType::ASSIGN) {
        Statement st;
        st.line = line;
        st.node = parseAssignment();
        return st;
    }

    if (startsExpression(cur().type)) {
        ASTPtr node = parseExpression();

        // EP3: misplaced assignment, e.g. "2 = 3" or "x + y = 7".
        // The base grammar only allows assignment at statement start with an
        // IDENTIFIER on the left. Seeing '=' here is a known mistake pattern,
        // so it gets a dedicated rule instead of a generic failure.
        if (check(TokenType::ASSIGN)) {
            Token op = advance();
            ASTPtr rhs = parseExpression();
            (void)rhs;  // parsed for recovery; deliberately discarded
            err_.syntaxError(
                line,
                "Assignment '" + op.lexeme +
                    "' outside a statement-initial 'IDENTIFIER =' position.",
                "'+', '-', '*', '/', ')', NEWLINE or EOF",
                RecoveryTechnique::ERROR_PRODUCTION,
                "Parsed right-hand side and ignored the assignment.");
        }

        finishStatement(line);
        Statement st;
        st.line = line;
        st.node = std::move(node);
        return st;
    }

    // Nothing that can start a statement: fall back to panic mode.
    err_.syntaxError(
        line,
        "Statement begins with unexpected token '" + cur().lexeme + "' (" +
            tokenTypeName(cur().type) + ").",
        "IDENTIFIER, NUMBER or '('",
        RecoveryTechnique::PANIC_MODE,
        "Skipped tokens until newline/end of file.");
    synchronizeStatement();
    Statement st;
    st.line = line;
    st.node = nullptr;
    return st;
}

ASTPtr Parser::parseAssignment() {
    Token id = advance();          // IDENTIFIER
    advance();                     // '='
    // A missing right-hand side is handled inside parseFactor, which inserts
    // a default operand (phrase-level recovery) when it sees NEWLINE/EOF.
    ASTPtr value = parseExpression();

    // EP3 also covers chained/misplaced assignments such as "x = y + z = 9".
    if (check(TokenType::ASSIGN)) {
        Token op = advance();
        ASTPtr rhs = parseExpression();
        (void)rhs;
        err_.syntaxError(
            id.line,
            "Second assignment '" + op.lexeme +
                "' inside an assignment statement.",
            "'+', '-', '*', '/', NEWLINE or EOF",
            RecoveryTechnique::ERROR_PRODUCTION,
            "Parsed extra right-hand side and ignored it.");
    }

    finishStatement(id.line);
    return std::make_unique<AssignNode>(id.lexeme, std::move(value), id.line);
}

// After a complete statement, exactly one NEWLINE (or EOF) may remain.
// Anything else is junk following a valid expression.
void Parser::finishStatement(int stmtLine) {
    if (match(TokenType::NEWLINE)) return;
    if (check(TokenType::END_OF_FILE)) return;

    err_.syntaxError(
        stmtLine,
        "Unexpected token '" + cur().lexeme + "' (" +
            tokenTypeName(cur().type) + ") after end of expression.",
        "NEWLINE or EOF",
        RecoveryTechnique::PHRASE_LEVEL,
        "Deleted unexpected token(s) up to end of line.");
    while (!check(TokenType::NEWLINE) && !check(TokenType::END_OF_FILE)) {
        ++pos_;
    }
    match(TokenType::NEWLINE);
}

// ---------------------------------------------------------------------------
// expression -> term expr'
// ---------------------------------------------------------------------------

ASTPtr Parser::parseExpression() {
    ASTPtr lhs = parseTerm();
    return parseExpressionPrime(std::move(lhs));
}

// expr' -> '+' term expr' | '-' term expr' | epsilon
ASTPtr Parser::parseExpressionPrime(ASTPtr lhs) {
    if (match(TokenType::PLUS)) {
        ASTPtr rhs = parseTerm();
        return parseExpressionPrime(std::make_unique<BinaryOpNode>(
            '+', std::move(lhs), std::move(rhs)));
    }
    if (match(TokenType::MINUS)) {
        ASTPtr rhs = parseTerm();
        return parseExpressionPrime(std::make_unique<BinaryOpNode>(
            '-', std::move(lhs), std::move(rhs)));
    }
    return lhs;   // epsilon
}

// ---------------------------------------------------------------------------
// term -> factor term'
// ---------------------------------------------------------------------------

ASTPtr Parser::parseTerm() {
    ASTPtr lhs = parseFactor();
    return parseTermPrime(std::move(lhs));
}

// term' -> '*' factor term' | '/' factor term' | epsilon
ASTPtr Parser::parseTermPrime(ASTPtr lhs) {
    if (match(TokenType::MULTIPLY)) {
        ASTPtr rhs = parseFactor();
        return parseTermPrime(std::make_unique<BinaryOpNode>(
            '*', std::move(lhs), std::move(rhs)));
    }
    if (match(TokenType::DIVIDE)) {
        ASTPtr rhs = parseFactor();
        return parseTermPrime(std::make_unique<BinaryOpNode>(
            '/', std::move(lhs), std::move(rhs)));
    }
    return lhs;   // epsilon
}

// ---------------------------------------------------------------------------
// factor -> '(' expression ')' | NUMBER | IDENTIFIER
// (plus the documented phrase-level and error-production recoveries)
// ---------------------------------------------------------------------------

ASTPtr Parser::parseFactor() {
    while (true) {   // retry after phrase-level deletions
        const Token& t = cur();

        if (check(TokenType::NUMBER)) {
            Token n = advance();
            return std::make_unique<NumberNode>(n.numberValue);
        }

        if (check(TokenType::IDENTIFIER)) {
            Token id = advance();
            return std::make_unique<VariableNode>(id.lexeme);
        }

        if (check(TokenType::LPAREN)) {
            int openLine = t.line;
            advance();
            // EP1: empty parentheses "()".
            if (check(TokenType::RPAREN)) {
                advance();
                err_.syntaxError(
                    openLine,
                    "Empty parentheses '()'.",
                    "an expression between '(' and ')'",
                    RecoveryTechnique::ERROR_PRODUCTION,
                    "Used placeholder value 0 for the empty group.");
                return std::make_unique<NumberNode>(0);
            }
            ASTPtr inner = parseExpression();
            if (match(TokenType::RPAREN)) return inner;

            // Phrase-level recovery: missing closing parenthesis.
            err_.syntaxError(
                openLine,
                "Missing ')' for '(' opened at line " +
                    std::to_string(openLine) + "; reached '" + cur().lexeme +
                    "' (" + tokenTypeName(cur().type) + ").",
                "')'",
                RecoveryTechnique::PHRASE_LEVEL,
                "Inserted missing ')' (end of group assumed).");
            return inner;   // do not consume: NEWLINE/EOF still ends the line
        }

        // EP2: unary sign in operand position ("3 + + 4", "-5", "2 * -x").
        // The base grammar has no unary operators, so this pattern is handled
        // by a dedicated error production instead of failing.
        if (check(TokenType::PLUS) || check(TokenType::MINUS)) {
            Token op = advance();
            err_.syntaxError(
                op.line,
                "Unary sign '" + op.lexeme +
                    "' where an operand was required (misplaced/repeated operator).",
                "NUMBER, IDENTIFIER or '('",
                RecoveryTechnique::ERROR_PRODUCTION,
                std::string("Treated '") + op.lexeme +
                    "' as the sign of the following operand.");
            ASTPtr operand = parseFactor();
            if (op.type == TokenType::MINUS) {
                return std::make_unique<BinaryOpNode>(
                    '-', std::make_unique<NumberNode>(0), std::move(operand));
            }
            return operand;
        }

        // Phrase-level recovery: missing operand before NEWLINE/EOF/')'.
        // Insert a placeholder WITHOUT consuming the separator, so the
        // enclosing rules can finish normally.
        if (check(TokenType::NEWLINE) || check(TokenType::END_OF_FILE) ||
            check(TokenType::RPAREN)) {
            err_.syntaxError(
                t.line,
                "Unexpected " + std::string(tokenTypeName(t.type)) + " '" +
                    t.lexeme + "' where an operand was required.",
                "NUMBER, IDENTIFIER or '('",
                RecoveryTechnique::PHRASE_LEVEL,
                "Inserted default operand 0.");
            return std::make_unique<NumberNode>(0);
        }

        // Phrase-level recovery: unexpected token (e.g. '=') - delete it and
        // retry parsing the factor.
        err_.syntaxError(
            t.line,
            "Unexpected token '" + t.lexeme + "' (" +
                tokenTypeName(t.type) + ") in expression.",
            "NUMBER, IDENTIFIER or '('",
            RecoveryTechnique::PHRASE_LEVEL,
            "Deleted offending token and retried.");
        advance();
    }
}

} // namespace mini
