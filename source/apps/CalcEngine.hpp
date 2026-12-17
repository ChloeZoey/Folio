#pragma once
// Expression evaluator for the calculator (recursive descent).
//
// Grammar (loosest to tightest):
//   expr    := term (('+' | '−') term)*
//   term    := unary (('×' | '÷') unary | <implicit ×> unary)*
//   unary   := ('−' | '+') unary | power
//   power   := postfix ('^' unary)?           right-associative, so −2^2 = −4
//   postfix := primary '%'*
//   primary := number | π | e | Ans | '(' expr ')'? | func '(' expr ')'? | '√' unary
// func is sin cos tan asin acos atan ln log sqrt. Both ASCII (- * /) and
// Unicode (− × ÷) operators are accepted.
// Missing closing parentheses at the end are allowed ("sin(30" works).

#include <string>

namespace calc {

struct Result {
    bool ok = false;
    double value = 0;
    std::string error;   // "Syntax error", "Divide by zero", ...
};

Result evaluate(const std::string& expr, double ans, bool degrees);

// Readable number: up to 12 significant digits, no trailing zeros,
// scientific notation for very large/small values.
std::string format(double v);

} // namespace calc
