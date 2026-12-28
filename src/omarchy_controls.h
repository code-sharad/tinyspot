#pragma once

#include "models.h"

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVector>

struct OmarchyCommandSpec {
    QString id;              // e.g. "omarchy:toggle-bar"
    QString title;           // e.g. "Toggle Top Bar"
    QString subtitle;        // e.g. "Show or hide the Omarchy status bar"
    QString verb;            // e.g. "Toggle", "Run", "Lock", "Capture", "Restart"
    QString keywords;
    QString iconGlyph;       // Nerd Font outline glyph
    QString executableName;  // allowlisted basename under /usr/share/omarchy/bin or PATH
    QStringList args;        // fixed static arguments (never user input!)
    bool dismissBeforeRun = false; // hide launcher overlay before capture/lock commands
    bool requiresConfirmation = false; // require explicit confirmation drawer before running
    bool available = false;
    QString resolvedPath;
    QString iconName = {};   // dimensional result icon key for custom system-action artwork
};

class OmarchyControls : public QObject {
    Q_OBJECT

public:
    explicit OmarchyControls(const QString &nightLightExecutable = {}, QObject *parent = nullptr);
    ~OmarchyControls() override;

    static QString defaultNightLightExecutable();
    static QString resolveOmarchyExecutable(const QString &name);
    static NightLightState parseNightLightStatusJson(const QByteArray &json);
    static bool parseStayAwakeStatusJson(const QByteArray &json, bool *enabledOut);
    static QVector<OmarchyCommandSpec> curatedCommands();

    NightLightState nightLight() const { return m_nightLight; }
    bool stayAwakeKnown() const { return m_stayAwakeKnown; }
    bool stayAwakeEnabled() const { return m_stayAwakeEnabled; }
    const QVector<OmarchyCommandSpec> &commands() const { return m_commands; }
    const OmarchyCommandSpec *findCommand(const QString &id) const;
    bool isBusy() const { return m_busy; }

    void refreshNightLight();
    void toggleNightLight();
    void refreshStayAwake();
    void toggleStayAwake();
    bool runAllowlistedCommand(const QString &id, QString *errorOut = nullptr, bool *shouldDismissOut = nullptr);
    void refreshCommandAvailability();

    // Offline test mode: prevents spawning subprocesses and toggles deterministically in memory.
    void setStateForTest(const NightLightState &state);
    void setCommandsForTest(const QVector<OmarchyCommandSpec> &commands, bool testMode = true);
    void setStayAwakeExecutableForTest(const QString &path) { m_stayAwakeExe = path; }
    QString lastRunCommandId() const { return m_lastRunCommandId; }

signals:
    void nightLightChanged();
    void commandsChanged();

private:
    void finishProcess();

    QString m_nightLightExe;
    QString m_stayAwakeExe;
    NightLightState m_nightLight;
    bool m_stayAwakeKnown = false;
    bool m_stayAwakeEnabled = false;
    QVector<OmarchyCommandSpec> m_commands;
    bool m_testMode = false;
    bool m_busy = false;
    QProcess *m_proc = nullptr;
    QProcess *m_stayAwakeProc = nullptr;
    bool m_pendingRefreshAfterToggle = false;
    QString m_lastRunCommandId;
};
