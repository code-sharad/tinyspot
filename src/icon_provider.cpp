#include "icon_provider.h"

// Some dimensional icon silhouettes (gear, branch, window, terminal, apps,
// bookmark, face, search) are derived from Phosphor Icons under the MIT
// License. See docs/THIRD-PARTY-NOTICES.md.

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QQmlEngine>
#include <QStringList>
#include <QTransform>
#include <cmath>

namespace {

constexpr qreal kPi = 3.14159265358979323846;

class PathReader {
public:
    explicit PathReader(const QString &data) : m_data(data) {}

    void skipSeparators()
    {
        while (m_index < m_data.size()) {
            const QChar ch = m_data.at(m_index);
            if (ch.isSpace() || ch == QLatin1Char(','))
                ++m_index;
            else
                break;
        }
    }

    bool atEnd()
    {
        skipSeparators();
        return m_index >= m_data.size();
    }

    bool nextIsCommand()
    {
        skipSeparators();
        if (m_index >= m_data.size())
            return false;
        const QChar ch = m_data.at(m_index);
        return (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) ||
               (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'));
    }

    QChar takeCommand()
    {
        skipSeparators();
        return m_index < m_data.size() ? m_data.at(m_index++) : QChar();
    }

    bool readNumber(qreal *out)
    {
        skipSeparators();
        if (m_index >= m_data.size())
            return false;
        const int start = m_index;
        if (m_data.at(m_index) == QLatin1Char('+') || m_data.at(m_index) == QLatin1Char('-'))
            ++m_index;
        bool haveDigits = false;
        while (m_index < m_data.size() && m_data.at(m_index).isDigit()) {
            ++m_index;
            haveDigits = true;
        }
        if (m_index < m_data.size() && m_data.at(m_index) == QLatin1Char('.')) {
            ++m_index;
            while (m_index < m_data.size() && m_data.at(m_index).isDigit()) {
                ++m_index;
                haveDigits = true;
            }
        }
        if (!haveDigits) {
            m_index = start;
            return false;
        }
        if (m_index < m_data.size() &&
            (m_data.at(m_index) == QLatin1Char('e') || m_data.at(m_index) == QLatin1Char('E'))) {
            const int exponentStart = m_index;
            ++m_index;
            if (m_index < m_data.size() &&
                (m_data.at(m_index) == QLatin1Char('+') || m_data.at(m_index) == QLatin1Char('-')))
                ++m_index;
            bool haveExponentDigits = false;
            while (m_index < m_data.size() && m_data.at(m_index).isDigit()) {
                ++m_index;
                haveExponentDigits = true;
            }
            if (!haveExponentDigits)
                m_index = exponentStart;
        }
        bool ok = false;
        const qreal value = m_data.mid(start, m_index - start).toDouble(&ok);
        if (!ok) {
            m_index = start;
            return false;
        }
        *out = value;
        return true;
    }

    bool readFlag(bool *out)
    {
        skipSeparators();
        if (m_index >= m_data.size())
            return false;
        const QChar ch = m_data.at(m_index);
        if (ch != QLatin1Char('0') && ch != QLatin1Char('1'))
            return false;
        *out = ch == QLatin1Char('1');
        ++m_index;
        return true;
    }

private:
    const QString &m_data;
    int m_index = 0;
};

void appendArc(QPainterPath &path, const QPointF &from, qreal rx, qreal ry,
               qreal xRotationDeg, bool largeArc, bool sweep, const QPointF &to)
{
    rx = std::abs(rx);
    ry = std::abs(ry);
    if (rx <= 0.0 || ry <= 0.0) {
        path.lineTo(to);
        return;
    }
    if (qFuzzyCompare(from.x(), to.x()) && qFuzzyCompare(from.y(), to.y()))
        return;

    const qreal phi = xRotationDeg * kPi / 180.0;
    const qreal cosPhi = std::cos(phi);
    const qreal sinPhi = std::sin(phi);
    const qreal dx = (from.x() - to.x()) / 2.0;
    const qreal dy = (from.y() - to.y()) / 2.0;
    const qreal x1p = cosPhi * dx + sinPhi * dy;
    const qreal y1p = -sinPhi * dx + cosPhi * dy;

    qreal rxSq = rx * rx;
    qreal rySq = ry * ry;
    const qreal x1pSq = x1p * x1p;
    const qreal y1pSq = y1p * y1p;
    const qreal lambda = x1pSq / rxSq + y1pSq / rySq;
    if (lambda > 1.0) {
        const qreal scale = std::sqrt(lambda);
        rx *= scale;
        ry *= scale;
        rxSq = rx * rx;
        rySq = ry * ry;
    }

    const qreal numerator = rxSq * rySq - rxSq * y1pSq - rySq * x1pSq;
    const qreal denominator = rxSq * y1pSq + rySq * x1pSq;
    const qreal sign = (largeArc != sweep) ? 1.0 : -1.0;
    const qreal coefficient = denominator > 0.0
            ? sign * std::sqrt(std::max<qreal>(0.0, numerator / denominator))
            : 0.0;
    const qreal cxp = coefficient * (rx * y1p / ry);
    const qreal cyp = coefficient * (-ry * x1p / rx);
    const qreal cx = cosPhi * cxp - sinPhi * cyp + (from.x() + to.x()) / 2.0;
    const qreal cy = sinPhi * cxp + cosPhi * cyp + (from.y() + to.y()) / 2.0;

    const qreal theta1 = std::atan2((y1p - cyp) / ry, (x1p - cxp) / rx);
    const qreal ux = (x1p - cxp) / rx;
    const qreal uy = (y1p - cyp) / ry;
    const qreal vx = (-x1p - cxp) / rx;
    const qreal vy = (-y1p - cyp) / ry;
    qreal delta = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    if (!sweep && delta > 0.0)
        delta -= 2.0 * kPi;
    if (sweep && delta < 0.0)
        delta += 2.0 * kPi;

    const int segments = std::max(1, static_cast<int>(std::ceil(std::abs(delta) / (kPi / 2.0))));
    const qreal step = delta / segments;
    const qreal handle = 4.0 / 3.0 * std::tan(step / 4.0);

    auto pointAt = [&](qreal t) {
        const qreal cosT = std::cos(t);
        const qreal sinT = std::sin(t);
        return QPointF(cx + cosPhi * rx * cosT - sinPhi * ry * sinT,
                       cy + sinPhi * rx * cosT + cosPhi * ry * sinT);
    };
    auto derivativeAt = [&](qreal t) {
        const qreal cosT = std::cos(t);
        const qreal sinT = std::sin(t);
        return QPointF(-cosPhi * rx * sinT - sinPhi * ry * cosT,
                       -sinPhi * rx * sinT + cosPhi * ry * cosT);
    };

    for (int segment = 0; segment < segments; ++segment) {
        const qreal t1 = theta1 + segment * step;
        const qreal t2 = t1 + step;
        const QPointF p1 = pointAt(t1);
        const QPointF p2 = pointAt(t2);
        const QPointF c1 = p1 + handle * derivativeAt(t1);
        const QPointF c2 = p2 - handle * derivativeAt(t2);
        path.cubicTo(c1, c2, p2);
    }
}

QPainterPath parseSvgPath(const QString &data)
{
    QPainterPath path;
    PathReader reader(data);
    QChar command;
    QPointF current(0, 0);
    QPointF subpathStart(0, 0);
    QPointF lastCubicControl(0, 0);
    bool hasCubicControl = false;

    while (!reader.atEnd()) {
        if (reader.nextIsCommand()) {
            command = reader.takeCommand();
            if (command == QLatin1Char('Z') || command == QLatin1Char('z')) {
                path.closeSubpath();
                current = subpathStart;
                hasCubicControl = false;
                command = QChar();
                continue;
            }
        }
        if (command.isNull())
            break;

        const bool relative = command.isLower();
        const QChar upper = command.toUpper();
        const QPointF offset = relative ? current : QPointF(0, 0);

        if (upper == QLatin1Char('M')) {
            qreal x = 0, y = 0;
            if (!reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            current = offset + QPointF(x, y);
            path.moveTo(current);
            subpathStart = current;
            hasCubicControl = false;
            command = relative ? QLatin1Char('l') : QLatin1Char('L');
        } else if (upper == QLatin1Char('L')) {
            qreal x = 0, y = 0;
            if (!reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            current = offset + QPointF(x, y);
            path.lineTo(current);
            hasCubicControl = false;
        } else if (upper == QLatin1Char('H')) {
            qreal x = 0;
            if (!reader.readNumber(&x))
                break;
            current.setX(relative ? current.x() + x : x);
            path.lineTo(current);
            hasCubicControl = false;
        } else if (upper == QLatin1Char('V')) {
            qreal y = 0;
            if (!reader.readNumber(&y))
                break;
            current.setY(relative ? current.y() + y : y);
            path.lineTo(current);
            hasCubicControl = false;
        } else if (upper == QLatin1Char('C')) {
            qreal x1 = 0, y1 = 0, x2 = 0, y2 = 0, x = 0, y = 0;
            if (!reader.readNumber(&x1) || !reader.readNumber(&y1) ||
                !reader.readNumber(&x2) || !reader.readNumber(&y2) ||
                !reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            const QPointF c1 = offset + QPointF(x1, y1);
            const QPointF c2 = offset + QPointF(x2, y2);
            current = offset + QPointF(x, y);
            path.cubicTo(c1, c2, current);
            lastCubicControl = c2;
            hasCubicControl = true;
        } else if (upper == QLatin1Char('S')) {
            qreal x2 = 0, y2 = 0, x = 0, y = 0;
            if (!reader.readNumber(&x2) || !reader.readNumber(&y2) ||
                !reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            const QPointF c1 = hasCubicControl ? 2.0 * current - lastCubicControl : current;
            const QPointF c2 = offset + QPointF(x2, y2);
            current = offset + QPointF(x, y);
            path.cubicTo(c1, c2, current);
            lastCubicControl = c2;
            hasCubicControl = true;
        } else if (upper == QLatin1Char('Q')) {
            qreal x1 = 0, y1 = 0, x = 0, y = 0;
            if (!reader.readNumber(&x1) || !reader.readNumber(&y1) ||
                !reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            const QPointF c1 = offset + QPointF(x1, y1);
            current = offset + QPointF(x, y);
            path.quadTo(c1, current);
            hasCubicControl = false;
        } else if (upper == QLatin1Char('A')) {
            qreal rx = 0, ry = 0, rotation = 0, x = 0, y = 0;
            bool largeArc = false;
            bool sweep = false;
            if (!reader.readNumber(&rx) || !reader.readNumber(&ry) ||
                !reader.readNumber(&rotation) || !reader.readFlag(&largeArc) ||
                !reader.readFlag(&sweep) || !reader.readNumber(&x) || !reader.readNumber(&y))
                break;
            const QPointF to = offset + QPointF(x, y);
            appendArc(path, current, rx, ry, rotation, largeArc, sweep, to);
            current = to;
            hasCubicControl = false;
        } else {
            break;
        }
    }
    return path;
}

const QHash<QString, QString> &pathData()
{
    static const QHash<QString, QString> data = {
        {QStringLiteral("search"), QStringLiteral("M18 11a7 7 0 1 1-14 0 7 7 0 0 1 14 0ZM16.1 16.1 21 21")},
        {QStringLiteral("chevron-left"), QStringLiteral("M15 5 8 12l7 7")},
        {QStringLiteral("chevron-right"), QStringLiteral("M9 5l7 7-7 7")},
        {QStringLiteral("chevron-down"), QStringLiteral("M5 9l7 7 7-7")},
        {QStringLiteral("arrow-right"), QStringLiteral("M4 12h15M13 6l6 6-6 6")},
        {QStringLiteral("branch"), QStringLiteral("M9 5a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM9 19a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM20 6a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM7 7v10M7 13c0-4 11-2 11-7")},
        {QStringLiteral("window"), QStringLiteral("M5.5 4h13A2.5 2.5 0 0 1 21 6.5v11a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5v-11A2.5 2.5 0 0 1 5.5 4ZM3 9h18")},
        {QStringLiteral("terminal"), QStringLiteral("M5.5 4h13A2.5 2.5 0 0 1 21 6.5v11a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5v-11A2.5 2.5 0 0 1 5.5 4ZM7.5 9.5 10.5 12l-3 2.5M13 15h4")},
        {QStringLiteral("apps"), QStringLiteral("M5 4h5a1 1 0 0 1 1 1v5H4V5a1 1 0 0 1 1-1zM14 4h5a1 1 0 0 1 1 1v5h-7V5a1 1 0 0 1 1-1zM4 14h7v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1v-5zM14 14h7v5a1 1 0 0 1-1 1h-5a1 1 0 0 1-1-1v-5z")},
        {QStringLiteral("grid"), QStringLiteral("M4 5h6v6H4zM14 5h6v6h-6zM4 13h6v6H4zM14 13h6v6h-6z")},
        {QStringLiteral("moon"), QStringLiteral("M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11Z")},
        {QStringLiteral("palette"), QStringLiteral("M12 3a9 9 0 1 0 0 18c1.2 0 2-.8 2-1.8 0-.6-.2-1-.5-1.4-.3-.4-.5-.8-.5-1.3 0-1 .8-1.8 1.8-1.8H17a4 4 0 0 0 4-4c0-4.4-4-8-9-8Z")},
        {QStringLiteral("gear"), QStringLiteral("M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.07a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2zM15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0Z")},
        {QStringLiteral("sliders"), QStringLiteral("M21 6h-7M10 6H3M21 12h-9M8 12H3M21 18h-5M12 18H3M14 4v4M8 10v4M16 16v4")},
        {QStringLiteral("calculator"), QStringLiteral("M7 3h10a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2ZM8 7h8v3H8zM8 14h.01M12 14h.01M16 14h.01M8 17.5h.01M12 17.5h.01M16 17.5h.01")},
        {QStringLiteral("clipboard"), QStringLiteral("M9 4H7a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V6a2 2 0 0 0-2-2h-2M9 3h6a1 1 0 0 1 1 1v2H8V4a1 1 0 0 1 1-1zM9 11h6M9 15h6")},
        {QStringLiteral("face"), QStringLiteral("M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM8.5 9.5h.01M15.5 9.5h.01M8 14c1 1.5 2.3 2.2 4 2.2s3-.7 4-2.2")},
        {QStringLiteral("folder"), QStringLiteral("M3 6a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6z")},
        {QStringLiteral("copy"), QStringLiteral("M8 8h12a2 2 0 0 1 2 2v11a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2V10a2 2 0 0 1 2-2zM4 16a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2")},
        {QStringLiteral("plus"), QStringLiteral("M12 5v14M5 12h14")},
        {QStringLiteral("incognito"), QStringLiteral("M3 12h18M5.5 12l1.5 5.5a2 2 0 0 0 3.8 0L12 12l1.2 5.5a2 2 0 0 0 3.8 0L18.5 12M9 8.5 10 5h4l1 3.5")},
        {QStringLiteral("link"), QStringLiteral("M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71")},
        {QStringLiteral("unlink"), QStringLiteral("M9 15l-1.5 1.5a4 4 0 0 1-5.7-5.7L3.3 9.3M15 9l1.5-1.5a4 4 0 0 1 5.7 5.7L20.7 14.7M8 2v3M2 8h3M16 19v3M19 16h3")},
        {QStringLiteral("refresh"), QStringLiteral("M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8M3 3v5h5M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16M16 16h5v5")},
        {QStringLiteral("restore"), QStringLiteral("M3 12a9 9 0 1 0 3-6.7L3 8M3 3v5h5")},
        {QStringLiteral("pulse"), QStringLiteral("M22 12h-4l-3 8L9 4l-3 8H2")},
        {QStringLiteral("play"), QStringLiteral("M7 4.5v15a1 1 0 0 0 1.5.9l12-7.5a1 1 0 0 0 0-1.8l-12-7.5A1 1 0 0 0 7 4.5z")},
        {QStringLiteral("trash"), QStringLiteral("M3 6h18M8 6V4a1 1 0 0 1 1-1h6a1 1 0 0 1 1 1v2M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6M10 11v6M14 11v6")},
        {QStringLiteral("open-external"), QStringLiteral("M15 3h6v6M10 14 21 3M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6")},
        {QStringLiteral("check"), QStringLiteral("M5 12.5l4.5 4.5L20 6.5")},
        {QStringLiteral("close"), QStringLiteral("M6 6l12 12M18 6 6 18")},
        {QStringLiteral("spark"), QStringLiteral("M12 2.5l2.3 9.2 9.2 2.3-9.2 2.3L12 21.5l-2.3-5.2-9.2-2.3 9.2-2.3z")},
        {QStringLiteral("warning"), QStringLiteral("M10.3 3.9 1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0zM12 9v4M12 17h.01")},
        {QStringLiteral("file"), QStringLiteral("M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7ZM14 2v5h5M8 13h8M8 17h8M8 9h2")},
        {QStringLiteral("preview"), QStringLiteral("M4 4h16a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2zM15 4v16")},
        {QStringLiteral("image"), QStringLiteral("M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM3 16l5-5 4 4 3-3 6 6M9 8.5h.01")},
        {QStringLiteral("bookmark"), QStringLiteral("M6 3h12a1 1 0 0 1 1 1v17l-7-4-7 4V4a1 1 0 0 1 1-1z")},
        {QStringLiteral("keyboard"), QStringLiteral("M4 6h16a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2ZM6 10h.01M9 10h.01M12 10h.01M15 10h.01M18 10h.01M8 14h8")},
        {QStringLiteral("clock"), QStringLiteral("M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM12 7v5l3 2")},
        {QStringLiteral("hand"), QStringLiteral("M8 13V5a1.5 1.5 0 0 1 3 0v6M11 11V4a1.5 1.5 0 0 1 3 0v7M14 11V5.5a1.5 1.5 0 0 1 3 0V14c0 4-2.5 6.5-6 6.5-2.5 0-4-1-5.5-3.5L4 14.5a1.5 1.5 0 0 1 2.5-1.5L8 15")},
        {QStringLiteral("leaf"), QStringLiteral("M20 4c-9 0-16 4-16 11 0 3 2 5 5 5 7 0 11-7 11-16zM5 20c3-5 7-8 12-10")},
        {QStringLiteral("cup"), QStringLiteral("M4 8h13v7a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5V8zM17 9h1.5a3 3 0 0 1 0 6H17M7 3v2M11 3v2")},
        {QStringLiteral("plane"), QStringLiteral("M2 16l9-4V5a1.5 1.5 0 0 1 3 0v7l8 4v2l-8-2v4l2 1.5V23l-3.5-1-3.5 1v-1.5l2-1.5v-4l-9 2z")},
        {QStringLiteral("laptop"), QStringLiteral("M4 5h16a1 1 0 0 1 1 1v10H3V6a1 1 0 0 1 1-1zM2 18h20l-1.5 2H3.5z")},
        {QStringLiteral("heart"), QStringLiteral("M20.8 5.6a5 5 0 0 0-7.1 0L12 7.3l-1.7-1.7a5 5 0 0 0-7.1 7.1L12 21l8.8-8.3a5 5 0 0 0 0-7.1z")},
        {QStringLiteral("shapes"), QStringLiteral("M8 3l4.5 8h-9L8 3zM15 13a4 4 0 1 1 0 8 4 4 0 0 1 0-8zM4 14h7v7H4z")},
        {QStringLiteral("globe"), QStringLiteral("M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM3 12h18M12 3c2.5 2.5 3.7 5.5 3.7 9s-1.2 6.5-3.7 9c-2.5-2.5-3.7-5.5-3.7-9S9.5 5.5 12 3z")},
    };
    return data;
}

const QHash<QString, QPainterPath> &parsedPaths()
{
    static const QHash<QString, QPainterPath> parsed = [] {
        QHash<QString, QPainterPath> out;
        const auto &data = pathData();
        for (auto it = data.cbegin(); it != data.cend(); ++it)
            out.insert(it.key(), parseSvgPath(it.value()));
        return out;
    }();
    return parsed;
}

const QPainterPath &pathForName(const QString &name)
{
    const auto &paths = parsedPaths();
    const auto it = paths.constFind(name);
    if (it != paths.cend())
        return it.value();
    const auto fallback = paths.constFind(QStringLiteral("gear"));
    static const QPainterPath empty;
    return fallback != paths.cend() ? fallback.value() : empty;
}

bool isFilledName(const QString &name)
{
    return name == QLatin1String("play");
}

QColor parseColorToken(const QString &token)
{
    bool ok = false;
    const uint argb = token.toUInt(&ok, 16);
    if (!ok || token.size() != 8)
        return Qt::white;
    return QColor::fromRgba(static_cast<QRgb>(argb));
}

void drawIcon(QPainter &painter, const QString &name, const QColor &color,
              qreal logicalSize, qreal strokeWidth)
{
    const QPainterPath &path = pathForName(name);
    if (isFilledName(name)) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(path);
        return;
    }
    QPen pen(color, strokeWidth * 24.0 / std::max<qreal>(1.0, logicalSize));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

QImage renderIcon(const QString &name, const QColor &color, qreal logicalSize,
                  qreal strokeWidth, const QSize &pixelSize)
{
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.scale(pixelSize.width() / 24.0, pixelSize.height() / 24.0);
    drawIcon(painter, name, color, logicalSize, strokeWidth);
    painter.end();
    return image;
}

QImage renderTile(const QString &iconName, const QColor &tintTop, const QColor &tintBottom,
                  qreal diameter, qreal cornerRatio, const QColor &borderColor,
                  qreal borderWidth, qreal iconRatio, const QColor &iconColor,
                  qreal strokeWidth, const QSize &pixelSize)
{
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.scale(pixelSize.width() / diameter, pixelSize.height() / diameter);

    const qreal radius = qBound<qreal>(0.0, cornerRatio * diameter, diameter / 2.0);
    QLinearGradient gradient(0.0, 0.0, 0.0, diameter);
    gradient.setColorAt(0.0, tintTop);
    gradient.setColorAt(1.0, tintBottom);

    bool needsOuterFill = false;
    QPainterPath outerPath;
    QPainterPath innerPath;
    if (borderWidth > 0.0 && borderColor.alpha() > 0) {
        needsOuterFill = true;
        outerPath.addRoundedRect(QRectF(0.0, 0.0, diameter, diameter), radius, radius);
        const qreal inner = qBound<qreal>(0.0, borderWidth, diameter / 2.0);
        const qreal innerRadius = std::max<qreal>(0.0, radius - inner);
        innerPath.addRoundedRect(QRectF(inner, inner, diameter - 2.0 * inner, diameter - 2.0 * inner),
                                 innerRadius, innerRadius);
    } else {
        outerPath.addRoundedRect(QRectF(0.0, 0.0, diameter, diameter), radius, radius);
    }

    if (needsOuterFill) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(borderColor);
        painter.drawPath(outerPath);
        painter.setBrush(gradient);
        painter.drawPath(innerPath);
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawPath(outerPath);
    }

    if (!iconName.isEmpty()) {
        const qreal iconLogical = std::round(diameter * iconRatio);
        if (iconLogical > 0.0) {
            const qreal inset = (diameter - iconLogical) / 2.0;
            painter.save();
            painter.translate(inset, inset);
            painter.scale(iconLogical / 24.0, iconLogical / 24.0);
            drawIcon(painter, iconName, iconColor, iconLogical, strokeWidth);
            painter.restore();
        }
    }
    painter.end();
    return image;
}

QColor rgb(quint32 hex)
{
    return QColor::fromRgb(0xFF000000u | hex);
}

QLinearGradient verticalGradient(quint32 top, quint32 bottom)
{
    QLinearGradient gradient(0.0, 0.0, 0.0, 26.0);
    gradient.setColorAt(0.0, rgb(top));
    gradient.setColorAt(1.0, rgb(bottom));
    return gradient;
}

QPainterPath scaledPath256(const QString &data)
{
    return QTransform::fromScale(26.0 / 256.0, 26.0 / 256.0).map(parseSvgPath(data));
}

const QHash<QString, QPainterPath> &dimensionalPaths()
{
    static const QHash<QString, QPainterPath> paths = [] {
        QHash<QString, QPainterPath> out;
        auto add = [&out](const char *key, const QString &data) {
            out.insert(QString::fromLatin1(key), parseSvgPath(data));
        };
        add("folder-back", QStringLiteral("M1 8Q1 4 4 4h6l3 3h9q3 0 3 3v9H1Z"));
        add("image-mountain-back", QStringLiteral("M1 17l6-7q1-1 2 0l8 9H1Z"));
        add("image-mountain-mid", QStringLiteral("M1 17l6-5q1-1 2 0l10 11H6q-5 0-5-5Z"));
        add("image-mountain-front", QStringLiteral("M6 23l12-10q1-1 2 0l5 4v1q0 5-5 5Z"));
        add("video-top", QStringLiteral("M1 8V7q0-4 5-4h14q5 0 5 4v1"));
        add("video-stripes", QStringLiteral("M4 7.8l3-4.6m4 4.6 3-4.6m4 4.6 3-4.6"));
        add("video-play", QStringLiteral("M10 12q0-1.5 1.4-.8l6 3.4q1.2.8 0 1.5l-6 3.3q-1.4.8-1.4-.6Z"));
        add("music-notes", QStringLiteral("M8 5L23 1v17a4.5 3.6-15 1 1-3-3V8L11 10.5V21a4.5 3.6-15 1 1-3-3Z"));
        add("archive-zipper", QStringLiteral("M12 2v12m2-10v10"));
        add("archive-slot", QStringLiteral("M12 18h2"));
        add("clipboard-lines", QStringLiteral("M8 11h10M8 14h10M8 17h6"));
        add("page", QStringLiteral("M4 4Q4 1 7 1H16L23 8V22Q23 25 20 25H7Q4 25 4 22Z"));
        add("page-fold", QStringLiteral("M16 1v5q0 2 2 2h5Z"));
        add("doc-lines", QStringLiteral("M8 11h10M8 15h10M8 19h6"));
        add("code-swash", QStringLiteral("M10 12l-3 3 3 3m7-6 3 3-3 3m-2-8-3 10"));
        add("moon", QStringLiteral("M11 2a11 11 0 1 0 13 14A11 11 0 0 1 11 2Z"));
        add("moon-star", QStringLiteral("M19 1l1.4 4.6L25 7l-4.6 1.4L19 13l-1.4-4.6L13 7l4.6-1.4Z"));
        add("palette", QStringLiteral("M13 1a12 12 0 0 0-3 23.6Q15 26 14 21q-1-5 5-4 7 1 6-5A12 12 0 0 0 13 1"));

        out.insert(QStringLiteral("gear"), scaledPath256(QStringLiteral(
                "M237.94,107.21a8,8,0,0,0-3.89-5.4l-29.83-17-.12-33.62a8,8,0,0,0-2.83-6.08,111.91,111.91,0,0,0-36.72-20.67,8,8,0,0,0-6.46.59L128,41.85,97.88,25a8,8,0,0,0-6.47-.6A111.92,111.92,0,0,0,54.73,45.15a8,8,0,0,0-2.83,6.07l-.15,33.65-29.83,17a8,8,0,0,0-3.89,5.4,106.47,106.47,0,0,0,0,41.56,8,8,0,0,0,3.89,5.4l29.83,17,.12,33.63a8,8,0,0,0,2.83,6.08,111.91,111.91,0,0,0,36.72,20.67,8,8,0,0,0,6.46-.59L128,214.15,158.12,231a7.91,7.91,0,0,0,3.9,1,8.09,8.09,0,0,0,2.57-.42,112.1,112.1,0,0,0,36.68-20.73,8,8,0,0,0,2.83-6.07l.15-33.65,29.83-17a8,8,0,0,0,3.89-5.4A106.47,106.47,0,0,0,237.94,107.21ZM128,168a40,40,0,1,1,40-40A40,40,0,0,1,128,168Z")));
        out.insert(QStringLiteral("branch"), scaledPath256(QStringLiteral(
                "M232,64a32,32,0,1,0-40,31v17a8,8,0,0,1-8,8H96a23.84,23.84,0,0,0-8,1.38V95a32,32,0,1,0-16,0v66a32,32,0,1,0,16,0V144a8,8,0,0,1,8-8h88a24,24,0,0,0,24-24V95A32.06,32.06,0,0,0,232,64ZM64,64A16,16,0,1,1,80,80,16,16,0,0,1,64,64ZM96,192a16,16,0,1,1-16-16A16,16,0,0,1,96,192Z")));
        out.insert(QStringLiteral("window"), scaledPath256(QStringLiteral(
                "M216,40H40A16,16,0,0,0,24,56V200a16,16,0,0,0,16,16H216a16,16,0,0,0,16-16V56A16,16,0,0,0,216,40ZM68,96A12,12,0,1,1,80,84,12,12,0,0,1,68,96Zm40,0a12,12,0,1,1,12-12A12,12,0,0,1,108,96Z")));
        out.insert(QStringLiteral("terminal"), scaledPath256(QStringLiteral(
                "M216,40H40A16,16,0,0,0,24,56V200a16,16,0,0,0,16,16H216a16,16,0,0,0,16-16V56A16,16,0,0,0,216,40Zm-91,94.25-40,32a8,8,0,1,1-10-12.5L107.19,128,75,102.25a8,8,0,1,1,10-12.5l40,32a8,8,0,0,1,0,12.5ZM176,168H136a8,8,0,0,1,0-16h40a8,8,0,0,1,0,16Z")));
        out.insert(QStringLiteral("apps"), scaledPath256(QStringLiteral(
                "M120,56v48a16,16,0,0,1-16,16H56a16,16,0,0,1-16-16V56A16,16,0,0,1,56,40h48A16,16,0,0,1,120,56Zm80-16H152a16,16,0,0,0-16,16v48a16,16,0,0,0,16,16h48a16,16,0,0,0,16-16V56A16,16,0,0,0,200,40Zm-96,96H56a16,16,0,0,0-16,16v48a16,16,0,0,0,16,16h48a16,16,0,0,0,16-16V152A16,16,0,0,0,104,136Zm96,0H152a16,16,0,0,0-16,16v48a16,16,0,0,0,16,16h48a16,16,0,0,0,16-16V152A16,16,0,0,0,200,136Z")));
        out.insert(QStringLiteral("bookmark"), scaledPath256(QStringLiteral(
                "M184,32H72A16,16,0,0,0,56,48V224a8,8,0,0,0,12.24,6.78L128,193.43l59.77,37.35A8,8,0,0,0,200,224V48A16,16,0,0,0,184,32ZM132.23,177.22a8,8,0,0,0-8.48,0L72,209.57V180.43l56-35,56,35v29.14Z")));
        out.insert(QStringLiteral("face"), scaledPath256(QStringLiteral(
                "M128,24A104,104,0,1,0,232,128,104.11,104.11,0,0,0,128,24ZM92,96a12,12,0,1,1-12,12A12,12,0,0,1,92,96Zm82.92,60c-10.29,17.79-27.39,28-46.92,28s-36.63-10.2-46.92-28a8,8,0,1,1,13.84-8c7.47,12.91,19.21,20,33.08,20s25.61-7.1,33.08-20a8,8,0,1,1,13.84,8ZM164,120a12,12,0,1,1,12-12A12,12,0,0,1,164,120Z")));
        out.insert(QStringLiteral("search"), scaledPath256(QStringLiteral(
                "M168,112a56,56,0,1,1-56-56A56,56,0,0,1,168,112Zm61.66,117.66a8,8,0,0,1-11.32,0l-50.06-50.07a88,88,0,1,1,11.32-11.31l50.06,50.06A8,8,0,0,1,229.66,229.66ZM112,184a72,72,0,1,0-72-72A72.08,72.08,0,0,0,112,184Z")));
        return out;
    }();
    return paths;
}

const QPainterPath &dimensionalPath(const QString &name)
{
    const auto &paths = dimensionalPaths();
    const auto it = paths.constFind(name);
    static const QPainterPath empty;
    return it != paths.cend() ? it.value() : empty;
}

void fillDimensionalPath(QPainter &painter, const QString &name, const QBrush &brush)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(brush);
    painter.drawPath(dimensionalPath(name));
}

void fillDimensionalPath(QPainter &painter, const QString &name, const QColor &color)
{
    fillDimensionalPath(painter, name, QBrush(color));
}

void strokeDimensionalPath(QPainter &painter, const QString &name, const QColor &color,
                           qreal width, Qt::PenCapStyle cap = Qt::FlatCap,
                           Qt::PenJoinStyle join = Qt::MiterJoin)
{
    QPen pen(color, width);
    pen.setCapStyle(cap);
    pen.setJoinStyle(join);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(dimensionalPath(name));
}

void fillRoundedRect(QPainter &painter, qreal x, qreal y, qreal width, qreal height,
                     qreal radius, const QBrush &brush)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(brush);
    painter.drawRoundedRect(QRectF(x, y, width, height), radius, radius);
}

void fillCircle(QPainter &painter, qreal cx, qreal cy, qreal radius, const QColor &color)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QPointF(cx, cy), radius, radius);
}

void fillCircleBrush(QPainter &painter, qreal cx, qreal cy, qreal radius, const QBrush &brush)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(brush);
    painter.drawEllipse(QPointF(cx, cy), radius, radius);
}

void drawPageArt(QPainter &painter, quint32 top, quint32 bottom)
{
    fillDimensionalPath(painter, QStringLiteral("page"), QBrush(verticalGradient(top, bottom)));
    fillDimensionalPath(painter, QStringLiteral("page-fold"), QColor(255, 255, 255, 0xac));
}

void drawDimensionalIcon(QPainter &painter, QString name)
{
    if (name == QLatin1String("clipboard") || name == QLatin1String("clipboard-text"))
        name = QStringLiteral("clipboard-text");
    else if (name == QLatin1String("text") || name == QLatin1String("text-align-left"))
        name = QStringLiteral("text-align-left");
    else if (name == QLatin1String("gear-six"))
        name = QStringLiteral("gear");
    else if (name == QLatin1String("video") || name == QLatin1String("video-camera"))
        name = QStringLiteral("video-camera");
    else if (name == QLatin1String("pdf"))
        name = QStringLiteral("file-pdf");
    else if (name == QLatin1String("audio") || name == QLatin1String("music"))
        name = QStringLiteral("music-notes");
    else if (name == QLatin1String("document"))
        name = QStringLiteral("file-text");

    if (name == QLatin1String("folder")) {
        fillDimensionalPath(painter, QStringLiteral("folder-back"), rgb(0xdf8725));
        fillRoundedRect(painter, 3.0, 8.0, 20.0, 9.0, 2.0, QColor(0xfff2cc));
        fillRoundedRect(painter, 1.0, 10.0, 24.0, 12.0, 3.0,
                        QBrush(verticalGradient(0xffdf88, 0xf2a42b)));
        return;
    }

    if (name == QLatin1String("image")) {
        fillRoundedRect(painter, 1.0, 2.5, 24.0, 21.0, 5.0,
                        QBrush(verticalGradient(0x89dfff, 0x438df4)));
        fillCircle(painter, 18.5, 8.5, 2.7, rgb(0xffef99));
        fillDimensionalPath(painter, QStringLiteral("image-mountain-back"), rgb(0xd7fff3));
        fillDimensionalPath(painter, QStringLiteral("image-mountain-mid"), rgb(0x249e87));
        fillDimensionalPath(painter, QStringLiteral("image-mountain-front"), rgb(0x6ae3a0));
        return;
    }

    if (name == QLatin1String("video-camera")) {
        fillRoundedRect(painter, 1.0, 3.0, 24.0, 20.0, 5.0,
                        QBrush(verticalGradient(0xd7baff, 0x8754eb)));
        fillDimensionalPath(painter, QStringLiteral("video-top"), rgb(0x6543ac));
        strokeDimensionalPath(painter, QStringLiteral("video-stripes"), rgb(0xebdcff), 2.6);
        fillDimensionalPath(painter, QStringLiteral("video-play"), QColor(Qt::white));
        return;
    }

    if (name == QLatin1String("music-notes")) {
        fillDimensionalPath(painter, QStringLiteral("music-notes"),
                            QBrush(verticalGradient(0xffadd0, 0xec3b80)));
        return;
    }

    if (name == QLatin1String("archive")) {
        fillRoundedRect(painter, 3.0, 2.0, 20.0, 22.0, 4.0,
                        QBrush(verticalGradient(0xffc081, 0xed792c)));
        QPen zipper(rgb(0xa74f25), 2.5);
        zipper.setCapStyle(Qt::FlatCap);
        zipper.setDashPattern({0.8, 0.8});
        painter.setPen(zipper);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(dimensionalPath(QStringLiteral("archive-zipper")));
        fillRoundedRect(painter, 10.0, 13.0, 6.0, 8.0, 2.0, QColor(0xfff0be));
        strokeDimensionalPath(painter, QStringLiteral("archive-slot"), rgb(0xa74f25), 2.0);
        return;
    }

    if (name == QLatin1String("clipboard-text")) {
        fillRoundedRect(painter, 3.0, 3.0, 20.0, 22.0, 4.0,
                        QBrush(verticalGradient(0x77eed8, 0x199f99)));
        fillRoundedRect(painter, 6.0, 6.0, 14.0, 16.0, 2.0, QColor(0xe2fffc));
        fillRoundedRect(painter, 8.0, 1.0, 10.0, 6.0, 2.0, rgb(0x58c6bd));
        strokeDimensionalPath(painter, QStringLiteral("clipboard-lines"), rgb(0x2c928f), 1.8);
        return;
    }

    if (name == QLatin1String("file-pdf")) {
        drawPageArt(painter, 0xfff5ef, 0xffb4ae);
        fillRoundedRect(painter, 1.0, 11.0, 23.0, 12.0, 3.0, rgb(0xee474b));
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(9);
        font.setBold(true);
        painter.setFont(font);
        const QFontMetricsF metrics(font);
        const QString label = QStringLiteral("PDF");
        const qreal textX = 12.5 - metrics.horizontalAdvance(label) / 2.0;
        painter.setPen(QColor(Qt::white));
        painter.drawText(QPointF(textX, 20.2), label);
        return;
    }

    if (name == QLatin1String("file-text")) {
        drawPageArt(painter, 0x99d1ff, 0x337ef1);
        strokeDimensionalPath(painter, QStringLiteral("doc-lines"), QColor(Qt::white), 1.8,
                              Qt::RoundCap);
        return;
    }

    if (name == QLatin1String("text-align-left")) {
        drawPageArt(painter, 0xffffff, 0xb5ceef);
        strokeDimensionalPath(painter, QStringLiteral("doc-lines"), rgb(0x476998), 1.8,
                              Qt::RoundCap);
        return;
    }

    if (name == QLatin1String("code")) {
        drawPageArt(painter, 0x89e8fa, 0x1598ba);
        strokeDimensionalPath(painter, QStringLiteral("code-swash"), QColor(Qt::white), 2.0);
        return;
    }

    if (name == QLatin1String("file")) {
        drawPageArt(painter, 0xedf1f6, 0x95a3b5);
        return;
    }

    if (name == QLatin1String("gear")) {
        fillDimensionalPath(painter, QStringLiteral("gear"),
                            QBrush(verticalGradient(0xe3ebf6, 0x8594aa)));
        fillCircle(painter, 13.0, 13.0, 6.0, rgb(0x495369));
        painter.setPen(QPen(rgb(0xe2eafa), 1.6));
        painter.setBrush(rgb(0x17191f));
        painter.drawEllipse(QPointF(13.0, 13.0), 4.0, 4.0);
        return;
    }

    if (name == QLatin1String("moon")) {
        fillDimensionalPath(painter, QStringLiteral("moon"),
                            QBrush(verticalGradient(0xffed9d, 0xffac27)));
        fillDimensionalPath(painter, QStringLiteral("moon-star"), rgb(0xfff3b2));
        return;
    }

    if (name == QLatin1String("palette")) {
        fillDimensionalPath(painter, QStringLiteral("palette"),
                            QBrush(verticalGradient(0xf7e8ff, 0xb297eb)));
        fillCircle(painter, 6.0, 15.0, 2.4, rgb(0x5695ed));
        fillCircle(painter, 8.0, 8.0, 2.4, rgb(0x24b698));
        fillCircle(painter, 14.0, 6.0, 2.4, rgb(0xffad30));
        fillCircle(painter, 20.0, 10.0, 2.4, rgb(0xf36076));
        return;
    }

    if (name == QLatin1String("calculator")) {
        fillRoundedRect(painter, 3.0, 1.0, 20.0, 24.0, 5.0,
                        QBrush(verticalGradient(0x8fe7ff, 0x0f97cf)));
        fillRoundedRect(painter, 6.0, 4.0, 14.0, 6.5, 2.0, QColor(0xeffcff));
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 2; ++col) {
                const bool accent = row == 2 && col == 1;
                fillCircle(painter, col == 0 ? 10.0 : 16.0, 15.0 + row * 4.2, 1.75,
                           accent ? rgb(0xffdf6e) : QColor(255, 255, 255, 0xe8));
            }
        }
        return;
    }

    if (name == QLatin1String("branch")) {
        fillDimensionalPath(painter, QStringLiteral("branch"),
                            QBrush(verticalGradient(0xb9adff, 0x6256e8)));
        return;
    }

    if (name == QLatin1String("window")) {
        fillDimensionalPath(painter, QStringLiteral("window"),
                            QBrush(verticalGradient(0x8fc9ff, 0x216df0)));
        return;
    }

    if (name == QLatin1String("terminal")) {
        fillDimensionalPath(painter, QStringLiteral("terminal"),
                            QBrush(verticalGradient(0x7ff0df, 0x0da89a)));
        return;
    }

    if (name == QLatin1String("apps")) {
        fillDimensionalPath(painter, QStringLiteral("apps"),
                            QBrush(verticalGradient(0x9af2a3, 0x27a94c)));
        return;
    }

    if (name == QLatin1String("bookmark")) {
        fillDimensionalPath(painter, QStringLiteral("bookmark"),
                            QBrush(verticalGradient(0xffd27a, 0xf18a1b)));
        return;
    }

    if (name == QLatin1String("face")) {
        fillDimensionalPath(painter, QStringLiteral("face"),
                            QBrush(verticalGradient(0xffe57e, 0xf5a200)));
        return;
    }

    if (name == QLatin1String("search")) {
        fillDimensionalPath(painter, QStringLiteral("search"),
                            QBrush(verticalGradient(0x9acfff, 0x1f6ef0)));
        return;
    }

    if (name == QLatin1String("screenshot-window")) {
        fillRoundedRect(painter, 2.4, 2.8, 21.2, 20.4, 5.0,
                        QBrush(verticalGradient(0x9bd7ff, 0x2468e6)));
        QPen bracket(QColor(255, 255, 255, 0xe8), 1.9);
        bracket.setCapStyle(Qt::RoundCap);
        bracket.setJoinStyle(Qt::RoundJoin);
        painter.setPen(bracket);
        painter.setBrush(Qt::NoBrush);
        auto corner = [&painter](qreal x, qreal y, qreal dx, qreal dy) {
            QPainterPath p;
            p.moveTo(x, y + dy * 3.8);
            p.lineTo(x, y);
            p.lineTo(x + dx * 3.8, y);
            painter.drawPath(p);
        };
        corner(5.6, 6.0, 1.0, 1.0);
        corner(20.4, 6.0, -1.0, 1.0);
        corner(5.6, 20.0, 1.0, -1.0);
        corner(20.4, 20.0, -1.0, -1.0);
        return;
    }

    if (name == QLatin1String("screenshot-fullscreen")) {
        fillRoundedRect(painter, 1.9, 3.2, 22.2, 15.6, 3.6,
                        QBrush(verticalGradient(0x7fc4ff, 0x1f62e6)));
        fillRoundedRect(painter, 4.4, 5.7, 17.2, 10.4, 2.0,
                        QBrush(verticalGradient(0xeef8ff, 0x9dceff)));
        fillRoundedRect(painter, 11.3, 18.4, 3.4, 2.8, 1.2, rgb(0x1c53c8));
        fillRoundedRect(painter, 8.0, 20.8, 10.0, 2.5, 1.25,
                        QBrush(verticalGradient(0x4c8ff5, 0x1848c0)));
        fillCircle(painter, 19.4, 16.0, 4.6, QColor(0xf8fbff));
        fillRoundedRect(painter, 16.4, 14.8, 5.4, 3.5, 1.1, rgb(0x1d5bdc));
        fillCircle(painter, 19.1, 16.55, 1.15, QColor(0xdcefff));
        QPainterPath finder;
        finder.moveTo(22.0, 15.8);
        finder.lineTo(23.2, 15.0);
        finder.lineTo(23.2, 18.1);
        finder.lineTo(22.0, 17.3);
        finder.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(rgb(0x1d5bdc));
        painter.drawPath(finder);
        return;
    }

    if (name == QLatin1String("screen-recording")) {
        fillCircleBrush(painter, 13.0, 13.0, 11.5,
                        QBrush(verticalGradient(0xff9a8e, 0xd91f3a)));
        QPen ring(QColor(255, 255, 255, 0xee), 1.8);
        painter.setPen(ring);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(13.0, 13.0), 7.3, 7.3);
        fillCircleBrush(painter, 13.0, 13.0, 3.8,
                        QBrush(verticalGradient(0xffffff, 0xffe7e7)));
        return;
    }

    if (name == QLatin1String("stop-recording")) {
        fillRoundedRect(painter, 2.4, 2.4, 21.2, 21.2, 6.2,
                        QBrush(verticalGradient(0xff9187, 0xd51f3a)));
        fillRoundedRect(painter, 8.2, 8.2, 9.6, 9.6, 2.5,
                        QColor(0xff, 0xf7, 0xf7));
        return;
    }

    if (name == QLatin1String("microphone")) {
        QPainterPath cradle;
        cradle.moveTo(6.3, 10.4);
        cradle.lineTo(6.3, 12.4);
        cradle.cubicTo(6.3, 16.1, 9.3, 19.1, 13.0, 19.1);
        cradle.cubicTo(16.7, 19.1, 19.7, 16.1, 19.7, 12.4);
        cradle.lineTo(19.7, 10.4);
        QPen stand(rgb(0xc94852), 2.2);
        stand.setCapStyle(Qt::RoundCap);
        stand.setJoinStyle(Qt::RoundJoin);
        painter.setPen(stand);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(cradle);
        painter.drawLine(QPointF(13.0, 20.0), QPointF(13.0, 23.2));
        painter.drawLine(QPointF(9.2, 23.3), QPointF(16.8, 23.3));
        fillRoundedRect(painter, 8.6, 2.2, 8.8, 13.4, 4.4,
                        QBrush(verticalGradient(0xffb5a6, 0xed5663)));
        fillRoundedRect(painter, 10.8, 4.2, 1.6, 5.8, 0.8,
                        QColor(255, 255, 255, 0x66));
        return;
    }

    if (name == QLatin1String("speaker")) {
        fillRoundedRect(painter, 2.4, 9.0, 6.4, 8.0, 2.0,
                        QBrush(verticalGradient(0xd9bcff, 0x8a54e8)));
        QPainterPath cone;
        cone.moveTo(8.2, 10.6);
        cone.lineTo(14.0, 5.5);
        cone.quadTo(15.6, 4.2, 15.6, 6.5);
        cone.lineTo(15.6, 19.5);
        cone.quadTo(15.6, 21.8, 14.0, 20.5);
        cone.lineTo(8.2, 15.4);
        cone.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(verticalGradient(0xd2b2ff, 0x8b55ea)));
        painter.drawPath(cone);
        QPen wave(rgb(0xa77cf2), 2.2);
        wave.setCapStyle(Qt::RoundCap);
        painter.setPen(wave);
        painter.setBrush(Qt::NoBrush);
        QPainterPath innerWave;
        innerWave.moveTo(18.3, 9.7);
        innerWave.quadTo(20.5, 13.0, 18.3, 16.3);
        QPainterPath outerWave;
        outerWave.moveTo(21.0, 7.3);
        outerWave.quadTo(24.2, 13.0, 21.0, 18.7);
        painter.drawPath(innerWave);
        painter.drawPath(outerWave);
        return;
    }

    if (name == QLatin1String("wifi")) {
        QPen wave(QBrush(verticalGradient(0x9af2ff, 0x0b9ad4)), 2.5);
        wave.setCapStyle(Qt::RoundCap);
        painter.setPen(wave);
        painter.setBrush(Qt::NoBrush);
        auto drawWave = [&painter](qreal radius) {
            const QRectF rect(13.0 - radius, 20.8 - radius, radius * 2.0, radius * 2.0);
            painter.drawArc(rect, 45 * 16, 90 * 16);
        };
        drawWave(17.4);
        drawWave(11.4);
        drawWave(5.6);
        fillCircle(painter, 13.0, 20.8, 2.2, rgb(0x0f9fd8));
        return;
    }

    if (name == QLatin1String("bluetooth")) {
        QPainterPath rune;
        rune.moveTo(7.6, 7.6);
        rune.lineTo(18.4, 18.4);
        rune.lineTo(13.0, 23.4);
        rune.lineTo(13.0, 2.6);
        rune.lineTo(18.4, 7.6);
        rune.lineTo(7.6, 18.4);
        QPen pen(QBrush(verticalGradient(0x8bd3ff, 0x166ee8)), 2.6);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(rune);
        return;
    }

    if (name == QLatin1String("touchpad")) {
        fillRoundedRect(painter, 2.2, 3.4, 21.6, 19.2, 4.6,
                        QBrush(verticalGradient(0xf8fafd, 0x8f9db2)));
        fillRoundedRect(painter, 4.9, 5.9, 16.2, 14.2, 2.8,
                        QBrush(verticalGradient(0xe5ecf4, 0xaab7ca)));
        QPen divider(rgb(0x7f8da3), 1.2);
        divider.setCapStyle(Qt::RoundCap);
        painter.setPen(divider);
        painter.drawLine(QPointF(6.0, 16.9), QPointF(20.0, 16.9));
        QPen glint(QColor(255, 255, 255, 0x99), 1.1);
        glint.setCapStyle(Qt::RoundCap);
        painter.setPen(glint);
        painter.drawLine(QPointF(5.4, 7.8), QPointF(8.2, 7.8));
        return;
    }

    if (name == QLatin1String("wallpaper")) {
        const QRectF card(1.7, 3.0, 22.6, 20.0);
        QPainterPath clip;
        clip.addRoundedRect(card, 4.8, 4.8);
        painter.save();
        painter.setClipPath(clip);
        QLinearGradient sky(0.0, 3.0, 0.0, 23.0);
        sky.setColorAt(0.0, rgb(0xffd58a));
        sky.setColorAt(0.58, rgb(0xff9f8a));
        sky.setColorAt(1.0, rgb(0xff7a8f));
        painter.setPen(Qt::NoPen);
        painter.setBrush(sky);
        painter.drawRect(card);
        fillCircle(painter, 18.2, 8.8, 3.0, rgb(0xfff3b0));
        QPainterPath back;
        back.moveTo(1.7, 22.4);
        back.lineTo(7.5, 13.8);
        back.quadTo(8.4, 12.5, 9.3, 13.8);
        back.lineTo(14.8, 20.4);
        back.lineTo(18.4, 16.0);
        back.lineTo(24.3, 22.4);
        back.lineTo(24.3, 23.3);
        back.lineTo(1.7, 23.3);
        back.closeSubpath();
        painter.setBrush(QBrush(verticalGradient(0xb774c8, 0x7b49ae)));
        painter.drawPath(back);
        QPainterPath front;
        front.moveTo(1.7, 23.3);
        front.lineTo(1.7, 21.6);
        front.quadTo(6.0, 17.0, 10.8, 21.0);
        front.quadTo(14.0, 23.5, 17.6, 20.1);
        front.quadTo(21.5, 16.5, 24.3, 21.2);
        front.lineTo(24.3, 23.3);
        front.closeSubpath();
        painter.setBrush(QBrush(verticalGradient(0x5f7de0, 0x3742a6)));
        painter.drawPath(front);
        painter.restore();
        QPen rim(QColor(255, 255, 255, 0x70), 1.1);
        painter.setPen(rim);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(card.adjusted(0.55, 0.55, -0.55, -0.55), 4.25, 4.25);
        return;
    }

    if (name == QLatin1String("color-picker")) {
        fillCircle(painter, 20.8, 21.0, 2.2, rgb(0xff5f6d));
        fillCircle(painter, 23.1, 16.8, 1.35, rgb(0xffc857));
        fillCircle(painter, 16.4, 22.8, 1.35, rgb(0x2ec4b6));
        painter.save();
        painter.translate(13.0, 13.0);
        painter.rotate(45.0);
        QLinearGradient rainbow(-2.1, 0.0, 2.1, 0.0);
        rainbow.setColorAt(0.0, rgb(0xff5f6d));
        rainbow.setColorAt(0.25, rgb(0xffd166));
        rainbow.setColorAt(0.5, rgb(0x3ddc97));
        rainbow.setColorAt(0.75, rgb(0x37c7f2));
        rainbow.setColorAt(1.0, rgb(0x8b5cf6));
        fillRoundedRect(painter, -2.1, -4.5, 4.2, 11.6, 1.8, QBrush(rainbow));
        QPainterPath tip;
        tip.moveTo(-2.0, 6.5);
        tip.lineTo(2.0, 6.5);
        tip.lineTo(0.8, 10.8);
        tip.quadTo(0.0, 12.4, -0.8, 10.8);
        tip.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(verticalGradient(0x9aa6b8, 0x596579)));
        painter.drawPath(tip);
        fillRoundedRect(painter, -4.3, -11.8, 8.6, 8.3, 3.6,
                        QBrush(verticalGradient(0xffffff, 0xbcc7d8)));
        fillRoundedRect(painter, -3.3, -4.2, 6.6, 2.1, 1.0, rgb(0x6f7d92));
        fillRoundedRect(painter, -2.7, -10.5, 1.4, 4.2, 0.7,
                        QColor(255, 255, 255, 0xaa));
        painter.restore();
        return;
    }

    if (name == QLatin1String("window-gaps")) {
        fillRoundedRect(painter, 1.6, 4.4, 10.0, 17.6, 3.0,
                        QBrush(verticalGradient(0x9bd7ff, 0x2e7cea)));
        fillRoundedRect(painter, 14.4, 4.4, 10.0, 17.6, 3.0,
                        QBrush(verticalGradient(0xbba8ff, 0x6a58e8)));
        fillCircle(painter, 4.7, 7.5, 0.8, QColor(255, 255, 255, 0xd0));
        fillCircle(painter, 7.0, 7.5, 0.8, QColor(255, 255, 255, 0xd0));
        fillCircle(painter, 17.5, 7.5, 0.8, QColor(255, 255, 255, 0xd0));
        fillCircle(painter, 19.8, 7.5, 0.8, QColor(255, 255, 255, 0xd0));
        return;
    }

    if (name == QLatin1String("window-transparency")) {
        QLinearGradient backGrad(0.0, 3.0, 0.0, 20.4);
        backGrad.setColorAt(0.0, QColor(0x68, 0xd9, 0xff, 215));
        backGrad.setColorAt(1.0, QColor(0x25, 0x74, 0xec, 210));
        fillRoundedRect(painter, 2.4, 3.0, 14.0, 17.4, 3.4, QBrush(backGrad));
        QPen backRim(QColor(255, 255, 255, 0xb0), 1.1);
        painter.setPen(backRim);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(2.4, 3.0, 14.0, 17.4), 3.4, 3.4);
        QLinearGradient frontGrad(0.0, 7.0, 0.0, 23.2);
        frontGrad.setColorAt(0.0, QColor(0xd3, 0xb9, 0xff, 190));
        frontGrad.setColorAt(1.0, QColor(0x7c, 0x5c, 0xf0, 180));
        fillRoundedRect(painter, 9.4, 7.0, 14.2, 16.2, 3.4, QBrush(frontGrad));
        QPen frontRim(QColor(255, 255, 255, 0xd8), 1.2);
        painter.setPen(frontRim);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(9.4, 7.0, 14.2, 16.2), 3.4, 3.4);
        QPen bar(QColor(255, 255, 255, 0x88), 1.3);
        bar.setCapStyle(Qt::RoundCap);
        painter.setPen(bar);
        painter.drawLine(QPointF(11.4, 10.8), QPointF(21.4, 10.8));
        return;
    }

    if (name == QLatin1String("workspace-layout")) {
        fillRoundedRect(painter, 2.2, 3.4, 10.2, 19.2, 3.0,
                        QBrush(verticalGradient(0x8ff0d0, 0x17a98c)));
        fillRoundedRect(painter, 14.2, 3.4, 9.6, 8.6, 2.8,
                        QBrush(verticalGradient(0x94d7ff, 0x2b7ff0)));
        fillRoundedRect(painter, 14.2, 13.8, 9.6, 8.8, 2.8,
                        QBrush(verticalGradient(0xc2adff, 0x6b5ce8)));
        return;
    }

    if (name == QLatin1String("suspend")) {
        fillDimensionalPath(painter, QStringLiteral("moon"),
                            QBrush(verticalGradient(0xb6c1ff, 0x4b45d8)));
        fillCircle(painter, 18.4, 7.6, 1.35, QColor(0xdf, 0xe5, 0xff));
        fillCircle(painter, 21.4, 12.4, 0.9, QColor(0xc6, 0xd0, 0xff));
        return;
    }

    if (name == QLatin1String("reminder")) {
        QPen leg(rgb(0x9a5608), 2.1);
        leg.setCapStyle(Qt::RoundCap);
        painter.setPen(leg);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(8.2, 21.6), QPointF(6.4, 24.2));
        painter.drawLine(QPointF(17.8, 21.6), QPointF(19.6, 24.2));
        fillCircleBrush(painter, 6.4, 5.1, 2.8,
                        QBrush(verticalGradient(0xffdf8a, 0xf29b18)));
        fillCircleBrush(painter, 19.6, 5.1, 2.8,
                        QBrush(verticalGradient(0xffdf8a, 0xf29b18)));
        fillCircle(painter, 13.0, 4.2, 1.3, rgb(0xf2a21c));
        fillCircleBrush(painter, 13.0, 14.2, 8.6,
                        QBrush(verticalGradient(0xffd978, 0xf28c12)));
        fillCircle(painter, 13.0, 14.2, 6.4, rgb(0xfff8e3));
        QPen hand(rgb(0x8a4c08), 1.8);
        hand.setCapStyle(Qt::RoundCap);
        painter.setPen(hand);
        painter.drawLine(QPointF(13.0, 14.2), QPointF(13.0, 10.3));
        painter.drawLine(QPointF(13.0, 14.2), QPointF(16.1, 15.8));
        fillCircle(painter, 13.0, 14.2, 1.0, rgb(0x8a4c08));
        return;
    }

    // Unknown names keep a recognizable gear silhouette instead of rendering blank.
    drawDimensionalIcon(painter, QStringLiteral("gear"));
}

QImage renderDimensional(const QString &name, const QSize &pixelSize)
{
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.scale(pixelSize.width() / 26.0, pixelSize.height() / 26.0);
    drawDimensionalIcon(painter, name);
    painter.end();
    return image;
}

QImage renderPill(const QColor &color, const QSize &pixelSize)
{
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const qreal radius = std::min(pixelSize.width(), pixelSize.height()) / 2.0;
    painter.drawRoundedRect(QRectF(0.0, 0.0, pixelSize.width(), pixelSize.height()),
                            radius, radius);
    painter.end();
    return image;
}

QImage renderTooltip(const QColor &fill, const QColor &border,
                     qreal bodyW, qreal bodyH, qreal radius,
                     qreal arrowX, bool arrowUp, qreal pad,
                     const QSize &pixelSize)
{
    constexpr qreal kArrowH = 5.5;
    constexpr qreal kArrowHalf = 5.5;
    const qreal logicalW = bodyW + pad * 2.0;
    const qreal logicalH = bodyH + kArrowH + pad * 2.0;

    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.scale(pixelSize.width() / logicalW, pixelSize.height() / logicalH);

    const qreal bx = pad;
    const qreal by = arrowUp ? (pad + kArrowH) : pad;
    const qreal r = std::clamp(radius, 0.0, std::min(bodyW, bodyH) / 2.0);
    const qreal minAx = r + kArrowHalf + 1.0;
    const qreal maxAx = std::max(minAx, bodyW - r - kArrowHalf - 1.0);
    const qreal ax = std::clamp(arrowX, minAx, maxAx);

    QPainterPath path;
    path.moveTo(bx + r, by);
    if (arrowUp) {
        path.lineTo(bx + ax - kArrowHalf, by);
        path.lineTo(bx + ax, by - kArrowH);
        path.lineTo(bx + ax + kArrowHalf, by);
    }
    path.lineTo(bx + bodyW - r, by);
    path.arcTo(QRectF(bx + bodyW - 2.0 * r, by, 2.0 * r, 2.0 * r), 90.0, -90.0);
    path.lineTo(bx + bodyW, by + bodyH - r);
    path.arcTo(QRectF(bx + bodyW - 2.0 * r, by + bodyH - 2.0 * r, 2.0 * r, 2.0 * r), 0.0, -90.0);
    if (!arrowUp) {
        path.lineTo(bx + ax + kArrowHalf, by + bodyH);
        path.lineTo(bx + ax, by + bodyH + kArrowH);
        path.lineTo(bx + ax - kArrowHalf, by + bodyH);
    }
    path.lineTo(bx + r, by + bodyH);
    path.arcTo(QRectF(bx, by + bodyH - 2.0 * r, 2.0 * r, 2.0 * r), -90.0, -90.0);
    path.lineTo(bx, by + r);
    path.arcTo(QRectF(bx, by, 2.0 * r, 2.0 * r), 180.0, -90.0);
    path.closeSubpath();

    // Soft elevation shadow under the speech-bubble silhouette.
    struct ShadowStep { qreal dy; qreal width; int alpha; };
    const ShadowStep steps[] = {
        {2.5, 6.0, 20},
        {2.0, 3.5, 32},
        {1.0, 1.5, 42},
    };
    painter.setBrush(Qt::NoBrush);
    for (const ShadowStep &s : steps) {
        QPainterPath sp = path.translated(0.0, s.dy);
        QPen shadowPen(QColor(0, 0, 0, s.alpha), s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(shadowPen);
        painter.drawPath(sp);
    }

    QColor opaqueFill = fill;
    opaqueFill.setAlpha(255);
    painter.setBrush(opaqueFill);
    QPen borderPen(border, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(borderPen);
    painter.drawPath(path);
    painter.end();
    return image;
}

QSize pixelSizeFor(const QSize &requestedSize, qreal fallbackLogical)
{
    const int fallback = std::max(1, static_cast<int>(std::lround(fallbackLogical)));
    const int width = requestedSize.width() > 0 ? requestedSize.width() : fallback;
    const int height = requestedSize.height() > 0 ? requestedSize.height() : fallback;
    return QSize(std::max(1, width), std::max(1, height));
}

} // namespace

IconImageProvider::IconImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage IconImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QStringList parts = id.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    QImage image;

    if (parts.size() == 5 && parts.at(0) == QLatin1String("icon")) {
        bool sizeOk = false;
        bool strokeOk = false;
        const qreal logicalSize = parts.at(2).toDouble(&sizeOk);
        const qreal strokeWidth = parts.at(4).toDouble(&strokeOk);
        if (sizeOk && strokeOk && logicalSize > 0.0 && strokeWidth > 0.0) {
            const QString name = parts.at(1).isEmpty() ? QStringLiteral("gear") : parts.at(1);
            const QSize pixels = pixelSizeFor(requestedSize, logicalSize);
            image = renderIcon(name, parseColorToken(parts.at(3)), logicalSize,
                               strokeWidth, pixels);
        }
    } else if (parts.size() == 3 && parts.at(0) == QLatin1String("mini")) {
        bool sizeOk = false;
        const qreal diameter = parts.at(2).toDouble(&sizeOk);
        if (sizeOk && diameter > 0.0) {
            const QString name = parts.at(1).isEmpty() ? QStringLiteral("gear") : parts.at(1);
            const QSize pixels = pixelSizeFor(requestedSize, diameter);
            image = renderDimensional(name, pixels);
        }
    } else if (parts.size() == 4 && parts.at(0) == QLatin1String("pill")) {
        bool widthOk = false;
        bool heightOk = false;
        const qreal logicalWidth = parts.at(2).toDouble(&widthOk);
        const qreal logicalHeight = parts.at(3).toDouble(&heightOk);
        if (widthOk && heightOk && logicalWidth > 0.0 && logicalHeight > 0.0) {
            QSize pixels;
            if (requestedSize.width() > 0 && requestedSize.height() > 0)
                pixels = requestedSize;
            else
                pixels = QSize(std::max(1, static_cast<int>(std::lround(logicalWidth))),
                               std::max(1, static_cast<int>(std::lround(logicalHeight))));
            image = renderPill(parseColorToken(parts.at(1)), pixels);
        }
    } else if (parts.size() == 9 && parts.at(0) == QLatin1String("tooltip")) {
        bool wOk = false, hOk = false, rOk = false, axOk = false, pOk = false;
        const qreal bodyW = parts.at(3).toDouble(&wOk);
        const qreal bodyH = parts.at(4).toDouble(&hOk);
        const qreal radius = parts.at(5).toDouble(&rOk);
        const qreal arrowX = parts.at(6).toDouble(&axOk);
        const bool arrowUp = (parts.at(7) == QLatin1String("up"));
        const qreal pad = parts.at(8).toDouble(&pOk);
        if (wOk && hOk && rOk && axOk && pOk && bodyW > 0.0 && bodyH > 0.0 && pad >= 0.0) {
            constexpr qreal kArrowH = 5.5;
            const qreal logicalW = bodyW + pad * 2.0;
            const qreal logicalH = bodyH + kArrowH + pad * 2.0;
            QSize pixels;
            if (requestedSize.width() > 0 && requestedSize.height() > 0)
                pixels = requestedSize;
            else
                pixels = QSize(std::max(1, static_cast<int>(std::lround(logicalW))),
                               std::max(1, static_cast<int>(std::lround(logicalH))));
            image = renderTooltip(parseColorToken(parts.at(1)),
                                  parseColorToken(parts.at(2)),
                                  bodyW, bodyH, radius, arrowX, arrowUp, pad, pixels);
        }
    } else if (parts.size() == 11 && parts.at(0) == QLatin1String("tile")) {
        bool diameterOk = false;
        bool cornerOk = false;
        bool borderOk = false;
        bool iconRatioOk = false;
        bool strokeOk = false;
        const qreal diameter = parts.at(4).toDouble(&diameterOk);
        const qreal cornerRatio = parts.at(5).toDouble(&cornerOk);
        const qreal borderWidth = parts.at(7).toDouble(&borderOk);
        const qreal iconRatio = parts.at(8).toDouble(&iconRatioOk);
        const qreal strokeWidth = parts.at(10).toDouble(&strokeOk);
        if (diameterOk && cornerOk && borderOk && iconRatioOk && strokeOk &&
            diameter > 0.0 && strokeWidth > 0.0) {
            const QSize pixels = pixelSizeFor(requestedSize, diameter);
            const QString iconName = parts.at(1) == QLatin1String("-")
                    ? QString() : parts.at(1);
            image = renderTile(iconName, parseColorToken(parts.at(2)),
                               parseColorToken(parts.at(3)), diameter, cornerRatio,
                               parseColorToken(parts.at(6)), borderWidth > 0.0 ? borderWidth : 0.0,
                               iconRatio, parseColorToken(parts.at(9)), strokeWidth, pixels);
        }
    }

    if (size)
        *size = image.isNull() ? QSize() : image.size();
    return image;
}

void installIconImageProvider(QQmlEngine &engine)
{
    engine.addImageProvider(QStringLiteral("tinyspot-icon"), new IconImageProvider);
}
