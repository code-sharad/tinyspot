#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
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

} // namespace

Theme::Theme(const QString &themeFileOverride, QObject *parent)
    : QObject(parent)
    , m_themeFile(themeFileOverride.isEmpty() ? defaultThemePath() : themeFileOverride) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &) {
        reloadColors();
        rearmWatcher();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        reloadColors();
        rearmWatcher();
    });

    reloadColors();
    rearmWatcher();

    // Only follow Hyprland live when not isolated in a test override.
    if (themeFileOverride.isEmpty()) {
        connectHyprlandSocket();
        refreshHyprlandRounding();
    }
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

QColor Theme::contrastInk(const QColor &bg) {
    return relativeLuminance(bg) > 0.36 ? QColor(QStringLiteral("#111116"))
                                        : QColor(QStringLiteral("#fafcfb"));
}

QColor Theme::blend(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(
        static_cast<float>(a.redF() * (1.0 - t) + b.redF() * t),
        static_cast<float>(a.greenF() * (1.0 - t) + b.greenF() * t),
        static_cast<float>(a.blueF() * (1.0 - t) + b.blueF() * t),
        1.0f);
}

void Theme::reloadColors() {
    QFile file(m_themeFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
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
    const QColor fg = readColor(QStringLiteral("foreground"), QColor(QStringLiteral("#f2f4f8")));
    const QColor accent = readColor(QStringLiteral("accent"), QColor(QStringLiteral("#89b4fa")));
    const QString mode = parsed.value(QStringLiteral("mode")).toString().toLower();
    const bool isLight = (mode == QStringLiteral("light")) || (mode.isEmpty() && relativeLuminance(bg) > 0.5);

    const QColor surface = readColor(
        QStringLiteral("lighter_background"),
        blend(bg, fg, isLight ? 0.04 : 0.06));
    const QColor selection = readColor(
        QStringLiteral("selection"),
        blend(bg, fg, isLight ? 0.10 : 0.14));
    const QColor muted = blend(bg, fg, isLight ? 0.56 : 0.54);
    const QColor border = blend(bg, fg, isLight ? 0.16 : 0.18);

    m_colors = parsed;
    m_background = bg;
    m_foreground = fg;
    m_accent = accent;
    m_accentForeground = contrastInk(accent);
    m_surface = blend(bg, fg, isLight ? 0.035 : 0.055);
    if (surface != bg && !isLight)
        m_surface = blend(surface, fg, 0.055);
    m_selection = blend(bg, selection.isValid() ? selection : fg, 0.42);
    m_muted = muted;
    m_border = border;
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
