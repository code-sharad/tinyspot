#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

struct ThemeOption {
    QString id;          // "system", "dark", "light", "reui", "reui-dark", "t3-dark", or "omarchy:<slug>"
    QString slug;        // directory name for omarchy themes
    QString name;        // display label
    QString colorsPath;  // path to colors.toml when file-backed
    QColor bg;
    QColor fg;
    QColor accent;
    bool light = false;
    bool isOmarchy = false;
};

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY changed)
    Q_PROPERTY(QColor accentBorder READ accentBorder NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor backgroundBottom READ backgroundBottom NOTIFY changed)
    Q_PROPERTY(QColor frame READ frame NOTIFY changed)
    Q_PROPERTY(QColor ring READ ring NOTIFY changed)
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)
    Q_PROPERTY(QColor surfaceElevated READ surfaceElevated NOTIFY changed)
    Q_PROPERTY(QColor keycap READ keycap NOTIFY changed)
    Q_PROPERTY(QColor keycapBorder READ keycapBorder NOTIFY changed)
    Q_PROPERTY(QColor pill READ pill NOTIFY changed)
    Q_PROPERTY(QColor pillBorder READ pillBorder NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor foregroundBright READ foregroundBright NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)
    Q_PROPERTY(QColor dim READ dim NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QColor selectionHover READ selectionHover NOTIFY changed)
    Q_PROPERTY(QColor border READ border NOTIFY changed)
    Q_PROPERTY(QColor borderSubtle READ borderSubtle NOTIFY changed)
    Q_PROPERTY(QColor warning READ warning NOTIFY changed)
    Q_PROPERTY(QColor warningSoft READ warningSoft NOTIFY changed)
    Q_PROPERTY(QColor warningBorder READ warningBorder NOTIFY changed)
    Q_PROPERTY(QColor danger READ danger NOTIFY changed)
    Q_PROPERTY(QColor blue READ blue NOTIFY changed)
    Q_PROPERTY(QColor cyan READ cyan NOTIFY changed)
    Q_PROPERTY(QColor green READ green NOTIFY changed)
    Q_PROPERTY(QColor magenta READ magenta NOTIFY changed)
    Q_PROPERTY(QColor orange READ orange NOTIFY changed)
    Q_PROPERTY(QColor yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QString uiFontFamily READ uiFontFamily CONSTANT)
    Q_PROPERTY(QString monoFontFamily READ monoFontFamily CONSTANT)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int radiusOverride READ radiusOverride NOTIFY changed)
    Q_PROPERTY(QString activeThemeId READ activeThemeId NOTIFY changed)
    Q_PROPERTY(QString activeThemeName READ activeThemeName NOTIFY changed)
    Q_PROPERTY(bool reui READ reui NOTIFY changed)
    Q_PROPERTY(bool t3 READ t3 NOTIFY changed)
    Q_PROPERTY(QVariantList availableThemes READ availableThemes NOTIFY availableThemesChanged)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)

public:
    explicit Theme(const QString &themeFileOverride = {}, QObject *parent = nullptr);
    ~Theme() override;

    QColor accent() const { return m_accent; }
    QColor accentForeground() const { return m_accentForeground; }
    QColor accentSoft() const { return m_accentSoft; }
    QColor accentBorder() const { return m_accentBorder; }
    QColor background() const { return m_background; }
    QColor backgroundBottom() const { return m_backgroundBottom; }
    QColor frame() const { return m_frame; }
    QColor ring() const { return m_ring; }
    QColor surface() const { return m_surface; }
    QColor surfaceElevated() const { return m_surfaceElevated; }
    QColor keycap() const { return m_keycap; }
    QColor keycapBorder() const { return m_keycapBorder; }
    QColor pill() const { return m_pill; }
    QColor pillBorder() const { return m_pillBorder; }
    QColor foreground() const { return m_foreground; }
    QColor foregroundBright() const { return m_foregroundBright; }
    QColor muted() const { return m_muted; }
    QColor dim() const { return m_dim; }
    QColor selection() const { return m_selection; }
    QColor selectionHover() const { return m_selectionHover; }
    QColor border() const { return m_border; }
    QColor borderSubtle() const { return m_borderSubtle; }
    QColor warning() const { return m_warning; }
    QColor warningSoft() const { return m_warningSoft; }
    QColor warningBorder() const { return m_warningBorder; }
    QColor danger() const { return m_danger; }
    QColor blue() const { return m_blue; }
    QColor cyan() const { return m_cyan; }
    QColor green() const { return m_green; }
    QColor magenta() const { return m_magenta; }
    QColor orange() const { return m_orange; }
    QColor yellow() const { return m_yellow; }
    QString uiFontFamily() const { return m_uiFontFamily; }
    QString monoFontFamily() const { return m_monoFontFamily; }
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    int radiusOverride() const { return m_radiusOverride; }
    QString activeThemeId() const { return m_activeThemeId; }
    QString activeThemeName() const { return m_activeThemeName; }
    bool reui() const { return m_reui; }
    bool t3() const { return m_t3; }
    QVariantList availableThemes() const { return m_availableThemesVariant; }
    QVariantMap colors() const { return m_colors; }

    Q_INVOKABLE void setThemeSelection(const QString &themeId);
    Q_INVOKABLE void setRadiusOverride(int r);
    Q_INVOKABLE void refreshAvailableThemes();
    Q_INVOKABLE bool applyThemeToSystem(const QString &themeId);

    void setRadiusForPreview(int r);
    void setThemeSearchDirsForTest(const QStringList &dirs);

    static QVariantMap parseColorsToml(const QString &content);

signals:
    void changed();
    void availableThemesChanged();

private:
    void reloadColors();
    void applyReuiPalette(bool dark);
    void applyT3DarkPalette();
    void applyPalette(const QVariantMap &parsed, const QColor &fallbackBg, const QColor &fallbackFg, const QColor &fallbackAccent, bool forceLightValid = false, bool forceLight = false);
    void applyDerivedDefaults();
    QString activeColorsPath() const;
    void rearmWatcher();
    void connectHyprlandSocket();
    void refreshHyprlandRounding();
    static QString formatThemeDisplayName(const QString &slug);
    static QColor contrastInk(const QColor &bg);
    static QColor blend(const QColor &a, const QColor &b, double t);
    static QColor ensureContrast(const QColor &fg, const QColor &bg, double minRatio);
    static double contrastRatio(const QColor &a, const QColor &b);

    QString m_themeFile;
    QStringList m_themeSearchDirs;
    QVector<ThemeOption> m_themeOptions;
    QVariantList m_availableThemesVariant;
    QString m_activeThemeId{QStringLiteral("system")};
    QString m_activeThemeName{QStringLiteral("Follow Omarchy")};
    int m_radiusOverride = -1;
    int m_hyprlandRadius = 12;
    QFileSystemWatcher m_watcher;
    QLocalSocket *m_hyprSocket = nullptr;
    QProcess *m_hyprProc = nullptr;
    QByteArray m_hyprBuffer;

    QString m_uiFontFamily;
    QString m_monoFontFamily{QStringLiteral("monospace")};

    QColor m_accent{QStringLiteral("#e2dde0")};
    QColor m_accentForeground{QStringLiteral("#262426")};
    QColor m_accentSoft;
    QColor m_accentBorder;
    QColor m_background{QStringLiteral("#363336")};
    QColor m_backgroundBottom{QStringLiteral("#2d2b2e")};
    QColor m_frame{QStringLiteral("#363336")};
    QColor m_ring{QStringLiteral("#8f898d")};
    QColor m_surface{QStringLiteral("#312e31")};
    QColor m_surfaceElevated{QStringLiteral("#464145")};
    QColor m_keycap{QStringLiteral("#2c292c")};
    QColor m_keycapBorder{QStringLiteral("#4b464a")};
    QColor m_pill{QStringLiteral("#514b50")};
    QColor m_pillBorder{QStringLiteral("#625b60")};
    QColor m_foreground{QStringLiteral("#e2dde0")};
    QColor m_foregroundBright{QStringLiteral("#f5f2f4")};
    QColor m_muted{QStringLiteral("#aca6aa")};
    QColor m_dim{QStringLiteral("#878186")};
    QColor m_selection{QStringLiteral("#464246")};
    QColor m_selectionHover{QStringLiteral("#3e3a3e")};
    QColor m_border{QStringLiteral("#5c565b")};
    QColor m_borderSubtle{QStringLiteral("#484347")};
    QColor m_warning{QStringLiteral("#d8b68c")};
    QColor m_warningSoft;
    QColor m_warningBorder;
    QColor m_danger{QStringLiteral("#df8e96")};
    QColor m_blue{QStringLiteral("#a8a2a6")};
    QColor m_cyan{QStringLiteral("#a8a2a6")};
    QColor m_green{QStringLiteral("#a8a2a6")};
    QColor m_magenta{QStringLiteral("#a8a2a6")};
    QColor m_orange{QStringLiteral("#d8b68c")};
    QColor m_yellow{QStringLiteral("#a8a2a6")};
    bool m_light = false;
    bool m_reui = false;
    bool m_t3 = false;
    int m_radius = 12;
    QVariantMap m_colors;
};
