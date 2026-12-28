#include "icon_provider.h"

#include <QColor>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QQmlEngine>
#include <QStringList>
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
