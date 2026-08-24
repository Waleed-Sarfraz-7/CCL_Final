#ifndef MINI_SYMBOL_TABLE_H
#define MINI_SYMBOL_TABLE_H

// ============================================================================
// Symbol table for variables.
//
// The lab language has no blocks, functions or nested scopes: every statement
// lives in one global scope, so a single flat map keyed by variable name is
// sufficient. Entries record the value and the line where the variable was
// first assigned (used by diagnostics and the table dump).
//
// Behaviour required by the lab spec:
//   * define(name, value, line)  -> assignment; overwrites on re-assignment
//   * lookup(name, out)          -> false when used before assignment,
//                                   which the AST reports as a clear error
// ============================================================================

#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>

namespace mini {

inline std::string formatNumber(double v) {
    std::ostringstream os;
    if (v == static_cast<long long>(v) &&
        v >= -9.0e15 && v <= 9.0e15) {
        os << static_cast<long long>(v);       // print whole numbers compactly
    } else {
        os << std::setprecision(12) << v;
    }
    return os.str();
}

class SymbolTable {
public:
    struct Entry {
        double value = 0.0;
        int lineDefined = 0;
    };

    void define(const std::string& name, double value, int line) {
        auto it = vars_.find(name);
        if (it != vars_.end()) {
            it->second.value = value;
        } else {
            vars_[name] = Entry{value, line};
        }
    }

    bool lookup(const std::string& name, double& out) const {
        auto it = vars_.find(name);
        if (it == vars_.end()) return false;
        out = it->second.value;
        return true;
    }

    bool contains(const std::string& name) const {
        return vars_.find(name) != vars_.end();
    }

    size_t size() const { return vars_.size(); }

    void dump(std::ostream& os) const {
        os << "================ SYMBOL TABLE ================\n";
        if (vars_.empty()) {
            os << "  (empty)\n";
        } else {
            os << "NAME              VALUE             DEFINED AT LINE\n";
            os << "------------------------------------------------\n";
            for (const auto& kv : vars_) {
                os << std::left << std::setw(18) << kv.first << " "
                   << std::setw(18) << formatNumber(kv.second.value) << " "
                   << kv.second.lineDefined << "\n";
            }
        }
        os << "==============================================\n";
    }

private:
    std::map<std::string, Entry> vars_;   // ordered => deterministic dumps
};

} // namespace mini

#endif // MINI_SYMBOL_TABLE_H
