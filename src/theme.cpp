#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace {

QString defaultThemePath() {
    const QString home = QDir::homePath();
    const QString statePath = home + QStringLiteral("/.local/state/omarchy/current/theme/colors.toml");
    if (QFileInfo::exists(statePath))
        return statePath;
    const QString configPath = home + QStringLiteral("/.config/omarchy/current/theme/colors.toml");
    if (QFileInfo::exists(configPath))
        return configPath;
    return statePath;
}

double relativeLuminance(const QColor &c) {
    auto lin = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

QString pickUiFontFamily() {
    const QStringList families = QFontDatabase::families();
    if (families.contains(QStringLiteral("Inter"), Qt::CaseInsensitive))
        return QStringLiteral("Inter");
    if (families.contains(QStringLiteral("Adwaita Sans"), Qt::CaseInsensitive))
        return QStringLiteral("Adwaita Sans");
    return QStringLiteral("monospace");
}

} // namespace

Theme::Theme(const QString &themeFileOverride, QObject *parent)
    : QObject(parent)
    , m_themeFile(themeFileOverride.isEmpty() ? defaultThemePath() : themeFileOverride)
    , m_uiFontFamily(pickUiFontFamily()) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &) {
        reloadColors();
        rearmWatcher();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        reloadColors();
        rearmWatcher();
    });

    applyDerivedDefaults();
    reloadColors();
    rearmWatcher();

    // Only follow Hyprland live when not isolated in a test override.
    if (themeFileOverride.isEmpty()) {
        connectHyprlandSocket();
        refreshHyprlandRounding();
    }
}

void Theme::setRadiusForPreview(int r) {
    const int clamped = std::clamp(r, 0, 24);
    if (m_radius == clamped)
        return;
    m_radius = clamped;
    emit changed();
}

QVariantMap Theme::parseColorsToml(const QString &content) {
    QVariantMap out;
    const QStringList lines = content.split(QLatin1Char('\n'));
    static const QRegularExpression re(QStringLiteral(R"(^\s*([A-Za-z0-9_.-]+)\s*=\s*(.+)$)"));

    for (const QString &rawLine : lines) {
        QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const auto m = re.match(line);
        if (!m.hasMatch())
            continue;
        const QString key = m.captured(1);
        QString val = m.captured(2).trimmed();
        if (val.startsWith(QLatin1Char('"')) || val.startsWith(QLatin1Char('\''))) {
            const QChar q = val.at(0);
            const qsizetype end = val.indexOf(q, 1);
            if (end > 0)
                val = val.mid(1, end - 1);
        } else {
            const qsizetype hash = val.indexOf(QLatin1Char('#'));
            // Preserve bare hex colors like #ff00aa while stripping trailing comments.
            if (hash > 0)
                val = val.left(hash).trimmed();
        }
        out.insert(key, val);
    }
    return out;
}

double Theme::contrastRatio(const QColor &a, const QColor &b) {
    const double l1 = relativeLuminance(a);
    const double l2 = relativeLuminance(b);
    const double hi = std::max(l1, l2);
    const double lo = std::min(l1, l2);
    return (hi + 0.05) / (lo + 0.05);
}

QColor Theme::contrastInk(const QColor &bg) {
    return relativeLuminance(bg) > 0.36 ? QColor(QStringLiteral("#111116"))
                                        : QColor(QStringLiteral("#fafcfb"));
}

QColor Theme::blend(const QColor &a, const QColor &b, double t) {
    const double clamped = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(
        static_cast<float>(a.redF() * (1.0 - clamped) + b.redF() * clamped),
        static_cast<float>(a.greenF() * (1.0 - clamped) + b.greenF() * clamped),
        static_cast<float>(a.blueF() * (1.0 - clamped) + b.blueF() * clamped),
        1.0f);
}

QColor Theme::ensureContrast(const QColor &fg, const QColor &bg, double minRatio) {
    if (contrastRatio(fg, bg) >= minRatio)
        return fg;
    const QColor target = relativeLuminance(bg) > 0.5 ? QColor(Qt::black) : QColor(Qt::white);
    for (int step = 1; step <= 12; ++step) {
        const QColor candidate = blend(fg, target, step * 0.075);
        if (contrastRatio(candidate, bg) >= minRatio)
            return candidate;
    }
    return target;
}

void Theme::applyDerivedDefaults() {
    m_accentSoft = blend(m_background, m_accent, m_light ? 0.10 : 0.14);
    m_accentBorder = blend(m_background, m_accent, m_light ? 0.28 : 0.34);
    m_warningSoft = blend(m_background, m_warning, m_light ? 0.10 : 0.12);
    m_warningBorder = blend(m_background, m_warning, m_light ? 0.30 : 0.36);
}

void Theme::reloadColors() {
    QFile file(m_themeFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        applyDerivedDefaults();
        emit changed();
        return;
    }

    const QVariantMap parsed = parseColorsToml(QString::fromUtf8(file.readAll()));
    auto readColor = [&](const QString &key, const QColor &fallback) -> QColor {
        const QString s = parsed.value(key).toString();
        if (s.isEmpty())
            return fallback;
        QColor c(s);
        return c.isValid() ? c : fallback;
    };

    const QColor bg = readColor(QStringLiteral("background"), QColor(QStringLiteral("#14151b")));
    const QColor fg = readColor(QStringLiteral("foreground"), QColor(QStringLiteral("#c8cedf")));
    const QColor accent = readColor(QStringLiteral("accent"), QColor(QStringLiteral("#7aa2f7")));
    const QString mode = parsed.value(QStringLiteral("mode")).toString().toLower();
    const bool isLight = (mode == QStringLiteral("light")) || (mode.isEmpty() && relativeLuminance(bg) > 0.5);

    const QColor rawBrightFg = readColor(
        QStringLiteral("bright_foreground"),
        isLight ? blend(fg, QColor(Qt::black), 0.18) : blend(fg, QColor(Qt::white), 0.35));
    const QColor rawDarkBg = readColor(
        QStringLiteral("darker_background"),
        blend(bg, QColor(Qt::black), isLight ? 0.04 : 0.22));
    const QColor rawSelection = readColor(
        QStringLiteral("selection"),
        blend(bg, fg, isLight ? 0.10 : 0.14));

    // Calm monochrome graphite ramp: subtle top-to-bottom depth, recessed footer keycaps,
    // lifted action pills, and whisper-soft hairlines (inspired by neutral command palettes).
    const QColor bgBottom = isLight
        ? blend(bg, rawDarkBg, 0.35)
        : blend(bg, rawDarkBg, 0.42);
    const QColor surface = isLight
        ? blend(bg, rawDarkBg, 0.25)
        : blend(bg, rawDarkBg, 0.28);
    const QColor surfaceElevated = isLight
        ? blend(bg, QColor(Qt::white), 0.65)
        : blend(bg, fg, 0.14);

    // Velvety selection pill: soft elevation with zero harsh contrast jump.
    const QColor selection = isLight
        ? blend(bg, rawSelection, 0.78)
        : blend(bg, fg, 0.125);
    const QColor selectionHover = blend(bg, selection, 0.50);

    // Recessed keycaps (footer & shortcuts) vs subtly lifted action pills ("Jump to...").
    const QColor keycap = isLight
        ? blend(bg, QColor(Qt::white), 0.55)
        : blend(bgBottom, QColor(Qt::black), 0.12);
    const QColor keycapBorder = blend(bg, fg, isLight ? 0.16 : 0.16);
    const QColor pill = isLight
        ? blend(bg, rawSelection, 0.62)
        : blend(bg, fg, 0.19);
    const QColor pillBorder = blend(bg, fg, isLight ? 0.18 : 0.22);

    // High-legibility neutral text ladder.
    const QColor muted = ensureContrast(blend(bg, fg, isLight ? 0.64 : 0.64), bg, 4.2);
    const QColor dim = ensureContrast(blend(bg, fg, isLight ? 0.46 : 0.46), bg, 2.9);

    const QColor border = blend(bg, fg, isLight ? 0.20 : 0.22);
    const QColor borderSubtle = blend(bg, fg, isLight ? 0.10 : 0.11);

    // Keep warning/danger semantic; keep general icon chrome quiet monochrome.
    const QColor accentSafe = ensureContrast(accent, bg, isLight ? 3.5 : 3.8);
    const QColor yellow = ensureContrast(
        readColor(QStringLiteral("yellow"), isLight ? QColor(QStringLiteral("#9a6d2f")) : QColor(QStringLiteral("#d8b68c"))),
        bg, 3.6);
    const QColor orange = ensureContrast(
        readColor(QStringLiteral("orange"), yellow),
        bg, 3.6);
    const QColor danger = ensureContrast(
        readColor(QStringLiteral("red"), isLight ? QColor(QStringLiteral("#c23b4e")) : QColor(QStringLiteral("#df8e96"))),
        bg, 3.8);
    const QColor iconNeutral = muted;

    m_colors = parsed;
    m_background = bg;
    m_backgroundBottom = bgBottom;
    m_surface = surface;
    m_surfaceElevated = surfaceElevated;
    m_keycap = keycap;
    m_keycapBorder = keycapBorder;
    m_pill = pill;
    m_pillBorder = pillBorder;
    m_foreground = fg;
    m_foregroundBright = ensureContrast(rawBrightFg, bg, 6.2);
    m_muted = muted;
    m_dim = dim;
    m_selection = selection;
    m_selectionHover = selectionHover;
    m_border = border;
    m_borderSubtle = borderSubtle;
    m_accent = accentSafe;
    m_accentForeground = contrastInk(accentSafe);
    m_accentSoft = pill;
    m_accentBorder = pillBorder;
    m_warning = orange;
    m_warningSoft = blend(bg, orange, isLight ? 0.10 : 0.12);
    m_warningBorder = blend(bg, orange, isLight ? 0.30 : 0.36);
    m_danger = danger;
    m_blue = iconNeutral;
    m_cyan = iconNeutral;
    m_green = iconNeutral;
    m_magenta = iconNeutral;
    m_orange = orange;
    m_yellow = iconNeutral;
    m_light = isLight;

    emit changed();
}

void Theme::rearmWatcher() {
    const QStringList files = m_watcher.files();
    if (!files.isEmpty())
        m_watcher.removePaths(files);
    const QStringList dirs = m_watcher.directories();
    if (!dirs.isEmpty())
        m_watcher.removePaths(dirs);

    QFileInfo info(m_themeFile);
    if (info.exists())
        m_watcher.addPath(info.absoluteFilePath());

    // Watch the nearest existing ancestor so creating/switching theme symlinks wakes us up.
    QDir dir = info.dir();
    while (!dir.exists() && dir.cdUp()) {
    }
    if (dir.exists())
        m_watcher.addPath(dir.absolutePath());
}

void Theme::connectHyprlandSocket() {
    const QString sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (sig.isEmpty() || runtimeDir.isEmpty())
        return;

    const QString sockPath = runtimeDir + QStringLiteral("/hypr/") + sig + QStringLiteral("/.socket2.sock");
    if (!QFileInfo::exists(sockPath))
        return;

    m_hyprSocket = new QLocalSocket(this);
    connect(m_hyprSocket, &QLocalSocket::readyRead, this, [this]() {
        m_hyprBuffer.append(m_hyprSocket->readAll());
        while (true) {
            const qsizetype nl = m_hyprBuffer.indexOf('\n');
            if (nl < 0)
                break;
            const QByteArray line = m_hyprBuffer.left(nl);
            m_hyprBuffer.remove(0, nl + 1);
            if (line.startsWith("configreloaded>>"))
                refreshHyprlandRounding();
        }
    });
    m_hyprSocket->connectToServer(sockPath, QIODevice::ReadOnly);
}

void Theme::refreshHyprlandRounding() {
    if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return;
    if (m_hyprProc && m_hyprProc->state() != QProcess::NotRunning)
        return;
    if (!m_hyprProc) {
        m_hyprProc = new QProcess(this);
        connect(m_hyprProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus status) {
            if (status != QProcess::NormalExit || code != 0)
                return;
            const QJsonDocument doc = QJsonDocument::fromJson(m_hyprProc->readAllStandardOutput());
            if (!doc.isObject())
                return;
            const int r = doc.object().value(QStringLiteral("int")).toInt(m_radius);
            if (r >= 0 && r <= 24 && r != m_radius) {
                m_radius = r;
                emit changed();
            }
        });
    }
    m_hyprProc->start(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
}
