#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

// Manages per-user desktop setup owned by TinySpot: the TinySpot shortcut line
// in hypr/bindings.lua and launch-at-login in hypr/autostart.lua (falling back
// to $XDG_CONFIG_HOME/autostart/tinyspot.desktop when autostart.lua is absent).
// Only TinySpot-managed lines/files are edited; conflicts with other bindings
// are reported instead of overwritten.
class DesktopIntegration : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString shortcut READ shortcut NOTIFY shortcutChanged)
    Q_PROPERTY(QString shortcutDisplay READ shortcutDisplay NOTIFY shortcutChanged)
    Q_PROPERTY(bool launchAtLogin READ launchAtLogin NOTIFY launchAtLoginChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool autostartAvailable READ autostartAvailable NOTIFY autostartAvailableChanged)
    Q_PROPERTY(bool usingXdgAutostart READ usingXdgAutostart NOTIFY usingXdgAutostartChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit DesktopIntegration(QObject *parent = nullptr);

    QString shortcut() const { return m_shortcut; }
    QString shortcutDisplay() const;
    bool launchAtLogin() const { return m_launchAtLogin; }
    bool available() const { return m_available; }
    bool autostartAvailable() const { return m_autostartAvailable; }
    bool usingXdgAutostart() const { return m_usingXdgAutostart; }
    QString lastError() const { return m_lastError; }

    void setConfigDirForTest(const QString &dir);
    void setBinaryPathForTest(const QString &path);
    void setSkipHyprctlForTest(bool skip);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString shortcutOwner(const QString &combo) const;
    Q_INVOKABLE bool applyShortcut(const QString &combo);
    Q_INVOKABLE bool setLaunchAtLogin(bool on);
    Q_INVOKABLE QString shortcutCombo(int key, int modifiers, const QString &text) const;
    Q_INVOKABLE bool isModifierKey(int key) const;

    static QString normalizeCombo(const QString &raw, bool *ok = nullptr);
    static QString displayCombo(const QString &combo);
    static QString comboFromKeyEvent(int key, int modifiers, const QString &text);
    static QString shortcutFromBindingsLua(const QString &text);
    static QString ownerFromBindingsLua(const QString &text, const QString &combo);
    static QString ownerFromOmarchyPrint(const QString &output, const QString &combo);
    static bool autostartEnabledInLua(const QString &text);
    static QString desktopEntry(const QString &executablePath);
    static bool autostartEnabledInDesktopEntry(const QString &text);
    static QString updateShortcutInLua(const QString &text,
                                       const QString &combo,
                                       const QString &binaryPath,
                                       bool *changed = nullptr);
    static QString setLaunchAtLoginInLua(const QString &text,
                                         bool on,
                                         const QString &binaryPath,
                                         bool *changed = nullptr);
    static int hyprlandModMask(const QString &combo);
    static bool hyprlandBindsContain(const QByteArray &json, const QString &combo);

signals:
    void shortcutChanged();
    void launchAtLoginChanged();
    void availableChanged();
    void autostartAvailableChanged();
    void usingXdgAutostartChanged();
    void lastErrorChanged();

private:
    QString configDir() const;
    QString bindingsPath() const;
    QString autostartPath() const;
    QString xdgAutostartPath() const;
    QString binaryPath() const;
    bool writeFileAtomic(const QString &path, const QByteArray &data, QString *errorOut = nullptr) const;
    bool writeXdgAutostart(bool on, QString *errorOut = nullptr) const;
    QString ownerViaOmarchy(const QString &combo) const;
    bool runHyprctl(const QStringList &args, QByteArray *out, QString *errorOut, int timeoutMs = 1500) const;
    bool hyprctlAvailable() const;
    bool reloadHyprland(QString *errorOut) const;
    bool verifyHyprlandBind(const QString &combo, QString *errorOut) const;
    void setLastError(const QString &msg);
    void refreshAvailability();

    QString m_configDir;
    QString m_binaryPathOverride;
    bool m_skipHyprctlForTest = false;
    QString m_shortcut;
    bool m_launchAtLogin = false;
    bool m_available = false;
    bool m_autostartAvailable = false;
    bool m_usingXdgAutostart = false;
    QString m_lastError;
};
