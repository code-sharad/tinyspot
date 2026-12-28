#pragma once

#include <QString>

struct CalcResult {
    bool valid = false;
    bool isError = false;
    double value = 0.0;
    QString formatted;      // e.g. "42", "62.14 mi", "0xFF"
    QString expression;     // normalized display expression
    QString detail;         // e.g. "Result · 0x2A" or "Unit conversion"
    QString unitSuffix;     // optional unit label
};

class Calculator {
public:
    // Evaluates safe arithmetic, percentages, constants, math functions,
    // base conversions, and common unit conversions.
    // Returns valid=false when input is not clearly a math/conversion query
    // (unless force=true or query starts with '=').
    static CalcResult evaluate(const QString &rawQuery);
    static QString formatNumber(double value);
};
