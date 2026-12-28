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
    QString id;          // "tinyspot", "system", "dark", "light", "reui", "reui-dark", "t3-dark", or "omarchy:<slug>"
    QString slug;        // directory name for omarchy themes
    QString name;        // display label
    QString colorsPath;  // path to colors.toml when file-backed
    QColor bg;
    QColor fg;
    QColor accent;
    bool light = false;
    bool isOmarchy = false;
    QVariantMap preview; // resolved semantic preview colors for theme tiles
};

struct ThemePaletteSeed {
    bool light = false;
    QColor background;
    QColor surface;
    QColor surfaceElevated;
    QColor foreground;
    QColor muted;
    QColor dim;
    QColor accent;
    QColor border;
    QColor warning;
    QColor danger;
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
    Q_PROPERTY(QString appearanceMode READ appearanceMode NOTIFY changed)
    Q_PROPERTY(QString surfaceMode READ surfaceMode NOTIFY changed)
    Q_PROPERTY(bool supportsAppearance READ supportsAppearance NOTIFY changed)

    // App-facing theme tokens. These are resolved for the active theme, its
    // light/dark appearance and the global surface mode (frosted or solid).
    Q_PROPERTY(QColor uiPanelFill READ uiPanelFill NOTIFY changed)
    Q_PROPERTY(QColor uiPanelStroke READ uiPanelStroke NOTIFY changed)
    Q_PROPERTY(QColor uiFooterFill READ uiFooterFill NOTIFY changed)
    Q_PROPERTY(QColor uiSettingsBackground READ uiSettingsBackground NOTIFY changed)
    Q_PROPERTY(QColor uiSettingsSidebar READ uiSettingsSidebar NOTIFY changed)
    Q_PROPERTY(QColor uiSettingsCard READ uiSettingsCard NOTIFY changed)
    Q_PROPERTY(QColor uiSettingsCardBorder READ uiSettingsCardBorder NOTIFY changed)
    Q_PROPERTY(QColor uiCardFill READ uiCardFill NOTIFY changed)
    Q_PROPERTY(QColor uiCardStroke READ uiCardStroke NOTIFY changed)
    Q_PROPERTY(QColor uiPopoverBackground READ uiPopoverBackground NOTIFY changed)
    Q_PROPERTY(QColor uiPopoverBorder READ uiPopoverBorder NOTIFY changed)
    Q_PROPERTY(QColor uiControlSurface READ uiControlSurface NOTIFY changed)
    Q_PROPERTY(QColor uiControlHover READ uiControlHover NOTIFY changed)
    Q_PROPERTY(QColor uiControlPressed READ uiControlPressed NOTIFY changed)
    Q_PROPERTY(QColor uiControlBorder READ uiControlBorder NOTIFY changed)
    Q_PROPERTY(QColor uiRowHover READ uiRowHover NOTIFY changed)
    Q_PROPERTY(QColor uiRowSelected READ uiRowSelected NOTIFY changed)
    Q_PROPERTY(QColor uiRowSelectedHover READ uiRowSelectedHover NOTIFY changed)
    Q_PROPERTY(QColor uiSeparator READ uiSeparator NOTIFY changed)
    Q_PROPERTY(QColor uiSidebarSelection READ uiSidebarSelection NOTIFY changed)
    Q_PROPERTY(QColor uiMenuHover READ uiMenuHover NOTIFY changed)
    Q_PROPERTY(QColor uiMenuSymbol READ uiMenuSymbol NOTIFY changed)
    Q_PROPERTY(QColor uiEmojiCell READ uiEmojiCell NOTIFY changed)
    Q_PROPERTY(QColor uiEmojiHoverBorder READ uiEmojiHoverBorder NOTIFY changed)
    Q_PROPERTY(QColor uiEmojiSelectionBorder READ uiEmojiSelectionBorder NOTIFY changed)
    Q_PROPERTY(QColor uiEmojiInnerBorder READ uiEmojiInnerBorder NOTIFY changed)
    Q_PROPERTY(QColor uiIconPlaceholder READ uiIconPlaceholder NOTIFY changed)
    Q_PROPERTY(QColor uiTextPrimary READ uiTextPrimary NOTIFY changed)
    Q_PROPERTY(QColor uiTextSecondary READ uiTextSecondary NOTIFY changed)
    Q_PROPERTY(QColor uiTextTertiary READ uiTextTertiary NOTIFY changed)
    Q_PROPERTY(QColor uiAccent READ uiAccent NOTIFY changed)
    Q_PROPERTY(QColor uiOnAccent READ uiOnAccent NOTIFY changed)
    Q_PROPERTY(QColor uiAccentSoft READ uiAccentSoft NOTIFY changed)
    Q_PROPERTY(QColor uiWarning READ uiWarning NOTIFY changed)
    Q_PROPERTY(QColor uiWarningSoft READ uiWarningSoft NOTIFY changed)
    Q_PROPERTY(QColor uiWarningBorder READ uiWarningBorder NOTIFY changed)
    Q_PROPERTY(QColor uiDanger READ uiDanger NOTIFY changed)
    Q_PROPERTY(QColor uiDangerSoft READ uiDangerSoft NOTIFY changed)
    Q_PROPERTY(QColor uiSuccess READ uiSuccess NOTIFY changed)
    Q_PROPERTY(QColor uiSuccessSoft READ uiSuccessSoft NOTIFY changed)
    Q_PROPERTY(QColor uiSuccessBorder READ uiSuccessBorder NOTIFY changed)

    // Tinycast palette: monochrome alpha-ramp tokens over the compositor blur.
    Q_PROPERTY(QColor tinyScrim READ tinyScrim NOTIFY changed)
    Q_PROPERTY(QColor tinyTextPrimary READ tinyTextPrimary NOTIFY changed)
    Q_PROPERTY(QColor tinyTextSecondary READ tinyTextSecondary NOTIFY changed)
    Q_PROPERTY(QColor tinyMenuSymbol READ tinyMenuSymbol NOTIFY changed)
    Q_PROPERTY(QColor tinyTextTertiary READ tinyTextTertiary NOTIFY changed)
    Q_PROPERTY(QColor tinySelection READ tinySelection NOTIFY changed)
    Q_PROPERTY(QColor tinyHover READ tinyHover NOTIFY changed)
    Q_PROPERTY(QColor tinyMenuHover READ tinyMenuHover NOTIFY changed)
    Q_PROPERTY(QColor tinySeparator READ tinySeparator NOTIFY changed)
    Q_PROPERTY(QColor tinyControlSurface READ tinyControlSurface NOTIFY changed)
    Q_PROPERTY(QColor tinyControlHover READ tinyControlHover NOTIFY changed)
    Q_PROPERTY(QColor tinyControlPressed READ tinyControlPressed NOTIFY changed)
    Q_PROPERTY(QColor tinyControlBorder READ tinyControlBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyCardFill READ tinyCardFill NOTIFY changed)
    Q_PROPERTY(QColor tinyCardStroke READ tinyCardStroke NOTIFY changed)
    Q_PROPERTY(QColor tinyIconPlaceholder READ tinyIconPlaceholder NOTIFY changed)
    Q_PROPERTY(QColor tinyGlassFill READ tinyGlassFill NOTIFY changed)
    Q_PROPERTY(QColor tinyGlassBorder READ tinyGlassBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyGlassHighlight READ tinyGlassHighlight NOTIFY changed)
    Q_PROPERTY(QColor tinyMenuBackground READ tinyMenuBackground NOTIFY changed)
    Q_PROPERTY(QColor tinyMenuBorder READ tinyMenuBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyEmojiCell READ tinyEmojiCell NOTIFY changed)
    Q_PROPERTY(QColor tinyEmojiHoverBorder READ tinyEmojiHoverBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyEmojiSelectionBorder READ tinyEmojiSelectionBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyEmojiInnerBorder READ tinyEmojiInnerBorder NOTIFY changed)
    Q_PROPERTY(QColor tinyAccent READ tinyAccent NOTIFY changed)
    Q_PROPERTY(QColor tinyDanger READ tinyDanger NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsBackground READ tinySettingsBackground NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsSidebar READ tinySettingsSidebar NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsCard READ tinySettingsCard NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsCardStroke READ tinySettingsCardStroke NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsSidebarSelection READ tinySettingsSidebarSelection NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsRowHover READ tinySettingsRowHover NOTIFY changed)
    Q_PROPERTY(QColor tinySettingsControl READ tinySettingsControl NOTIFY changed)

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
    QString appearanceMode() const { return m_appearanceMode; }
    QString surfaceMode() const { return m_surfaceMode; }
    bool supportsAppearance() const { return m_activeThemeId == QLatin1String("tinyspot"); }

    QColor uiPanelFill() const { return m_uiPanelFill; }
    QColor uiPanelStroke() const { return m_uiPanelStroke; }
    QColor uiFooterFill() const { return m_uiFooterFill; }
    QColor uiSettingsBackground() const { return m_uiSettingsBackground; }
    QColor uiSettingsSidebar() const { return m_uiSettingsSidebar; }
    QColor uiSettingsCard() const { return m_uiSettingsCard; }
    QColor uiSettingsCardBorder() const { return m_uiSettingsCardBorder; }
    QColor uiCardFill() const { return m_uiCardFill; }
    QColor uiCardStroke() const { return m_uiCardStroke; }
    QColor uiPopoverBackground() const { return m_uiPopoverBackground; }
    QColor uiPopoverBorder() const { return m_uiPopoverBorder; }
    QColor uiControlSurface() const { return m_uiControlSurface; }
    QColor uiControlHover() const { return m_uiControlHover; }
    QColor uiControlPressed() const { return m_uiControlPressed; }
    QColor uiControlBorder() const { return m_uiControlBorder; }
    QColor uiRowHover() const { return m_uiRowHover; }
    QColor uiRowSelected() const { return m_uiRowSelected; }
    QColor uiRowSelectedHover() const { return m_uiRowSelectedHover; }
    QColor uiSeparator() const { return m_uiSeparator; }
    QColor uiSidebarSelection() const { return m_uiSidebarSelection; }
    QColor uiMenuHover() const { return m_uiMenuHover; }
    QColor uiMenuSymbol() const { return m_uiMenuSymbol; }
    QColor uiEmojiCell() const { return m_uiEmojiCell; }
    QColor uiEmojiHoverBorder() const { return m_uiEmojiHoverBorder; }
    QColor uiEmojiSelectionBorder() const { return m_uiEmojiSelectionBorder; }
    QColor uiEmojiInnerBorder() const { return m_uiEmojiInnerBorder; }
    QColor uiIconPlaceholder() const { return m_uiIconPlaceholder; }
    QColor uiTextPrimary() const { return m_uiTextPrimary; }
    QColor uiTextSecondary() const { return m_uiTextSecondary; }
    QColor uiTextTertiary() const { return m_uiTextTertiary; }
    QColor uiAccent() const { return m_uiAccent; }
    QColor uiOnAccent() const { return m_uiOnAccent; }
    QColor uiAccentSoft() const { return m_uiAccentSoft; }
    QColor uiWarning() const { return m_uiWarning; }
    QColor uiWarningSoft() const { return m_uiWarningSoft; }
    QColor uiWarningBorder() const { return m_uiWarningBorder; }
    QColor uiDanger() const { return m_uiDanger; }
    QColor uiDangerSoft() const { return m_uiDangerSoft; }
    QColor uiSuccess() const { return m_uiSuccess; }
    QColor uiSuccessSoft() const { return m_uiSuccessSoft; }
    QColor uiSuccessBorder() const { return m_uiSuccessBorder; }

    QColor tinyScrim() const { return m_tinyScrim; }
    QColor tinyTextPrimary() const { return m_tinyTextPrimary; }
    QColor tinyTextSecondary() const { return m_tinyTextSecondary; }
    QColor tinyMenuSymbol() const { return m_tinyMenuSymbol; }
    QColor tinyTextTertiary() const { return m_tinyTextTertiary; }
    QColor tinySelection() const { return m_tinySelection; }
    QColor tinyHover() const { return m_tinyHover; }
    QColor tinyMenuHover() const { return m_tinyMenuHover; }
    QColor tinySeparator() const { return m_tinySeparator; }
    QColor tinyControlSurface() const { return m_tinyControlSurface; }
    QColor tinyControlHover() const { return m_tinyControlHover; }
    QColor tinyControlPressed() const { return m_tinyControlPressed; }
    QColor tinyControlBorder() const { return m_tinyControlBorder; }
    QColor tinyCardFill() const { return m_tinyCardFill; }
    QColor tinyCardStroke() const { return m_tinyCardStroke; }
    QColor tinyIconPlaceholder() const { return m_tinyIconPlaceholder; }
    QColor tinyGlassFill() const { return m_tinyGlassFill; }
    QColor tinyGlassBorder() const { return m_tinyGlassBorder; }
    QColor tinyGlassHighlight() const { return m_tinyGlassHighlight; }
    QColor tinyMenuBackground() const { return m_tinyMenuBackground; }
    QColor tinyMenuBorder() const { return m_tinyMenuBorder; }
    QColor tinyEmojiCell() const { return m_tinyEmojiCell; }
    QColor tinyEmojiHoverBorder() const { return m_tinyEmojiHoverBorder; }
    QColor tinyEmojiSelectionBorder() const { return m_tinyEmojiSelectionBorder; }
    QColor tinyEmojiInnerBorder() const { return m_tinyEmojiInnerBorder; }
    QColor tinyAccent() const { return m_tinyAccent; }
    QColor tinyDanger() const { return m_tinyDanger; }
    QColor tinySettingsBackground() const { return m_tinySettingsBackground; }
    QColor tinySettingsSidebar() const { return m_tinySettingsSidebar; }
    QColor tinySettingsCard() const { return m_tinySettingsCard; }
    QColor tinySettingsCardStroke() const { return m_tinySettingsCardStroke; }
    QColor tinySettingsSidebarSelection() const { return m_tinySettingsSidebarSelection; }
    QColor tinySettingsRowHover() const { return m_tinySettingsRowHover; }
    QColor tinySettingsControl() const { return m_tinySettingsControl; }

    Q_INVOKABLE void setThemeSelection(const QString &themeId);
    Q_INVOKABLE void setAppearanceMode(const QString &mode);
    Q_INVOKABLE void setSurfaceMode(const QString &mode);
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
    void applyTinyTokens();
    void applySemanticTokens();
    void applyTinySpotPalette(bool dark);
    void applyReuiPalette(bool dark);
    void applyT3DarkPalette();
    void applyPalette(const QVariantMap &parsed, const QColor &fallbackBg, const QColor &fallbackFg, const QColor &fallbackAccent, bool forceLightValid = false, bool forceLight = false);
    void applyDerivedDefaults();
    bool tinyspotIsLight() const;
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
    QString m_appearanceMode{QStringLiteral("dark")};
    QString m_surfaceMode{QStringLiteral("frosted")};
    ThemePaletteSeed m_seed;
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

    QColor m_tinyScrim;
    QColor m_tinyTextPrimary;
    QColor m_tinyTextSecondary;
    QColor m_tinyMenuSymbol;
    QColor m_tinyTextTertiary;
    QColor m_tinySelection;
    QColor m_tinyHover;
    QColor m_tinyMenuHover;
    QColor m_tinySeparator;
    QColor m_tinyControlSurface;
    QColor m_tinyControlHover;
    QColor m_tinyControlPressed;
    QColor m_tinyControlBorder;
    QColor m_tinyCardFill;
    QColor m_tinyCardStroke;
    QColor m_tinyIconPlaceholder;
    QColor m_tinyGlassFill;
    QColor m_tinyGlassBorder;
    QColor m_tinyGlassHighlight;
    QColor m_tinyMenuBackground;
    QColor m_tinyMenuBorder;
    QColor m_tinyEmojiCell;
    QColor m_tinyEmojiHoverBorder;
    QColor m_tinyEmojiSelectionBorder;
    QColor m_tinyEmojiInnerBorder;
    QColor m_tinyAccent;
    QColor m_tinyDanger;
    QColor m_tinySettingsBackground;
    QColor m_tinySettingsSidebar;
    QColor m_tinySettingsCard;
    QColor m_tinySettingsCardStroke;
    QColor m_tinySettingsSidebarSelection;
    QColor m_tinySettingsRowHover;
    QColor m_tinySettingsControl;

    QColor m_uiPanelFill;
    QColor m_uiPanelStroke;
    QColor m_uiFooterFill;
    QColor m_uiSettingsBackground;
    QColor m_uiSettingsSidebar;
    QColor m_uiSettingsCard;
    QColor m_uiSettingsCardBorder;
    QColor m_uiCardFill;
    QColor m_uiCardStroke;
    QColor m_uiPopoverBackground;
    QColor m_uiPopoverBorder;
    QColor m_uiControlSurface;
    QColor m_uiControlHover;
    QColor m_uiControlPressed;
    QColor m_uiControlBorder;
    QColor m_uiRowHover;
    QColor m_uiRowSelected;
    QColor m_uiRowSelectedHover;
    QColor m_uiSeparator;
    QColor m_uiSidebarSelection;
    QColor m_uiMenuHover;
    QColor m_uiMenuSymbol;
    QColor m_uiEmojiCell;
    QColor m_uiEmojiHoverBorder;
    QColor m_uiEmojiSelectionBorder;
    QColor m_uiEmojiInnerBorder;
    QColor m_uiIconPlaceholder;
    QColor m_uiTextPrimary;
    QColor m_uiTextSecondary;
    QColor m_uiTextTertiary;
    QColor m_uiAccent;
    QColor m_uiOnAccent;
    QColor m_uiAccentSoft;
    QColor m_uiWarning;
    QColor m_uiWarningSoft;
    QColor m_uiWarningBorder;
    QColor m_uiDanger;
    QColor m_uiDangerSoft;
    QColor m_uiSuccess;
    QColor m_uiSuccessSoft;
    QColor m_uiSuccessBorder;
};
