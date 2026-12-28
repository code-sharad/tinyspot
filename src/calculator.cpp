#include "calculator.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr int kMaxInputLen = 256;
constexpr int kMaxDepth = 64;
constexpr double kPi = 3.14159265358979323846;
constexpr double kE = 2.71828182845904523536;
constexpr double kTau = 6.28318530717958647692;

struct EvalState {
    QString input;
    qsizetype pos = 0;
    int depth = 0;
    bool hasOperatorOrFunc = false;
    // Comma is a function-argument separator inside calls, so thousands grouping
    // with ',' is disabled there while top-level/unit input keeps allowing it.
    bool allowCommaGrouping = true;
    bool hasError = false;
    QString errorMsg;

    void skipWs() {
        while (pos < input.size() && input.at(pos).isSpace())
            ++pos;
    }

    QChar peek() const {
        return pos < input.size() ? input.at(pos) : QChar();
    }

    bool consume(QChar ch) {
        skipWs();
        if (pos < input.size() && input.at(pos) == ch) {
            ++pos;
            return true;
        }
        return false;
    }

    void fail(const QString &msg) {
        if (!hasError) {
            hasError = true;
            errorMsg = msg;
        }
    }
};

double parseExpr(EvalState &st);

bool isIdentStart(QChar c) {
    return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) ||
           (c >= QLatin1Char('A') && c <= QLatin1Char('Z')) ||
           c == QLatin1Char('_');
}

bool isIdentChar(QChar c) {
    return isIdentStart(c) || c.isDigit();
}

bool tryParseBaseLiteral(EvalState &st, double *out) {
    st.skipWs();
    if (st.pos + 2 >= st.input.size() || st.input.at(st.pos) != QLatin1Char('0'))
        return false;
    const QChar prefix = st.input.at(st.pos + 1).toLower();
    int base = 0;
    if (prefix == QLatin1Char('x'))
        base = 16;
    else if (prefix == QLatin1Char('b'))
        base = 2;
    else if (prefix == QLatin1Char('o'))
        base = 8;
    else
        return false;

    qsizetype p = st.pos + 2;
    QString digits;
    while (p < st.input.size()) {
        const QChar c = st.input.at(p);
        if (c == QLatin1Char('_')) {
            ++p;
            continue;
        }
        bool ok = false;
        const QChar cl = c.toLower();
        if (base == 16)
            ok = cl.isDigit() || (cl >= QLatin1Char('a') && cl <= QLatin1Char('f'));
        else if (base == 2)
            ok = (cl == QLatin1Char('0') || cl == QLatin1Char('1'));
        else if (base == 8)
            ok = (cl >= QLatin1Char('0') && cl <= QLatin1Char('7'));
        if (!ok)
            break;
        digits.append(cl);
        ++p;
    }
    if (digits.isEmpty())
        return false;
    bool ok = false;
    const qulonglong val = digits.toULongLong(&ok, base);
    if (!ok) {
        st.fail(QStringLiteral("Number out of range"));
        return true;
    }
    st.pos = p;
    st.hasOperatorOrFunc = true;
    *out = static_cast<double>(val);
    return true;
}

bool isValidGroupedInteger(QStringView raw) {
    if (raw.isEmpty())
        return false;
    QChar sep;
    bool hasSep = false;
    int groupLen = 0;
    for (QChar c : raw) {
        if (c.isDigit()) {
            ++groupLen;
            continue;
        }
        if (c != QLatin1Char(',') && c != QLatin1Char('_'))
            return false;
        if (!hasSep) {
            if (groupLen < 1 || groupLen > 3)
                return false;
            hasSep = true;
            sep = c;
        } else {
            if (c != sep || groupLen != 3)
                return false;
        }
        groupLen = 0;
    }
    return !hasSep || groupLen == 3;
}

double parseNumber(EvalState &st) {
    double baseVal = 0.0;
    if (tryParseBaseLiteral(st, &baseVal))
        return baseVal;

    st.skipWs();
    const qsizetype start = st.pos;
    QString num;
    bool hasDigit = false;
    bool hasDot = false;

    // Parse integer part first, accepting ',' or '_' ONLY as strict 3-digit
    // thousands separators using a single consistent separator character.
    // This keeps expressions like "1,23 + 1" rejected and "max(2,8,5)" working.
    // Inside function calls ',' is always an argument separator (e.g. max(1,234)).
    qsizetype p = st.pos;
    while (p < st.input.size() && st.input.at(p).isDigit())
        ++p;
    const qsizetype plainIntEnd = p;
    const bool sepIsComma = p < st.input.size() && st.input.at(p) == QLatin1Char(',');
    const bool sepIsUnderscore = p < st.input.size() && st.input.at(p) == QLatin1Char('_');
    if (p > st.pos && p < st.input.size() &&
        ((sepIsComma && st.allowCommaGrouping) || sepIsUnderscore)) {
        const QChar sep = st.input.at(p);
        qsizetype g = p;
        bool validGroups = (plainIntEnd - st.pos) >= 1 && (plainIntEnd - st.pos) <= 3;
        while (validGroups && g < st.input.size() && st.input.at(g) == sep) {
            ++g;
            qsizetype d = 0;
            while (g + d < st.input.size() && st.input.at(g + d).isDigit())
                ++d;
            if (d != 3) {
                validGroups = false;
                break;
            }
            g += d;
        }
        if (validGroups && g > p) {
            const QStringView rawInt = QStringView(st.input).mid(st.pos, g - st.pos);
            if (isValidGroupedInteger(rawInt)) {
                for (QChar ch : rawInt) {
                    if (ch.isDigit())
                        num.append(ch);
                }
                hasDigit = true;
                st.pos = g;
            }
        }
    }

    if (!hasDigit && plainIntEnd > st.pos) {
        num.append(QStringView(st.input).mid(st.pos, plainIntEnd - st.pos));
        hasDigit = true;
        st.pos = plainIntEnd;
    }

    if (st.pos < st.input.size() && st.input.at(st.pos) == QLatin1Char('.')) {
        hasDot = true;
        num.append(QLatin1Char('.'));
        ++st.pos;
        while (st.pos < st.input.size() && st.input.at(st.pos).isDigit()) {
            hasDigit = true;
            num.append(st.input.at(st.pos));
            ++st.pos;
        }
    }
    Q_UNUSED(hasDot);

    if (!hasDigit) {
        st.pos = start;
        st.fail(QStringLiteral("Expected number"));
        return 0.0;
    }

    // Optional scientific notation exponent (e.g. 1e5, 2.5e-3)
    if (st.pos < st.input.size() && (st.input.at(st.pos) == QLatin1Char('e') || st.input.at(st.pos) == QLatin1Char('E'))) {
        qsizetype p = st.pos + 1;
        QString expStr;
        if (p < st.input.size() && (st.input.at(p) == QLatin1Char('+') || st.input.at(p) == QLatin1Char('-'))) {
            expStr.append(st.input.at(p));
            ++p;
        }
        bool expDigits = false;
        while (p < st.input.size() && st.input.at(p).isDigit()) {
            expDigits = true;
            expStr.append(st.input.at(p));
            ++p;
        }
        if (expDigits) {
            num.append(QLatin1Char('e'));
            num.append(expStr);
            st.pos = p;
            st.hasOperatorOrFunc = true;
        }
    }

    bool ok = false;
    const double val = num.toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        st.fail(QStringLiteral("Number out of range"));
        return 0.0;
    }
    return val;
}

double callFunction(const QString &name, const QVector<double> &args, EvalState &st) {
    auto need1 = [&]() -> bool {
        if (args.size() != 1) {
            st.fail(QStringLiteral("%1 expects 1 argument").arg(name));
            return false;
        }
        return true;
    };

    st.hasOperatorOrFunc = true;

    if (name == QLatin1String("sqrt")) {
        if (!need1()) return 0.0;
        if (args[0] < 0.0) { st.fail(QStringLiteral("Square root of negative number")); return 0.0; }
        return std::sqrt(args[0]);
    }
    if (name == QLatin1String("cbrt")) { return need1() ? std::cbrt(args[0]) : 0.0; }
    if (name == QLatin1String("abs")) { return need1() ? std::fabs(args[0]) : 0.0; }
    if (name == QLatin1String("sin")) { return need1() ? std::sin(args[0]) : 0.0; }
    if (name == QLatin1String("cos")) { return need1() ? std::cos(args[0]) : 0.0; }
    if (name == QLatin1String("tan")) { return need1() ? std::tan(args[0]) : 0.0; }
    if (name == QLatin1String("asin")) {
        if (!need1()) return 0.0;
        if (args[0] < -1.0 || args[0] > 1.0) { st.fail(QStringLiteral("Domain error")); return 0.0; }
        return std::asin(args[0]);
    }
    if (name == QLatin1String("acos")) {
        if (!need1()) return 0.0;
        if (args[0] < -1.0 || args[0] > 1.0) { st.fail(QStringLiteral("Domain error")); return 0.0; }
        return std::acos(args[0]);
    }
    if (name == QLatin1String("atan")) { return need1() ? std::atan(args[0]) : 0.0; }
    if (name == QLatin1String("ln")) {
        if (!need1()) return 0.0;
        if (args[0] <= 0.0) { st.fail(QStringLiteral("Logarithm domain error")); return 0.0; }
        return std::log(args[0]);
    }
    if (name == QLatin1String("log") || name == QLatin1String("log10")) {
        if (!need1()) return 0.0;
        if (args[0] <= 0.0) { st.fail(QStringLiteral("Logarithm domain error")); return 0.0; }
        return std::log10(args[0]);
    }
    if (name == QLatin1String("log2")) {
        if (!need1()) return 0.0;
        if (args[0] <= 0.0) { st.fail(QStringLiteral("Logarithm domain error")); return 0.0; }
        return std::log2(args[0]);
    }
    if (name == QLatin1String("exp")) { return need1() ? std::exp(args[0]) : 0.0; }
    if (name == QLatin1String("floor")) { return need1() ? std::floor(args[0]) : 0.0; }
    if (name == QLatin1String("ceil")) { return need1() ? std::ceil(args[0]) : 0.0; }
    if (name == QLatin1String("round")) { return need1() ? std::round(args[0]) : 0.0; }
    if (name == QLatin1String("min")) {
        if (args.isEmpty()) { st.fail(QStringLiteral("min expects arguments")); return 0.0; }
        return *std::min_element(args.cbegin(), args.cend());
    }
    if (name == QLatin1String("max")) {
        if (args.isEmpty()) { st.fail(QStringLiteral("max expects arguments")); return 0.0; }
        return *std::max_element(args.cbegin(), args.cend());
    }
    st.fail(QStringLiteral("Unknown function '%1'").arg(name));
    return 0.0;
}

double parsePrimary(EvalState &st) {
    if (++st.depth > kMaxDepth) {
        st.fail(QStringLiteral("Expression too nested"));
        return 0.0;
    }
    st.skipWs();
    if (st.pos >= st.input.size()) {
        st.fail(QStringLiteral("Unexpected end of expression"));
        --st.depth;
        return 0.0;
    }

    double val = 0.0;
    const QChar c = st.input.at(st.pos);

    if (c == QLatin1Char('(')) {
        ++st.pos;
        val = parseExpr(st);
        if (!st.consume(QLatin1Char(')')))
            st.fail(QStringLiteral("Missing closing parenthesis"));
    } else if (isIdentStart(c)) {
        const qsizetype start = st.pos;
        while (st.pos < st.input.size() && isIdentChar(st.input.at(st.pos)))
            ++st.pos;
        const QString ident = st.input.mid(start, st.pos - start).toLower();
        st.skipWs();
        if (st.peek() == QLatin1Char('(')) {
            ++st.pos;
            QVector<double> args;
            st.skipWs();
            const bool previousCommaGrouping = st.allowCommaGrouping;
            st.allowCommaGrouping = false;
            if (st.peek() != QLatin1Char(')')) {
                while (true) {
                    args.push_back(parseExpr(st));
                    if (st.hasError)
                        break;
                    if (!st.consume(QLatin1Char(',')))
                        break;
                }
            }
            st.allowCommaGrouping = previousCommaGrouping;
            if (!st.consume(QLatin1Char(')')))
                st.fail(QStringLiteral("Missing closing parenthesis"));
            if (!st.hasError)
                val = callFunction(ident, args, st);
        } else if (ident == QLatin1String("pi")) {
            st.hasOperatorOrFunc = true;
            val = kPi;
        } else if (ident == QLatin1String("e")) {
            // Keep bare "e" from hijacking single-letter launcher searches (score 100000);
            // use "= e" or an expression like "2*e" or "e + 0".
            val = kE;
        } else if (ident == QLatin1String("tau")) {
            st.hasOperatorOrFunc = true;
            val = kTau;
        } else {
            st.fail(QStringLiteral("Unknown symbol '%1'").arg(ident));
        }
    } else {
        val = parseNumber(st);
    }

    --st.depth;
    return val;
}

double parseUnary(EvalState &st) {
    if (st.depth > kMaxDepth) {
        st.fail(QStringLiteral("Expression too nested"));
        return 0.0;
    }
    st.skipWs();
    if (st.pos < st.input.size()) {
        const QChar c = st.input.at(st.pos);
        if (c == QLatin1Char('+')) {
            ++st.pos;
            st.hasOperatorOrFunc = true;
            return parseUnary(st);
        }
        if (c == QLatin1Char('-')) {
            ++st.pos;
            st.hasOperatorOrFunc = true;
            return -parseUnary(st);
        }
    }
    return parsePrimary(st);
}

double parsePostfix(EvalState &st, bool *wasPercent = nullptr) {
    if (wasPercent)
        *wasPercent = false;
    double val = parseUnary(st);
    st.skipWs();
    // Trailing '%' ONLY acts as percentage when not followed by another operand
    // (Wait: if followed by digit/ident/( it's binary modulo; else percentage!)
    if (st.pos < st.input.size() && st.input.at(st.pos) == QLatin1Char('%')) {
        qsizetype look = st.pos + 1;
        while (look < st.input.size() && st.input.at(look).isSpace())
            ++look;
        const bool nextIsExprStart =
            look < st.input.size() &&
            (st.input.at(look).isDigit() || st.input.at(look) == QLatin1Char('.') ||
             st.input.at(look) == QLatin1Char('(') || isIdentStart(st.input.at(look)));
        if (!nextIsExprStart) {
            ++st.pos;
            st.hasOperatorOrFunc = true;
            if (wasPercent)
                *wasPercent = true;
            return val;
        }
    }
    return val;
}

double parsePower(EvalState &st, bool *wasPercent = nullptr) {
    double base = parsePostfix(st, wasPercent);
    st.skipWs();
    if (st.pos < st.input.size()) {
        bool isPow = false;
        if (st.input.at(st.pos) == QLatin1Char('^')) {
            ++st.pos;
            isPow = true;
        } else if (st.pos + 1 < st.input.size() &&
                   st.input.at(st.pos) == QLatin1Char('*') &&
                   st.input.at(st.pos + 1) == QLatin1Char('*')) {
            st.pos += 2;
            isPow = true;
        }
        if (isPow) {
            st.hasOperatorOrFunc = true;
            if (wasPercent && *wasPercent) {
                base *= 0.01;
                *wasPercent = false;
            }
            const double exp = parsePower(st);
            if (std::fabs(exp) > 10000.0) {
                st.fail(QStringLiteral("Exponent too large"));
                return 0.0;
            }
            const double res = std::pow(base, exp);
            if (!std::isfinite(res)) {
                st.fail(QStringLiteral("Result out of range"));
                return 0.0;
            }
            return res;
        }
    }
    return base;
}

double parseTerm(EvalState &st, bool *wasPercent = nullptr) {
    bool leftPct = false;
    double left = parsePower(st, &leftPct);
    if (wasPercent)
        *wasPercent = leftPct;

    while (!st.hasError) {
        st.skipWs();
        if (st.pos >= st.input.size())
            break;
        const QChar c = st.input.at(st.pos);
        if (c == QLatin1Char('*') || c == QLatin1Char('/') || c == QLatin1Char('%')) {
            if (c == QLatin1Char('*') && st.pos + 1 < st.input.size() && st.input.at(st.pos + 1) == QLatin1Char('*'))
                break;
            ++st.pos;
            st.hasOperatorOrFunc = true;
            if (leftPct) {
                left *= 0.01;
                leftPct = false;
            }
            bool rightPct = false;
            double right = parsePower(st, &rightPct);
            if (rightPct)
                right *= 0.01;
            if (c == QLatin1Char('*')) {
                left *= right;
            } else if (c == QLatin1Char('/')) {
                if (right == 0.0) {
                    st.fail(QStringLiteral("Division by zero"));
                    return 0.0;
                }
                left /= right;
            } else {
                if (right == 0.0) {
                    st.fail(QStringLiteral("Division by zero"));
                    return 0.0;
                }
                left = std::fmod(left, right);
            }
            if (wasPercent)
                *wasPercent = false;
        } else if (c == QLatin1Char('(')) {
            // Implicit multiplication: e.g. 2(3+4) or (1+2)(3+4)
            st.hasOperatorOrFunc = true;
            if (leftPct) {
                left *= 0.01;
                leftPct = false;
            }
            bool rightPct = false;
            double right = parsePower(st, &rightPct);
            if (rightPct)
                right *= 0.01;
            left *= right;
            if (wasPercent)
                *wasPercent = false;
        } else {
            break;
        }
    }
    return left;
}

double parseExpr(EvalState &st) {
    bool leftPct = false;
    double left = parseTerm(st, &leftPct);
    if (leftPct)
        left *= 0.01;

    while (!st.hasError) {
        st.skipWs();
        if (st.pos >= st.input.size())
            break;
        const QChar c = st.input.at(st.pos);
        if (c == QLatin1Char('+') || c == QLatin1Char('-')) {
            ++st.pos;
            st.hasOperatorOrFunc = true;
            bool rightPct = false;
            const double right = parseTerm(st, &rightPct);
            if (rightPct) {
                // "100 + 10%" -> 110, "100 - 10%" -> 90
                const double delta = left * (right * 0.01);
                left = (c == QLatin1Char('+')) ? (left + delta) : (left - delta);
            } else {
                left = (c == QLatin1Char('+')) ? (left + right) : (left - right);
            }
        } else {
            break;
        }
    }
    return left;
}

QString normalizeExpr(const QString &raw) {
    QString s = raw.trimmed();
    s.replace(QChar(0x00D7), QLatin1Char('*')); // ×
    s.replace(QChar(0x00F7), QLatin1Char('/')); // ÷
    s.replace(QChar(0x2212), QLatin1Char('-')); // −
    return s;
}

struct UnitDef {
    const char *name;
    const char *display;
    const char *group;
    double toBase;
};

constexpr UnitDef kUnits[] = {
    // Length (base: meter)
    {"mm", "mm", "length", 0.001},
    {"cm", "cm", "length", 0.01},
    {"m", "m", "length", 1.0},
    {"meter", "m", "length", 1.0},
    {"meters", "m", "length", 1.0},
    {"km", "km", "length", 1000.0},
    {"in", "in", "length", 0.0254},
    {"inch", "in", "length", 0.0254},
    {"inches", "in", "length", 0.0254},
    {"ft", "ft", "length", 0.3048},
    {"foot", "ft", "length", 0.3048},
    {"feet", "ft", "length", 0.3048},
    {"yd", "yd", "length", 0.9144},
    {"yard", "yd", "length", 0.9144},
    {"yards", "yd", "length", 0.9144},
    {"mi", "mi", "length", 1609.344},
    {"mile", "mi", "length", 1609.344},
    {"miles", "mi", "length", 1609.344},
    // Mass (base: gram)
    {"mg", "mg", "mass", 0.001},
    {"g", "g", "mass", 1.0},
    {"gram", "g", "mass", 1.0},
    {"grams", "g", "mass", 1.0},
    {"kg", "kg", "mass", 1000.0},
    {"oz", "oz", "mass", 28.349523125},
    {"lb", "lb", "mass", 453.59237},
    {"lbs", "lb", "mass", 453.59237},
    // Data (base: byte)
    {"b", "B", "data", 1.0},
    {"byte", "B", "data", 1.0},
    {"bytes", "B", "data", 1.0},
    {"kb", "KB", "data", 1000.0},
    {"mb", "MB", "data", 1000.0 * 1000.0},
    {"gb", "GB", "data", 1000.0 * 1000.0 * 1000.0},
    {"tb", "TB", "data", 1000.0 * 1000.0 * 1000.0 * 1000.0},
    {"kib", "KiB", "data", 1024.0},
    {"mib", "MiB", "data", 1024.0 * 1024.0},
    {"gib", "GiB", "data", 1024.0 * 1024.0 * 1024.0},
    {"tib", "TiB", "data", 1024.0 * 1024.0 * 1024.0 * 1024.0},
    // Time (base: second)
    {"ms", "ms", "time", 0.001},
    {"s", "s", "time", 1.0},
    {"sec", "s", "time", 1.0},
    {"secs", "s", "time", 1.0},
    {"min", "min", "time", 60.0},
    {"mins", "min", "time", 60.0},
    {"h", "h", "time", 3600.0},
    {"hr", "h", "time", 3600.0},
    {"hrs", "h", "time", 3600.0},
    {"hour", "h", "time", 3600.0},
    {"hours", "h", "time", 3600.0},
    {"d", "d", "time", 86400.0},
    {"day", "d", "time", 86400.0},
    {"days", "d", "time", 86400.0},
};

const UnitDef *findUnit(const QString &u) {
    const QString lower = u.toLower();
    for (const UnitDef &def : kUnits) {
        if (lower == QLatin1String(def.name))
            return &def;
    }
    return nullptr;
}

bool tryTempConvert(double value, const QString &from, const QString &to, double *out, QString *labelOut) {
    auto norm = [](const QString &s) -> QChar {
        const QString l = s.toLower();
        if (l == QLatin1String("c") || l == QLatin1String("celsius")) return QLatin1Char('c');
        if (l == QLatin1String("f") || l == QLatin1String("fahrenheit")) return QLatin1Char('f');
        if (l == QLatin1String("k") || l == QLatin1String("kelvin")) return QLatin1Char('k');
        return QChar();
    };
    const QChar fc = norm(from);
    const QChar tc = norm(to);
    if (fc.isNull() || tc.isNull())
        return false;

    double celsius = value;
    if (fc == QLatin1Char('f'))
        celsius = (value - 32.0) * 5.0 / 9.0;
    else if (fc == QLatin1Char('k'))
        celsius = value - 273.15;

    if (tc == QLatin1Char('c')) {
        *out = celsius;
        *labelOut = QStringLiteral("°C");
    } else if (tc == QLatin1Char('f')) {
        *out = celsius * 9.0 / 5.0 + 32.0;
        *labelOut = QStringLiteral("°F");
    } else {
        *out = celsius + 273.15;
        *labelOut = QStringLiteral("K");
    }
    return true;
}

CalcResult evaluatePlainExpr(const QString &expr, bool forced) {
    CalcResult res;
    EvalState st;
    st.input = expr;
    const double val = parseExpr(st);
    st.skipWs();
    if (st.pos < st.input.size())
        st.fail(QStringLiteral("Unexpected token"));

    if (st.hasError) {
        if (forced) {
            res.valid = true;
            res.isError = true;
            res.expression = expr;
            res.formatted = st.errorMsg;
            res.detail = QStringLiteral("Expression error");
        }
        return res;
    }

    if (!std::isfinite(val)) {
        if (forced) {
            res.valid = true;
            res.isError = true;
            res.expression = expr;
            res.formatted = QStringLiteral("Result out of range");
            res.detail = QStringLiteral("Overflow");
        }
        return res;
    }

    if (!forced && !st.hasOperatorOrFunc)
        return res;

    res.valid = true;
    res.value = val;
    res.expression = expr;
    res.formatted = Calculator::formatNumber(val);

    // Helpful integer base hint in detail when small exact integer.
    const double rounded = std::round(val);
    if (std::fabs(val - rounded) < 1e-12 && std::fabs(rounded) < 1e12) {
        const qlonglong iv = static_cast<qlonglong>(rounded);
        if (iv >= 0 && expr.contains(QLatin1String("0x"), Qt::CaseInsensitive)) {
            res.detail = QStringLiteral("Hex to decimal · %1").arg(expr);
        } else if (iv >= 16 && iv <= 0xFFFFFF) {
            res.detail = QStringLiteral("0x%1 · %2").arg(QString::number(iv, 16).toUpper(), expr);
        } else {
            res.detail = QStringLiteral("Calculator · %1").arg(expr);
        }
    } else {
        res.detail = QStringLiteral("Calculator · %1").arg(expr);
    }
    return res;
}

} // namespace

QString Calculator::formatNumber(double value) {
    if (!std::isfinite(value))
        return QStringLiteral("NaN");
    if (std::fabs(value) < 1e-12)
        return QStringLiteral("0");

    const double rounded = std::round(value);
    if (std::fabs(value - rounded) < 1e-10 && std::fabs(rounded) < 1e15) {
        return QString::number(static_cast<qlonglong>(rounded));
    }

    QString s = QString::number(value, 'g', 12);
    if (s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e')) && !s.contains(QLatin1Char('E'))) {
        while (s.endsWith(QLatin1Char('0')))
            s.chop(1);
        if (s.endsWith(QLatin1Char('.')))
            s.chop(1);
    }
    return s;
}

CalcResult Calculator::evaluate(const QString &rawQuery) {
    CalcResult empty;
    QString q = rawQuery.trimmed();
    if (q.isEmpty() || q.size() > kMaxInputLen)
        return empty;

    bool forced = false;
    if (q.startsWith(QLatin1Char('='))) {
        forced = true;
        q = q.mid(1).trimmed();
        if (q.isEmpty())
            return empty;
    }

    q = normalizeExpr(q);

    // 1. "<expr>% of <expr>" (e.g. "15% of 240")
    static const QRegularExpression kPctOfRe(QStringLiteral(R"(^(.+?)\s*%\s+of\s+(.+)$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kPctOfRe.match(q); m.hasMatch()) {
        const CalcResult left = evaluatePlainExpr(m.captured(1).trimmed(), true);
        const CalcResult right = evaluatePlainExpr(m.captured(2).trimmed(), true);
        if (left.valid && !left.isError && right.valid && !right.isError) {
            const double val = (left.value * 0.01) * right.value;
            if (std::isfinite(val)) {
                CalcResult res;
                res.valid = true;
                res.value = val;
                res.expression = q;
                res.formatted = formatNumber(val);
                res.detail = QStringLiteral("Percentage · %1").arg(q);
                return res;
            }
        }
    }

    // 2. Base conversion: "<expr> to|in hex|bin|oct|dec"
    static const QRegularExpression kBaseRe(QStringLiteral(R"(^(.+?)\s+(?:to|in)\s+(hex|bin|oct|dec)$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kBaseRe.match(q); m.hasMatch()) {
        const CalcResult lhs = evaluatePlainExpr(m.captured(1).trimmed(), true);
        if (lhs.valid && !lhs.isError && std::fabs(lhs.value) < 9e15) {
            const qlonglong iv = static_cast<qlonglong>(std::llround(lhs.value));
            const QString target = m.captured(2).toLower();
            CalcResult res;
            res.valid = true;
            res.value = static_cast<double>(iv);
            res.expression = q;
            if (target == QLatin1String("hex")) {
                res.formatted = iv < 0
                    ? QStringLiteral("-0x%1").arg(QString::number(-iv, 16).toUpper())
                    : QStringLiteral("0x%1").arg(QString::number(iv, 16).toUpper());
                res.detail = QStringLiteral("Decimal to hex · %1").arg(lhs.formatted);
            } else if (target == QLatin1String("bin")) {
                res.formatted = iv < 0
                    ? QStringLiteral("-0b%1").arg(QString::number(-iv, 2))
                    : QStringLiteral("0b%1").arg(QString::number(iv, 2));
                res.detail = QStringLiteral("To binary · %1").arg(lhs.formatted);
            } else if (target == QLatin1String("oct")) {
                res.formatted = iv < 0
                    ? QStringLiteral("-0o%1").arg(QString::number(-iv, 8))
                    : QStringLiteral("0o%1").arg(QString::number(iv, 8));
                res.detail = QStringLiteral("To octal · %1").arg(lhs.formatted);
            } else {
                res.formatted = QString::number(iv);
                res.detail = QStringLiteral("To decimal · %1").arg(m.captured(1).trimmed());
            }
            return res;
        }
    }

    // 3. Unit / temperature conversion: "<number> <unit> to|in <unit>"
    static const QRegularExpression kUnitRe(
        QStringLiteral(R"(^([-+]?(?:\d+(?:[.,_]\d+)*|\.\d+)(?:[eE][-+]?\d+)?)\s*°?([A-Za-z]+)\s+(?:to|in)\s+°?([A-Za-z]+)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kUnitRe.match(q); m.hasMatch()) {
        QString numStr = m.captured(1);
        QStringView unsignedNum(numStr);
        if (unsignedNum.startsWith(QLatin1Char('+')) || unsignedNum.startsWith(QLatin1Char('-')))
            unsignedNum = unsignedNum.mid(1);
        const qsizetype dotPos = unsignedNum.indexOf(QLatin1Char('.'));
        const qsizetype expPos = unsignedNum.indexOf(QLatin1Char('e'), 0, Qt::CaseInsensitive);
        qsizetype intEnd = unsignedNum.size();
        if (dotPos >= 0)
            intEnd = std::min(intEnd, dotPos);
        if (expPos >= 0)
            intEnd = std::min(intEnd, expPos);
        const QStringView intPart = unsignedNum.left(intEnd);
        const QStringView fracAndExp = unsignedNum.mid(intEnd);
        const bool validInt = intPart.isEmpty() || isValidGroupedInteger(intPart);
        const bool badFracSep = fracAndExp.contains(QLatin1Char(',')) || fracAndExp.contains(QLatin1Char('_'));
        if (validInt && !badFracSep) {
            numStr.remove(QLatin1Char(','));
            numStr.remove(QLatin1Char('_'));
            bool ok = false;
            const double amount = numStr.toDouble(&ok);
            if (ok && std::isfinite(amount)) {
                const QString fromU = m.captured(2);
                const QString toU = m.captured(3);
                double converted = 0.0;
                QString label;
                if (tryTempConvert(amount, fromU, toU, &converted, &label)) {
                    CalcResult res;
                    res.valid = true;
                    res.value = converted;
                    res.unitSuffix = label;
                    res.expression = q;
                    res.formatted = QStringLiteral("%1 %2").arg(formatNumber(converted), label);
                    res.detail = QStringLiteral("Temperature · %1").arg(q);
                    return res;
                }
                const UnitDef *uf = findUnit(fromU);
                const UnitDef *ut = findUnit(toU);
                if (uf && ut && qstrcmp(uf->group, ut->group) == 0) {
                    converted = (amount * uf->toBase) / ut->toBase;
                    if (std::isfinite(converted)) {
                        CalcResult res;
                        res.valid = true;
                        res.value = converted;
                        res.unitSuffix = QString::fromLatin1(ut->display);
                        res.expression = q;
                        res.formatted = QStringLiteral("%1 %2").arg(formatNumber(converted), res.unitSuffix);
                        res.detail = QStringLiteral("Unit conversion · %1").arg(q);
                        return res;
                    }
                }
            }
        }
    }

    // 4. Plain math expression (requires at least one operator/function unless prefixed with '=').
    return evaluatePlainExpr(q, forced);
}
