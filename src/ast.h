#ifndef MINI_AST_H
#define MINI_AST_H

// ============================================================================
// Abstract Syntax Tree for the expression language.
//
// Node kinds:
//   NumberNode    numeric literal (integer or floating point)
//   VariableNode  reference to a variable in the symbol table
//   BinaryOpNode  +  -  *  /   (children encode precedence correctly)
//   AssignNode    IDENT = expr
//
// Each node knows how to print itself (readable indented form for tests and
// debugging) and how to evaluate itself against the symbol table.
//
// Precedence is captured structurally: for "3 + 4 * 2" the parser builds
//
//   BinaryOp: +
//     Number: 3
//     BinaryOp: *
//       Number: 4
//       Number: 2
//
// i.e. 3 + (4 * 2), because '*' binds inside the deeper term.
//
// Unary minus (an error production) is represented by reusing BinaryOpNode:
// "-x" becomes BinaryOp('-', Number(0), x). No extra node kind needed.
//
// Evaluation errors are signalled by throwing EvalError; the driver reports
// them through the ErrorHandler and continues with later statements.
// ============================================================================

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#include "symbol_table.h"

namespace mini {

struct EvalError : std::runtime_error {
    explicit EvalError(const std::string& msg) : std::runtime_error(msg) {}
};

class ASTNode {
public:
    virtual ~ASTNode() = default;
    virtual void print(std::ostream& os, int indent) const = 0;
    virtual double evaluate(SymbolTable& symtab) const = 0;
};

using ASTPtr = std::unique_ptr<ASTNode>;

class NumberNode : public ASTNode {
public:
    explicit NumberNode(double v) : value_(v) {}
    void print(std::ostream& os, int indent) const override {
        os << std::string(indent, ' ') << "Number: " << formatNumber(value_) << "\n";
    }
    double evaluate(SymbolTable&) const override { return value_; }
private:
    double value_;
};

class VariableNode : public ASTNode {
public:
    explicit VariableNode(std::string name) : name_(std::move(name)) {}
    void print(std::ostream& os, int indent) const override {
        os << std::string(indent, ' ') << "Variable: " << name_ << "\n";
    }
    double evaluate(SymbolTable& symtab) const override {
        double v = 0.0;
        if (!symtab.lookup(name_, v)) {
            throw EvalError("Undefined variable '" + name_ +
                            "' (used before assignment).");
        }
        return v;
    }
private:
    std::string name_;
};

class BinaryOpNode : public ASTNode {
public:
    BinaryOpNode(char op, ASTPtr lhs, ASTPtr rhs)
        : op_(op), lhs_(std::move(lhs)), rhs_(std::move(rhs)) {}
    void print(std::ostream& os, int indent) const override {
        os << std::string(indent, ' ') << "BinaryOp: " << op_ << "\n";
        lhs_->print(os, indent + 2);
        rhs_->print(os, indent + 2);
    }
    double evaluate(SymbolTable& symtab) const override {
        double l = lhs_->evaluate(symtab);
        double r = rhs_->evaluate(symtab);
        switch (op_) {
            case '+': return l + r;
            case '-': return l - r;
            case '*': return l * r;
            case '/':
                if (r == 0.0) throw EvalError("Division by zero.");
                return l / r;
        }
        throw EvalError("Unknown operator.");
    }
private:
    char op_;
    ASTPtr lhs_;
    ASTPtr rhs_;
};

class AssignNode : public ASTNode {
public:
    AssignNode(std::string name, ASTPtr value, int line)
        : name_(std::move(name)), value_(std::move(value)), line_(line) {}
    const std::string& name() const { return name_; }
    void print(std::ostream& os, int indent) const override {
        os << std::string(indent, ' ') << "Assign: " << name_ << "\n";
        value_->print(os, indent + 2);
    }
    double evaluate(SymbolTable& symtab) const override {
        double v = value_->evaluate(symtab);
        symtab.define(name_, v, line_);   // re-assignment simply overwrites
        return v;
    }
private:
    std::string name_;
    ASTPtr value_;
    int line_;
};

} // namespace mini

#endif // MINI_AST_H
