#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace {

QStringList defaultThemeSearchDirs() {
    const QString home = QDir::homePath();
    return {
        home + QStringLiteral("/.config/omarchy/themes"),
        QStringLiteral("/usr/share/omarchy/themes"),
    };
}

bool isValidThemeSlug(const QString &slug) {
    if (slug.isEmpty() || slug.size() > 80 || slug.startsWith(QLatin1Char('.')))
        return false;
    for (QChar ch : slug) {
        const bool ok = (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
                        (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) ||
                        (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
                        ch == QLatin1Char('-') || ch == QLatin1Char('_') || ch == QLatin1Char('.');
        if (!ok)
            return false;
    }
    return true;
}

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

// Frosted-glass density shared by all themes. Dark glass can stay a little more
// open (18% blur bleed in the canvas); light glass needs slightly more body so
// dark ink remains comfortable over a bright wallpaper or a white window.
void applyGlassTokens(bool light,
                      QColor &background, QColor &backgroundBottom, QColor &frame,
                      QColor &surface, QColor &surfaceElevated,
                      QColor &keycap, QColor &pill, QColor &accentSoft,
                      QColor &warningSoft, QColor &selection, QColor &selectionHover) {
    const int bgAlpha = light ? 219 : 214;
    const int surfaceAlpha = light ? 160 : 173;
    const int elevatedAlpha = light ? 205 : 199;
    const int chipAlpha = light ? 195 : 190;
    const int accentSoftAlpha = light ? 200 : 184;
    const int warningAlpha = light ? 220 : 204;

    background.setAlpha(bgAlpha);
    backgroundBottom.setAlpha(bgAlpha);
    frame.setAlpha(bgAlpha);
    surface.setAlpha(surfaceAlpha);
    surfaceElevated.setAlpha(elevatedAlpha);
    keycap.setAlpha(chipAlpha);
    pill.setAlpha(chipAlpha);
    accentSoft.setAlpha(accentSoftAlpha);
    warningSoft.setAlpha(warningAlpha);
    // State overlays are translucent light (dark themes) or ink (light themes).
    selection = light ? QColor(0, 0, 0, 18) : QColor(255, 255, 255, 26);
    selectionHover = light ? QColor(0, 0, 0, 9) : QColor(255, 255, 255, 14);
}

} // namespace

Theme::Theme(const QString &themeFileOverride, QObject *parent)
    : QObject(parent)
    , m_themeFile(themeFileOverride.isEmpty() ? defaultThemePath() : themeFileOverride)
    , m_themeSearchDirs(themeFileOverride.isEmpty() ? defaultThemeSearchDirs() : QStringList{})
    , m_uiFontFamily(pickUiFontFamily()) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &) {
        refreshAvailableThemes();
        reloadColors();
        rearmWatcher();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        refreshAvailableThemes();
        reloadColors();
        rearmWatcher();
    });

    refreshAvailableThemes();
    applyDerivedDefaults();
    reloadColors();
    rearmWatcher();

    // Only follow Hyprland live when not isolated in a test override.
    if (themeFileOverride.isEmpty()) {
        connectHyprlandSocket();
        refreshHyprlandRounding();
    }
}

Theme::~Theme() {
    if (m_hyprProc) {
        QProcess *proc = m_hyprProc;
        m_hyprProc = nullptr;
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(200)) {
                proc->kill();
                proc->waitForFinished(200);
            }
        }
        delete proc;
    }
}

void Theme::setRadiusForPreview(int r) {
    const int clamped = std::clamp(r, 0, 24);
    if (m_radius == clamped)
        return;
    m_radius = clamped;
    emit changed();
}

void Theme::setRadiusOverride(int r) {
    const int normalized = (r < 0) ? -1 : std::clamp(r, 0, 16);
    const int nextRadius = (normalized < 0) ? m_hyprlandRadius : normalized;
    if (m_radiusOverride == normalized && m_radius == nextRadius)
        return;
    m_radiusOverride = normalized;
    m_radius = nextRadius;
    emit changed();
}

void Theme::setThemeSearchDirsForTest(const QStringList &dirs) {
    m_themeSearchDirs = dirs;
    refreshAvailableThemes();
    reloadColors();
    rearmWatcher();
}

QString Theme::formatThemeDisplayName(const QString &slug) {
    const QStringList parts = slug.split(QRegularExpression(QStringLiteral("[-_]+")), Qt::SkipEmptyParts);
    QStringList titled;
    titled.reserve(parts.size());
    for (const QString &p : parts) {
        if (p.isEmpty())
            continue;
        QString word = p.toLower();
        word[0] = word[0].toUpper();
        titled.push_back(word);
    }
    return titled.isEmpty() ? slug : titled.join(QLatin1Char(' '));
}

void Theme::refreshAvailableThemes() {
    QVector<ThemeOption> opts;

    auto readPreview = [&](const QString &path, QColor *bg, QColor *fg, QColor *accent, bool *light) -> bool {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text) || f.size() > 64 * 1024)
            return false;
        const QVariantMap parsed = parseColorsToml(QString::fromUtf8(f.readAll()));
        auto pick = [&](const QString &k, const QColor &fb) {
            const QColor c(parsed.value(k).toString());
            return c.isValid() ? c : fb;
        };
        *bg = pick(QStringLiteral("background"), QColor(QStringLiteral("#14151b")));
        *fg = pick(QStringLiteral("foreground"), QColor(QStringLiteral("#c8cedf")));
        *accent = pick(QStringLiteral("accent"), QColor(QStringLiteral("#7aa2f7")));
        const QString mode = parsed.value(QStringLiteral("mode")).toString().toLower();
        *light = (mode == QLatin1String("light")) || (mode.isEmpty() && relativeLuminance(*bg) > 0.5);
        return true;
    };

    // Built-in core choices
    QColor sysBg(QStringLiteral("#363336"));
    QColor sysFg(QStringLiteral("#e2dde0"));
    QColor sysAccent(QStringLiteral("#e2dde0"));
    bool sysLight = false;
    readPreview(m_themeFile, &sysBg, &sysFg, &sysAccent, &sysLight);
    opts.push_back({QStringLiteral("system"), {}, QStringLiteral("Follow Omarchy"), m_themeFile, sysBg, sysFg, sysAccent, sysLight, false});
    opts.push_back({QStringLiteral("t3-dark"), {}, QStringLiteral("T3 Code Dark"), {}, QColor(QStringLiteral("#0a0a0a")), QColor(QStringLiteral("#f5f5f5")), QColor(QStringLiteral("#346bf1")), false, false});
    opts.push_back({QStringLiteral("dark"), {}, QStringLiteral("Graphite Dark"), {}, QColor(QStringLiteral("#1c1c1e")), QColor(QStringLiteral("#e4e4e7")), QColor(QStringLiteral("#a1a1aa")), false, false});
    opts.push_back({QStringLiteral("light"), {}, QStringLiteral("Paper Light"), {}, QColor(QStringLiteral("#f5f5f7")), QColor(QStringLiteral("#1d1d1f")), QColor(QStringLiteral("#3f3f46")), true, false});
    opts.push_back({QStringLiteral("reui"), {}, QStringLiteral("ReUI Light"), {}, QColor(QStringLiteral("#ffffff")), QColor(QStringLiteral("#0a0a0a")), QColor(QStringLiteral("#171717")), true, false});
    opts.push_back({QStringLiteral("reui-dark"), {}, QStringLiteral("ReUI Dark"), {}, QColor(QStringLiteral("#0a0a0a")), QColor(QStringLiteral("#fafafa")), QColor(QStringLiteral("#e5e5e5")), false, false});

    // Installed Omarchy themes (user dir takes precedence over system dir).
    QSet<QString> seenSlugs;
    QVector<ThemeOption> omarchyOpts;
    for (const QString &baseDir : m_themeSearchDirs) {
        const QDir dir(baseDir);
        if (!dir.exists())
            continue;
        const QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &sub : subdirs) {
            const QString slug = sub.fileName();
            if (!isValidThemeSlug(slug) || seenSlugs.contains(slug))
                continue;
            const QString colorsPath = QDir(sub.absoluteFilePath()).filePath(QStringLiteral("colors.toml"));
            if (!QFileInfo::exists(colorsPath))
                continue;
            QColor bg, fg, accent;
            bool isLight = false;
            if (!readPreview(colorsPath, &bg, &fg, &accent, &isLight))
                continue;
            seenSlugs.insert(slug);
            omarchyOpts.push_back({
                QStringLiteral("omarchy:%1").arg(slug),
                slug,
                formatThemeDisplayName(slug),
                colorsPath,
                bg,
                fg,
                accent,
                isLight,
                true,
            });
        }
    }
    std::sort(omarchyOpts.begin(), omarchyOpts.end(), [](const ThemeOption &a, const ThemeOption &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    opts.append(omarchyOpts);

    m_themeOptions = std::move(opts);
    if (m_activeThemeId.startsWith(QLatin1String("omarchy:"))) {
        const bool stillPresent = std::any_of(m_themeOptions.cbegin(), m_themeOptions.cend(),
                                              [this](const ThemeOption &o) { return o.id == m_activeThemeId; });
        if (!stillPresent) {
            m_activeThemeId = QStringLiteral("system");
            m_activeThemeName = QStringLiteral("Follow Omarchy");
        }
    }
    m_availableThemesVariant.clear();
    m_availableThemesVariant.reserve(m_themeOptions.size());
    for (const ThemeOption &o : m_themeOptions) {
        m_availableThemesVariant.push_back(QVariantMap{
            {QStringLiteral("id"), o.id},
            {QStringLiteral("slug"), o.slug},
            {QStringLiteral("name"), o.name},
            {QStringLiteral("bg"), o.bg.name()},
            {QStringLiteral("fg"), o.fg.name()},
            {QStringLiteral("accent"), o.accent.name()},
            {QStringLiteral("light"), o.light},
            {QStringLiteral("isOmarchy"), o.isOmarchy},
        });
    }
    emit availableThemesChanged();
}

void Theme::setThemeSelection(const QString &themeId) {
    const QString cleaned = themeId.trimmed();
    QString nextId = QStringLiteral("system");
    QString nextName = QStringLiteral("Follow Omarchy");

    if (cleaned == QLatin1String("dark")) {
        nextId = QStringLiteral("dark");
        nextName = QStringLiteral("Graphite Dark");
    } else if (cleaned == QLatin1String("light")) {
        nextId = QStringLiteral("light");
        nextName = QStringLiteral("Paper Light");
    } else if (cleaned == QLatin1String("reui")) {
        nextId = QStringLiteral("reui");
        nextName = QStringLiteral("ReUI Light");
    } else if (cleaned == QLatin1String("reui-dark")) {
        nextId = QStringLiteral("reui-dark");
        nextName = QStringLiteral("ReUI Dark");
    } else if (cleaned == QLatin1String("t3-dark")) {
        nextId = QStringLiteral("t3-dark");
        nextName = QStringLiteral("T3 Code Dark");
    } else if (cleaned.startsWith(QLatin1String("omarchy:"))) {
        bool found = false;
        for (const ThemeOption &o : m_themeOptions) {
            if (o.id == cleaned) {
                nextId = o.id;
                nextName = o.name;
                found = true;
                break;
            }
        }
        if (!found) {
            nextId = QStringLiteral("system");
            nextName = QStringLiteral("Follow Omarchy");
        }
    }

    if (m_activeThemeId == nextId && m_activeThemeName == nextName)
        return;
    m_activeThemeId = nextId;
    m_activeThemeName = nextName;
    reloadColors();
    rearmWatcher();
}

bool Theme::applyThemeToSystem(const QString &themeId) {
    constexpr QLatin1String kPrefix("omarchy:");
    if (!themeId.startsWith(kPrefix))
        return false;
    const QString slug = themeId.mid(kPrefix.size());
    if (!isValidThemeSlug(slug))
        return false;

    bool found = false;
    for (const ThemeOption &o : m_themeOptions) {
        if (o.isOmarchy && o.slug == slug) {
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    QString exe;
    const QStringList candidates = {
        QStringLiteral("/usr/share/omarchy/bin/omarchy-theme-set"),
        QStringLiteral("/usr/bin/omarchy-theme-set"),
    };
    for (const QString &c : candidates) {
        const QFileInfo fi(c);
        if (fi.exists() && fi.isFile() && fi.isExecutable()) {
            exe = c;
            break;
        }
    }
    if (exe.isEmpty())
        exe = QStandardPaths::findExecutable(QStringLiteral("omarchy-theme-set"));
    if (exe.isEmpty())
        return false;

    return QProcess::startDetached(exe, {slug}, QDir::homePath());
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
            // Preserve the leading '#' of bare hex colors like #ff00aa while still
            // stripping a trailing inline comment (e.g. `background = #ff00aa # warm`).
            const qsizetype hash = val.indexOf(QLatin1Char('#'), 1);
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
    m_reui = false;
    m_t3 = false;
    m_frame = m_background;
    m_ring = blend(m_background, m_foreground, 0.45);
    m_accentSoft = blend(m_background, m_accent, m_light ? 0.10 : 0.14);
    m_accentBorder = blend(m_background, m_accent, m_light ? 0.28 : 0.34);
    m_warningSoft = blend(m_background, m_warning, m_light ? 0.10 : 0.12);
    m_warningBorder = blend(m_background, m_warning, m_light ? 0.30 : 0.36);
    applyGlassTokens(m_light, m_background, m_backgroundBottom, m_frame, m_surface,
                     m_surfaceElevated, m_keycap, m_pill, m_accentSoft, m_warningSoft,
                     m_selection, m_selectionHover);
    applyTinyTokens();
}

void Theme::applyTinyTokens() {
    const bool light = m_light;
    auto ramp = [light](int darkAlpha, int lightAlpha) {
        return light ? QColor(0, 0, 0, lightAlpha) : QColor(255, 255, 255, darkAlpha);
    };
    auto alpha = [](double value) { return static_cast<int>(std::lround(value * 255.0)); };

    // Tinycast's alpha ramp: dark stays the literal design; light inverts the ink.
    m_tinyScrim = light ? QColor(255, 255, 255, 140) : QColor(0, 0, 0, 102);
    m_tinyTextPrimary = light ? QColor(0, 0, 0, 255) : QColor(255, 255, 255, 255);
    m_tinyTextSecondary = ramp(alpha(0.60), alpha(0.60));
    m_tinyMenuSymbol = ramp(alpha(0.70), alpha(0.70));
    m_tinyTextTertiary = ramp(alpha(0.40), alpha(0.42));
    m_tinySelection = ramp(alpha(0.10), alpha(0.09));
    m_tinyHover = ramp(alpha(0.05), alpha(0.045));
    m_tinyMenuHover = ramp(alpha(0.10), alpha(0.09));
    m_tinySeparator = ramp(alpha(0.10), alpha(0.12));
    m_tinyControlSurface = ramp(alpha(0.10), alpha(0.08));
    m_tinyControlHover = ramp(alpha(0.16), alpha(0.14));
    m_tinyControlPressed = ramp(alpha(0.24), alpha(0.20));
    m_tinyControlBorder = ramp(alpha(0.20), alpha(0.18));
    m_tinyCardFill = ramp(alpha(0.05), alpha(0.04));
    m_tinyCardStroke = ramp(alpha(0.10), alpha(0.10));
    m_tinyIconPlaceholder = ramp(alpha(0.06), alpha(0.06));
    m_tinyEmojiCell = ramp(alpha(0.045), alpha(0.04));
    m_tinyEmojiHoverBorder = ramp(alpha(0.42), alpha(0.34));
    m_tinyEmojiSelectionBorder = ramp(alpha(0.92), alpha(0.72));
    m_tinyEmojiInnerBorder = light ? QColor(255, 255, 255, 184) : QColor(0, 0, 0, 184);
    m_tinyAccent = light ? QColor(QStringLiteral("#007aff")) : QColor(QStringLiteral("#0a84ff"));
    m_tinyDanger = light ? QColor(QStringLiteral("#ff3b30")) : QColor(QStringLiteral("#ff453a"));

    // Floating glass controls and in-window popovers need enough body to stay legible
    // without a compositor blur in software rendering.
    m_tinyGlassFill = light ? QColor(255, 255, 255, 205) : QColor(255, 255, 255, 42);
    m_tinyGlassBorder = light ? QColor(0, 0, 0, 30) : QColor(255, 255, 255, 54);
    m_tinyGlassHighlight = light ? QColor(255, 255, 255, 240) : QColor(255, 255, 255, 80);
    m_tinyMenuBackground = light ? QColor(250, 250, 250, 246) : QColor(38, 38, 38, 246);
    m_tinyMenuBorder = light ? QColor(0, 0, 0, 30) : QColor(255, 255, 255, 46);

    // Settings mirrors a native dark/light grouped settings window.
    m_tinySettingsBackground = light ? QColor(QStringLiteral("#f2f2f4")) : QColor(QStringLiteral("#1e1e1e"));
    m_tinySettingsSidebar = light ? QColor(QStringLiteral("#e9e9eb")) : QColor(QStringLiteral("#252525"));
    m_tinySettingsCard = light ? QColor(QStringLiteral("#ffffff")) : QColor(QStringLiteral("#262626"));
    m_tinySettingsCardStroke = light ? QColor(0, 0, 0, 22) : QColor(255, 255, 255, 18);
    m_tinySettingsSidebarSelection = light ? QColor(0, 0, 0, 26) : QColor(255, 255, 255, 42);
    m_tinySettingsRowHover = light ? QColor(0, 0, 0, 10) : QColor(255, 255, 255, 14);
    m_tinySettingsControl = light ? QColor(0, 0, 0, 16) : QColor(255, 255, 255, 26);
}

void Theme::applyReuiPalette(bool dark) {
    m_light = !dark;
    m_reui = true;
    m_t3 = false;

    if (!dark) {
        m_background = QColor(QStringLiteral("#ffffff"));
        m_backgroundBottom = QColor(QStringLiteral("#ffffff"));
        m_frame = QColor(QStringLiteral("#f5f5f5"));
        m_ring = QColor(QStringLiteral("#a1a1a1"));
        m_surface = QColor(QStringLiteral("#ffffff"));
        m_surfaceElevated = QColor(QStringLiteral("#ffffff"));
        m_keycap = QColor(QStringLiteral("#f5f5f5"));
        m_keycapBorder = QColor(0, 0, 0, 0);
        m_pill = QColor(QStringLiteral("#f5f5f5"));
        m_pillBorder = QColor(QStringLiteral("#e5e5e5"));
        m_foreground = QColor(QStringLiteral("#0a0a0a"));
        m_foregroundBright = QColor(QStringLiteral("#0a0a0a"));
        m_muted = QColor(QStringLiteral("#696969"));
        m_dim = QColor(QStringLiteral("#737373"));
        m_selection = QColor(QStringLiteral("#f5f5f5"));
        m_selectionHover = QColor(QStringLiteral("#fafafa"));
        m_border = QColor(QStringLiteral("#e5e5e5"));
        m_borderSubtle = QColor(QStringLiteral("#e5e5e5"));
        m_accent = QColor(QStringLiteral("#171717"));
        m_accentForeground = QColor(QStringLiteral("#fafafa"));
        m_accentSoft = QColor(QStringLiteral("#f5f5f5"));
        m_accentBorder = QColor(QStringLiteral("#e5e5e5"));
        m_warning = QColor(QStringLiteral("#a16207"));
        m_warningSoft = QColor(QStringLiteral("#fefce8"));
        m_warningBorder = QColor(QStringLiteral("#fde68a"));
        m_danger = QColor(QStringLiteral("#e40014"));
        m_blue = QColor(QStringLiteral("#696969"));
        m_cyan = QColor(QStringLiteral("#696969"));
        m_green = QColor(QStringLiteral("#696969"));
        m_magenta = QColor(QStringLiteral("#696969"));
        m_orange = m_warning;
        m_yellow = QColor(QStringLiteral("#696969"));
        m_colors = QVariantMap{
            {QStringLiteral("mode"), QStringLiteral("light")},
            {QStringLiteral("background"), QStringLiteral("#ffffff")},
            {QStringLiteral("foreground"), QStringLiteral("#0a0a0a")},
            {QStringLiteral("accent"), QStringLiteral("#171717")},
            {QStringLiteral("border"), QStringLiteral("#e5e5e5")},
            {QStringLiteral("muted"), QStringLiteral("#f5f5f5")},
            {QStringLiteral("ring"), QStringLiteral("#a1a1a1")},
        };
    } else {
        m_background = QColor(QStringLiteral("#0a0a0a"));
        m_backgroundBottom = QColor(QStringLiteral("#0a0a0a"));
        m_frame = QColor(QStringLiteral("#161616"));
        m_ring = QColor(QStringLiteral("#737373"));
        m_surface = QColor(QStringLiteral("#171717"));
        m_surfaceElevated = QColor(QStringLiteral("#262626"));
        m_keycap = QColor(QStringLiteral("#262626"));
        m_keycapBorder = QColor(0, 0, 0, 0);
        m_pill = QColor(QStringLiteral("#262626"));
        m_pillBorder = QColor(255, 255, 255, 26);
        m_foreground = QColor(QStringLiteral("#fafafa"));
        m_foregroundBright = QColor(QStringLiteral("#fafafa"));
        m_muted = QColor(QStringLiteral("#a1a1a1"));
        m_dim = QColor(QStringLiteral("#8a8a8a"));
        m_selection = QColor(QStringLiteral("#262626"));
        m_selectionHover = QColor(QStringLiteral("#161616"));
        m_border = QColor(255, 255, 255, 26);
        m_borderSubtle = QColor(255, 255, 255, 18);
        m_accent = QColor(QStringLiteral("#e5e5e5"));
        m_accentForeground = QColor(QStringLiteral("#171717"));
        m_accentSoft = QColor(QStringLiteral("#262626"));
        m_accentBorder = QColor(255, 255, 255, 38);
        m_warning = QColor(QStringLiteral("#facc15"));
        m_warningSoft = QColor(QStringLiteral("#2a2308"));
        m_warningBorder = QColor(QStringLiteral("#5c4a0b"));
        m_danger = QColor(QStringLiteral("#ff6568"));
        m_blue = QColor(QStringLiteral("#a1a1a1"));
        m_cyan = QColor(QStringLiteral("#a1a1a1"));
        m_green = QColor(QStringLiteral("#a1a1a1"));
        m_magenta = QColor(QStringLiteral("#a1a1a1"));
        m_orange = m_warning;
        m_yellow = QColor(QStringLiteral("#a1a1a1"));
        m_colors = QVariantMap{
            {QStringLiteral("mode"), QStringLiteral("dark")},
            {QStringLiteral("background"), QStringLiteral("#0a0a0a")},
            {QStringLiteral("foreground"), QStringLiteral("#fafafa")},
            {QStringLiteral("accent"), QStringLiteral("#e5e5e5")},
            {QStringLiteral("border"), QStringLiteral("#ffffff1a")},
            {QStringLiteral("muted"), QStringLiteral("#262626")},
            {QStringLiteral("ring"), QStringLiteral("#737373")},
        };
    }

    // Frost every palette so the compositor layer blur shows through uniformly.
    applyGlassTokens(m_light, m_background, m_backgroundBottom, m_frame, m_surface,
                     m_surfaceElevated, m_keycap, m_pill, m_accentSoft, m_warningSoft,
                     m_selection, m_selectionHover);
    applyTinyTokens();
    emit changed();
}

// T3 Code dark palette (packages/shared/src/themePalettes.ts T3_CODE_DARK_THEME_COLORS).
// Canvas #0a0a0a, sidebar/shell gutter #000000, card/input surfaces #111111/#1e1e1e,
// hairlines #191919/#141414, text #f5f5f5, muted #a3a3a3, placeholder #818181,
// and the T3 focus/action blue #346bf1.
void Theme::applyT3DarkPalette() {
    m_light = false;
    m_reui = true; // share the compact 4/6/8/10 radius profile with ReUI
    m_t3 = true;

    // Base T3 palette; applyGlassTokens adds the frosted alpha values.
    m_background = QColor(QStringLiteral("#0a0a0a"));
    m_backgroundBottom = QColor(QStringLiteral("#0a0a0a"));
    m_frame = QColor(QStringLiteral("#000000"));
    m_ring = QColor(QStringLiteral("#346bf1"));
    m_surface = QColor(QStringLiteral("#111111"));
    m_surfaceElevated = QColor(QStringLiteral("#1e1e1e"));
    m_keycap = QColor(QStringLiteral("#111111"));
    m_keycapBorder = QColor(QStringLiteral("#1e1e1e"));
    m_pill = QColor(QStringLiteral("#141414"));
    m_pillBorder = QColor(QStringLiteral("#262626"));
    m_foreground = QColor(QStringLiteral("#f5f5f5"));
    m_foregroundBright = QColor(QStringLiteral("#ffffff"));
    m_muted = QColor(QStringLiteral("#a3a3a3"));
    m_dim = QColor(QStringLiteral("#818181"));
    m_selection = QColor(QStringLiteral("#1a1b1b"));
    m_selectionHover = QColor(QStringLiteral("#131313"));
    m_border = QColor(QStringLiteral("#191919"));
    m_borderSubtle = QColor(QStringLiteral("#141414"));
    m_accent = QColor(QStringLiteral("#346bf1"));
    m_accentForeground = QColor(QStringLiteral("#ffffff"));
    m_accentSoft = QColor(QStringLiteral("#121b34"));
    m_accentBorder = QColor(QStringLiteral("#24345f"));
    m_warning = QColor(QStringLiteral("#ffb900"));
    m_warningSoft = QColor(QStringLiteral("#312108"));
    m_warningBorder = QColor(QStringLiteral("#5c4208"));
    m_danger = QColor(QStringLiteral("#ff6467"));
    m_blue = QColor(QStringLiteral("#818181"));
    m_cyan = QColor(QStringLiteral("#818181"));
    m_green = QColor(QStringLiteral("#818181"));
    m_magenta = QColor(QStringLiteral("#818181"));
    m_orange = m_warning;
    m_yellow = QColor(QStringLiteral("#818181"));
    m_colors = QVariantMap{
        {QStringLiteral("mode"), QStringLiteral("dark")},
        {QStringLiteral("background"), QStringLiteral("#0a0a0a")},
        {QStringLiteral("foreground"), QStringLiteral("#f5f5f5")},
        {QStringLiteral("accent"), QStringLiteral("#346bf1")},
        {QStringLiteral("border"), QStringLiteral("#191919")},
        {QStringLiteral("muted"), QStringLiteral("#111111")},
        {QStringLiteral("ring"), QStringLiteral("#346bf1")},
    };

    applyGlassTokens(false, m_background, m_backgroundBottom, m_frame, m_surface,
                     m_surfaceElevated, m_keycap, m_pill, m_accentSoft, m_warningSoft,
                     m_selection, m_selectionHover);
    applyTinyTokens();
    emit changed();
}

void Theme::reloadColors() {
    if (m_activeThemeId == QLatin1String("t3-dark")) {
        applyT3DarkPalette();
        return;
    }

    if (m_activeThemeId == QLatin1String("reui") || m_activeThemeId == QLatin1String("reui-dark")) {
        applyReuiPalette(m_activeThemeId == QLatin1String("reui-dark"));
        return;
    }

    if (m_activeThemeId == QLatin1String("dark")) {
        QVariantMap parsed;
        parsed.insert(QStringLiteral("mode"), QStringLiteral("dark"));
        parsed.insert(QStringLiteral("background"), QStringLiteral("#1c1c1e"));
        parsed.insert(QStringLiteral("darker_background"), QStringLiteral("#141416"));
        parsed.insert(QStringLiteral("foreground"), QStringLiteral("#e4e4e7"));
        parsed.insert(QStringLiteral("bright_foreground"), QStringLiteral("#f7f7f8"));
        parsed.insert(QStringLiteral("accent"), QStringLiteral("#d4d4d8"));
        parsed.insert(QStringLiteral("selection"), QStringLiteral("#2c2c30"));
        applyPalette(parsed, QColor(QStringLiteral("#1c1c1e")), QColor(QStringLiteral("#e4e4e7")), QColor(QStringLiteral("#d4d4d8")), true, false);
        return;
    }

    if (m_activeThemeId == QLatin1String("light")) {
        QVariantMap parsed;
        parsed.insert(QStringLiteral("mode"), QStringLiteral("light"));
        parsed.insert(QStringLiteral("background"), QStringLiteral("#f5f5f7"));
        parsed.insert(QStringLiteral("darker_background"), QStringLiteral("#e8e8ed"));
        parsed.insert(QStringLiteral("foreground"), QStringLiteral("#1d1d1f"));
        parsed.insert(QStringLiteral("bright_foreground"), QStringLiteral("#0a0a0c"));
        parsed.insert(QStringLiteral("accent"), QStringLiteral("#2c2c30"));
        parsed.insert(QStringLiteral("selection"), QStringLiteral("#e2e2e8"));
        applyPalette(parsed, QColor(QStringLiteral("#f5f5f7")), QColor(QStringLiteral("#1d1d1f")), QColor(QStringLiteral("#2c2c30")), true, true);
        return;
    }

    QFile file(activeColorsPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        applyDerivedDefaults();
        emit changed();
        return;
    }

    const QVariantMap parsed = parseColorsToml(QString::fromUtf8(file.readAll()));
    applyPalette(parsed, QColor(QStringLiteral("#14151b")), QColor(QStringLiteral("#c8cedf")), QColor(QStringLiteral("#7aa2f7")));
}

QString Theme::activeColorsPath() const {
    if (m_activeThemeId.startsWith(QLatin1String("omarchy:"))) {
        for (const ThemeOption &o : m_themeOptions) {
            if (o.id == m_activeThemeId && !o.colorsPath.isEmpty())
                return o.colorsPath;
        }
    }
    return m_themeFile;
}

void Theme::applyPalette(const QVariantMap &parsed,
                         const QColor &fallbackBg,
                         const QColor &fallbackFg,
                         const QColor &fallbackAccent,
                         bool forceLightValid,
                         bool forceLight) {
    auto readColor = [&](const QString &key, const QColor &fallback) -> QColor {
        const QString s = parsed.value(key).toString();
        if (s.isEmpty())
            return fallback;
        QColor c(s);
        return c.isValid() ? c : fallback;
    };

    const QColor bg = readColor(QStringLiteral("background"), fallbackBg);
    const QColor fg = readColor(QStringLiteral("foreground"), fallbackFg);
    const QColor accent = readColor(QStringLiteral("accent"), fallbackAccent);
    const QString mode = parsed.value(QStringLiteral("mode")).toString().toLower();
    const bool isLight = forceLightValid
        ? forceLight
        : ((mode == QStringLiteral("light")) || (mode.isEmpty() && relativeLuminance(bg) > 0.5));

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
    m_reui = false;
    m_t3 = false;
    m_background = bg;
    m_backgroundBottom = bgBottom;
    m_frame = bg;
    m_ring = blend(bg, fg, isLight ? 0.45 : 0.5);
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

    applyGlassTokens(isLight, m_background, m_backgroundBottom, m_frame, m_surface,
                     m_surfaceElevated, m_keycap, m_pill, m_accentSoft, m_warningSoft,
                     m_selection, m_selectionHover);
    applyTinyTokens();

    emit changed();
}

void Theme::rearmWatcher() {
    const QStringList files = m_watcher.files();
    if (!files.isEmpty())
        m_watcher.removePaths(files);
    const QStringList dirs = m_watcher.directories();
    if (!dirs.isEmpty())
        m_watcher.removePaths(dirs);

    const QFileInfo info(activeColorsPath());
    if (info.exists())
        m_watcher.addPath(info.absoluteFilePath());

    // Watch the nearest existing ancestor AND one directory higher so atomic symlink
    // swaps of `current/theme` (how Omarchy switches themes) always trigger reload.
    QDir dir = info.dir();
    while (!dir.exists() && dir.cdUp()) {
    }
    if (dir.exists()) {
        m_watcher.addPath(dir.absolutePath());
        QDir parent = dir;
        if (parent.cdUp() && parent.exists() && parent.absolutePath() != dir.absolutePath())
            m_watcher.addPath(parent.absolutePath());
    }

    // Watch installed theme roots so theme additions/removals refresh the picker.
    for (const QString &themeDir : m_themeSearchDirs) {
        const QFileInfo dirInfo(themeDir);
        if (dirInfo.exists() && dirInfo.isDir())
            m_watcher.addPath(dirInfo.absoluteFilePath());
    }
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
            const int r = doc.object().value(QStringLiteral("int")).toInt(m_hyprlandRadius);
            if (r >= 0 && r <= 24 && r != m_hyprlandRadius) {
                m_hyprlandRadius = r;
                if (m_radiusOverride < 0 && m_radius != r) {
                    m_radius = r;
                    emit changed();
                }
            }
        });
    }
    m_hyprProc->start(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
}
