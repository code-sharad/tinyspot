#include "omarchy_controls.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

namespace {

template <typename Callback>
void startNightLightProcess(QObject *parent,
                            QProcess *&procSlot,
                            const QString &exe,
                            const QStringList &args,
                            Callback onDone) {
    procSlot = new QProcess(parent);
    QObject::connect(procSlot, &QProcess::finished, parent, [onDone](int, QProcess::ExitStatus) {
        onDone();
    });
    QObject::connect(procSlot, &QProcess::errorOccurred, parent, [onDone](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            onDone();
        }
    });
    procSlot->setWorkingDirectory(QDir::homePath());
    procSlot->start(exe, args);
}

QString extractProcessError(QProcess *proc, const QString &fallbackPrefix) {
    QString errMsg = QString::fromUtf8(proc->readAllStandardError()).trimmed();
    if (errMsg.isEmpty()) {
        errMsg = proc->errorString().trimmed();
    }
    if (errMsg.isEmpty()) {
        errMsg = QStringLiteral("%1 (exit %2)").arg(fallbackPrefix).arg(proc->exitCode());
    }
    return errMsg;
}

void stopAndDeleteProcess(QProcess *proc, QObject *owner) {
    if (!proc)
        return;
    proc->disconnect(owner);
    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(200)) {
            proc->kill();
            proc->waitForFinished(200);
        }
    }
    delete proc;
}

} // namespace

OmarchyControls::OmarchyControls(const QString &nightLightExecutable, QObject *parent)
    : QObject(parent)
    , m_nightLightExe(nightLightExecutable.isEmpty() ? defaultNightLightExecutable() : nightLightExecutable)
    , m_stayAwakeExe(resolveOmarchyExecutable(QStringLiteral("omarchy-toggle-idle"))) {
    if (m_nightLightExe.isEmpty()) {
        m_nightLight.available = false;
        m_nightLight.error = QStringLiteral("omarchy-toggle-nightlight not found");
    }
    m_commands = curatedCommands();
    refreshCommandAvailability();
}

OmarchyControls::~OmarchyControls() {
    if (m_proc) {
        QProcess *proc = m_proc;
        m_proc = nullptr;
        stopAndDeleteProcess(proc, this);
    }
    if (m_stayAwakeProc) {
        QProcess *proc = m_stayAwakeProc;
        m_stayAwakeProc = nullptr;
        stopAndDeleteProcess(proc, this);
    }
    // Also clean up short-lived child processes such as toggle-idle runs.
    const QList<QProcess *> remaining = findChildren<QProcess *>(Qt::FindDirectChildrenOnly);
    for (QProcess *proc : remaining)
        stopAndDeleteProcess(proc, this);
}

QString OmarchyControls::resolveOmarchyExecutable(const QString &name) {
    if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1String("..")))
        return {};
    const QStringList candidates = {
        QStringLiteral("/usr/share/omarchy/bin/") + name,
        QStringLiteral("/usr/bin/") + name,
    };
    for (const QString &candidate : candidates) {
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isFile() && fi.isExecutable())
            return candidate;
    }
    return QStandardPaths::findExecutable(name);
}

QString OmarchyControls::defaultNightLightExecutable() {
    return resolveOmarchyExecutable(QStringLiteral("omarchy-toggle-nightlight"));
}

QVector<OmarchyCommandSpec> OmarchyControls::curatedCommands() {
    return {
        {QStringLiteral("omarchy:toggle-idle"), QStringLiteral("Stay Awake"),
         QStringLiteral("Toggle idle inhibition (stay awake / allow idle)"), QStringLiteral("Toggle"),
         QStringLiteral("idle awake caffeine sleep suspend omarchy toggle"),
         QStringLiteral("\U000F0176"), QStringLiteral("omarchy-toggle-idle"), {QStringLiteral("toggle")}, false, false, false, {}},
        {QStringLiteral("omarchy:toggle-dnd"), QStringLiteral("Do Not Disturb"),
         QStringLiteral("Silence or restore desktop notifications"), QStringLiteral("Toggle"),
         QStringLiteral("dnd notifications silence quiet mute omarchy toggle"),
         QStringLiteral("\U000F009B"), QStringLiteral("omarchy-toggle-notification-silencing"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:toggle-bar"), QStringLiteral("Toggle Top Bar"),
         QStringLiteral("Show or hide the Omarchy status bar"), QStringLiteral("Toggle"),
         QStringLiteral("bar panel status hide show omarchy toggle"),
         QStringLiteral("\U000F035C"), QStringLiteral("omarchy-toggle-bar"), {QStringLiteral("toggle")}, false, false, false, {}},
        {QStringLiteral("omarchy:toggle-animations"), QStringLiteral("Toggle Animations"),
         QStringLiteral("Switch compositor animations, blur, and shadows"), QStringLiteral("Toggle"),
         QStringLiteral("animations blur shadows speed performance hyprland omarchy toggle"),
         QStringLiteral("\U000F021B"), QStringLiteral("omarchy-toggle-animations"), {QStringLiteral("toggle")}, false, false, false, {}},
        {QStringLiteral("omarchy:toggle-screensaver"), QStringLiteral("Toggle Screensaver"),
         QStringLiteral("Enable or disable the Omarchy screensaver"), QStringLiteral("Toggle"),
         QStringLiteral("screensaver idle display omarchy toggle"),
         QStringLiteral("\U000F0379"), QStringLiteral("omarchy-toggle-screensaver"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:next-wallpaper"), QStringLiteral("Next Wallpaper"),
         QStringLiteral("Cycle to the next background for the current theme"), QStringLiteral("Switch"),
         QStringLiteral("wallpaper background theme image cycle next omarchy"),
         QStringLiteral("\U000F02E9"), QStringLiteral("omarchy-theme-bg-next"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:lock-screen"), QStringLiteral("Lock Screen"),
         QStringLiteral("Lock the session and turn off the display"), QStringLiteral("Lock"),
         QStringLiteral("lock screen sleep security omarchy system"),
         QStringLiteral("\U000F033E"), QStringLiteral("omarchy-system-lock"), {}, true, false, false, {}},
        {QStringLiteral("omarchy:shutdown"), QStringLiteral("Shut Down"),
         QStringLiteral("Close apps and power off the computer"), QStringLiteral("Confirm"),
         QStringLiteral("shutdown power off poweroff halt turn off system omarchy"),
         QStringLiteral("\U000F0425"), QStringLiteral("omarchy-system"), {QStringLiteral("shutdown")}, true, true, false, {}},
        {QStringLiteral("omarchy:reboot"), QStringLiteral("Restart"),
         QStringLiteral("Close apps and reboot the computer"), QStringLiteral("Confirm"),
         QStringLiteral("restart reboot reset system power omarchy"),
         QStringLiteral("\U000F0709"), QStringLiteral("omarchy-system"), {QStringLiteral("reboot")}, true, true, false, {}},
        {QStringLiteral("omarchy:logout"), QStringLiteral("Log Out"),
         QStringLiteral("Close apps and end the current session"), QStringLiteral("Confirm"),
         QStringLiteral("logout log out sign out exit session system omarchy"),
         QStringLiteral("\U000F0343"), QStringLiteral("omarchy-system"), {QStringLiteral("logout")}, true, true, false, {}},
        {QStringLiteral("omarchy:screenshot-smart"), QStringLiteral("Screenshot"),
         QStringLiteral("Smart capture of window, region, or display"), QStringLiteral("Capture"),
         QStringLiteral("screenshot capture smart snap grim omarchy"),
         QStringLiteral("\U000F0100"), QStringLiteral("omarchy-capture-screenshot"), {QStringLiteral("smart")}, true, false, false, {}},
        {QStringLiteral("omarchy:screenshot-region"), QStringLiteral("Screenshot Region"),
         QStringLiteral("Select a freeform screen region to capture"), QStringLiteral("Capture"),
         QStringLiteral("screenshot region area capture crop omarchy"),
         QStringLiteral("\U000F019E"), QStringLiteral("omarchy-capture-screenshot"), {QStringLiteral("region")}, true, false, false, {}},
        {QStringLiteral("omarchy:capture-text"), QStringLiteral("Capture Text (OCR)"),
         QStringLiteral("Extract text from a screen region to clipboard"), QStringLiteral("Capture"),
         QStringLiteral("ocr text scan screenshot copy capture omarchy"),
         QStringLiteral("\U000F0284"), QStringLiteral("omarchy-capture-text"), {}, true, false, false, {}},
        {QStringLiteral("omarchy:capture-qr"), QStringLiteral("Scan QR Code"),
         QStringLiteral("Decode a QR code from a screen region"), QStringLiteral("Capture"),
         QStringLiteral("qr barcode scan capture omarchy"),
         QStringLiteral("\U000F0432"), QStringLiteral("omarchy-capture-qr"), {}, true, false, false, {}},
        {QStringLiteral("omarchy:restart-audio"), QStringLiteral("Restart Audio"),
         QStringLiteral("Restart PipeWire and audio services"), QStringLiteral("Restart"),
         QStringLiteral("restart audio sound pipewire wireplumber fix omarchy"),
         QStringLiteral("\U000F057E"), QStringLiteral("omarchy-restart-audio"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:restart-wifi"), QStringLiteral("Restart Wi-Fi"),
         QStringLiteral("Restart wireless networking"), QStringLiteral("Restart"),
         QStringLiteral("restart wifi network wireless fix omarchy"),
         QStringLiteral("\U000F05A9"), QStringLiteral("omarchy-restart-wifi"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:restart-bluetooth"), QStringLiteral("Restart Bluetooth"),
         QStringLiteral("Restart the Bluetooth service"), QStringLiteral("Restart"),
         QStringLiteral("restart bluetooth bt audio fix omarchy"),
         QStringLiteral("\U000F00AF"), QStringLiteral("omarchy-restart-bluetooth"), {}, false, false, false, {}},
        {QStringLiteral("omarchy:restart-shell"), QStringLiteral("Restart Shell"),
         QStringLiteral("Reload the Omarchy bar and desktop shell"), QStringLiteral("Restart"),
         QStringLiteral("restart shell bar quickshell reload omarchy"),
         QStringLiteral("\U000F0450"), QStringLiteral("omarchy-restart-shell"), {}, true, false, false, {}},
        {QStringLiteral("omarchy:screenshot-window"), QStringLiteral("Screenshot Window"),
         QStringLiteral("Pick a window to capture"), QStringLiteral("Capture"),
         QStringLiteral("screenshot window capture snap pick omarchy"),
         QStringLiteral("\U000F0E51"), QStringLiteral("omarchy-capture-screenshot"),
         {QStringLiteral("windows")}, true, false, false, {}, QStringLiteral("screenshot-window")},
        {QStringLiteral("omarchy:screenshot-fullscreen"), QStringLiteral("Screenshot Full Screen"),
         QStringLiteral("Capture the whole display"), QStringLiteral("Capture"),
         QStringLiteral("screenshot fullscreen display whole screen capture omarchy"),
         QStringLiteral("\U000F0E51"), QStringLiteral("omarchy-capture-screenshot"),
         {QStringLiteral("fullscreen")}, true, false, false, {}, QStringLiteral("screenshot-fullscreen")},
        {QStringLiteral("omarchy:screen-record"), QStringLiteral("Screen Recording"),
         QStringLiteral("Record a selected screen region"), QStringLiteral("Record"),
         QStringLiteral("screen record recording video screencast capture omarchy"),
         QStringLiteral("\U000F044A"), QStringLiteral("omarchy-capture-screenrecording"),
         {}, true, false, false, {}, QStringLiteral("screen-recording")},
        {QStringLiteral("omarchy:stop-screen-record"), QStringLiteral("Stop Recording"),
         QStringLiteral("End the active screen recording"), QStringLiteral("Stop"),
         QStringLiteral("stop screen recording video end finish omarchy"),
         QStringLiteral("\U000F0666"), QStringLiteral("omarchy-capture-screenrecording"),
         {QStringLiteral("--stop-recording")}, false, false, false, {}, QStringLiteral("stop-recording")},
        {QStringLiteral("omarchy:toggle-microphone"), QStringLiteral("Toggle Microphone"),
         QStringLiteral("Mute or unmute the microphone"), QStringLiteral("Toggle"),
         QStringLiteral("microphone mic mute unmute audio input record omarchy"),
         QStringLiteral("\U000F036C"), QStringLiteral("omarchy-audio-input-mute"),
         {}, false, false, false, {}, QStringLiteral("microphone")},
        {QStringLiteral("omarchy:toggle-speaker"), QStringLiteral("Toggle Speaker"),
         QStringLiteral("Mute or unmute audio output"), QStringLiteral("Toggle"),
         QStringLiteral("speaker audio output sound mute unmute volume silence omarchy"),
         QStringLiteral("\U000F077E"), QStringLiteral("omarchy-audio-output-volume"),
         {QStringLiteral("mute-toggle")}, false, false, false, {}, QStringLiteral("speaker")},
        {QStringLiteral("omarchy:toggle-wifi"), QStringLiteral("Toggle Wi-Fi"),
         QStringLiteral("Turn the Wi-Fi radio on or off"), QStringLiteral("Toggle"),
         QStringLiteral("wifi wlan wireless network radio internet omarchy toggle"),
         QStringLiteral("\U000F05A9"), QStringLiteral("omarchy-network-wifi"),
         {QStringLiteral("toggle")}, false, false, false, {}, QStringLiteral("wifi")},
        {QStringLiteral("omarchy:toggle-bluetooth"), QStringLiteral("Toggle Bluetooth"),
         QStringLiteral("Turn the Bluetooth radio on or off"), QStringLiteral("Toggle"),
         QStringLiteral("bluetooth bt radio wireless pair omarchy toggle"),
         QStringLiteral("\U000F00AF"), QStringLiteral("omarchy-bluetooth"),
         {QStringLiteral("toggle")}, false, false, false, {}, QStringLiteral("bluetooth")},
        {QStringLiteral("omarchy:toggle-touchpad"), QStringLiteral("Toggle Touchpad"),
         QStringLiteral("Enable or disable the touchpad"), QStringLiteral("Toggle"),
         QStringLiteral("touchpad trackpad pointer input disable enable omarchy toggle"),
         QStringLiteral("\U000F07F8"), QStringLiteral("omarchy-toggle-touchpad"),
         {}, false, false, false, {}, QStringLiteral("touchpad")},
        {QStringLiteral("omarchy:change-wallpaper"), QStringLiteral("Change Wallpaper"),
         QStringLiteral("Open the Omarchy wallpaper picker"), QStringLiteral("Choose"),
         QStringLiteral("wallpaper background image desktop picker change choose omarchy"),
         QStringLiteral("\U000F0E09"), QStringLiteral("omarchy-shell"),
         {QStringLiteral("shell"), QStringLiteral("summon"), QStringLiteral("omarchy.image-picker"),
          QStringLiteral("{\"source\":\"backgrounds\"}")},
         true, false, false, {}, QStringLiteral("wallpaper")},
        {QStringLiteral("omarchy:color-picker"), QStringLiteral("Color Picker"),
         QStringLiteral("Pick a color from the screen"), QStringLiteral("Pick"),
         QStringLiteral("color colour picker eyedropper pick screen hex hyprpicker"),
         QStringLiteral("\U000F03D3"), QStringLiteral("hyprpicker"),
         {QStringLiteral("-a")}, true, false, false, {}, QStringLiteral("color-picker")},
        {QStringLiteral("omarchy:toggle-window-gaps"), QStringLiteral("Toggle Window Gaps"),
         QStringLiteral("Switch window gaps off or back to the default"), QStringLiteral("Toggle"),
         QStringLiteral("window gaps spacing layout tiling hyprland omarchy toggle"),
         QStringLiteral("\U000F01BE"), QStringLiteral("omarchy-hyprland-window-gaps-toggle"),
         {}, false, false, false, {}, QStringLiteral("window-gaps")},
        {QStringLiteral("omarchy:toggle-window-transparency"), QStringLiteral("Toggle Window Transparency"),
         QStringLiteral("Toggle transparency for the focused window"), QStringLiteral("Toggle"),
         QStringLiteral("window transparency opacity focused translucent hyprland omarchy toggle"),
         QStringLiteral("\U000F01A7"), QStringLiteral("omarchy-hyprland-window-transparency-toggle"),
         {}, false, false, false, {}, QStringLiteral("window-transparency")},
        {QStringLiteral("omarchy:cycle-workspace-layout"), QStringLiteral("Switch Workspace Layout"),
         QStringLiteral("Cycle dwindle, floating and scrolling layouts"), QStringLiteral("Switch"),
         QStringLiteral("workspace layout tiling dwindle floating scrolling switch cycle hyprland omarchy"),
         QStringLiteral("\U000F0570"), QStringLiteral("omarchy-hyprland-workspace-layout-toggle"),
         {}, false, false, false, {}, QStringLiteral("workspace-layout")},
        {QStringLiteral("omarchy:suspend"), QStringLiteral("Suspend"),
         QStringLiteral("Suspend the session to memory"), QStringLiteral("Confirm"),
         QStringLiteral("suspend sleep pause power system omarchy"),
         QStringLiteral("\U000F04B2"), QStringLiteral("systemctl"),
         {QStringLiteral("suspend")}, true, true, false, {}, QStringLiteral("suspend")},
        {QStringLiteral("omarchy:set-reminder"), QStringLiteral("Set Reminder"),
         QStringLiteral("Open the Omarchy reminder picker"), QStringLiteral("Open"),
         QStringLiteral("reminder timer alarm notify remind omarchy"),
         QStringLiteral("\U000F088C"), QStringLiteral("omarchy-reminder"),
         {QStringLiteral("-i")}, true, false, false, {}, QStringLiteral("reminder")},
    };
}

void OmarchyControls::refreshCommandAvailability() {
    if (m_testMode)
        return;
    const QString resolvedStayAwake = resolveOmarchyExecutable(QStringLiteral("omarchy-toggle-idle"));
    if (!resolvedStayAwake.isEmpty())
        m_stayAwakeExe = resolvedStayAwake;
    for (OmarchyCommandSpec &cmd : m_commands) {
        cmd.resolvedPath = resolveOmarchyExecutable(cmd.executableName);
        cmd.available = !cmd.resolvedPath.isEmpty();
    }
    emit commandsChanged();
}

const OmarchyCommandSpec *OmarchyControls::findCommand(const QString &id) const {
    for (const OmarchyCommandSpec &cmd : m_commands) {
        if (cmd.id == id)
            return &cmd;
    }
    return nullptr;
}

NightLightState OmarchyControls::parseNightLightStatusJson(const QByteArray &json) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return NightLightState{
            .available = false,
            .error = QStringLiteral("invalid night light status JSON"),
        };
    }

    const QJsonObject obj = doc.object();
    const QJsonValue enabledVal = obj.value(QStringLiteral("enabled"));
    if (!enabledVal.isBool()) {
        return NightLightState{
            .available = false,
            .error = QStringLiteral("invalid night light status JSON"),
        };
    }

    const QJsonValue tempVal = obj.value(QStringLiteral("temperature"));
    const int temperature = tempVal.isDouble() ? tempVal.toInt() : 0;

    return NightLightState{
        .available = true,
        .enabled = enabledVal.toBool(),
        .temperature = temperature,
        .error = {},
    };
}

bool OmarchyControls::parseStayAwakeStatusJson(const QByteArray &json, bool *enabledOut) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonObject obj = doc.object();
    const QJsonValue val = obj.contains(QStringLiteral("stay_awake"))
                               ? obj.value(QStringLiteral("stay_awake"))
                               : obj.value(QStringLiteral("enabled"));
    if (!val.isBool())
        return false;
    if (enabledOut)
        *enabledOut = val.toBool();
    return true;
}

void OmarchyControls::refreshNightLight() {
    if (m_testMode) {
        emit nightLightChanged();
        return;
    }

    if (m_nightLightExe.isEmpty()) {
        m_nightLight = NightLightState{
            .available = false,
            .error = QStringLiteral("omarchy-toggle-nightlight not found"),
        };
        emit nightLightChanged();
        return;
    }

    if (m_busy)
        return;

    m_busy = true;
    m_pendingRefreshAfterToggle = false;
    startNightLightProcess(this, m_proc, m_nightLightExe, {QStringLiteral("--status")}, [this]() {
        finishProcess();
    });
}

void OmarchyControls::toggleNightLight() {
    if (m_testMode) {
        m_nightLight.enabled = !m_nightLight.enabled;
        m_nightLight.temperature = m_nightLight.enabled ? 4000 : 6500;
        emit nightLightChanged();
        return;
    }

    if (m_nightLightExe.isEmpty() || m_busy)
        return;

    m_busy = true;
    m_pendingRefreshAfterToggle = true;
    startNightLightProcess(this, m_proc, m_nightLightExe, {}, [this]() {
        finishProcess();
    });
}

void OmarchyControls::refreshStayAwake() {
    if (m_testMode || m_stayAwakeExe.isEmpty() || m_stayAwakeProc)
        return;
    auto *proc = new QProcess(this);
    m_stayAwakeProc = proc;
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        if (proc->property("handled").toBool())
            return;
        proc->setProperty("handled", true);
        if (m_stayAwakeProc == proc)
            m_stayAwakeProc = nullptr;
        if (status == QProcess::NormalExit && code == 0) {
            bool enabled = false;
            if (parseStayAwakeStatusJson(proc->readAllStandardOutput(), &enabled)) {
                const bool changed = !m_stayAwakeKnown || m_stayAwakeEnabled != enabled;
                m_stayAwakeKnown = true;
                m_stayAwakeEnabled = enabled;
                if (changed)
                    emit commandsChanged();
            }
        }
        proc->deleteLater();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || proc->property("handled").toBool())
            return;
        proc->setProperty("handled", true);
        if (m_stayAwakeProc == proc)
            m_stayAwakeProc = nullptr;
        proc->deleteLater();
    });
    proc->setWorkingDirectory(QDir::homePath());
    proc->start(m_stayAwakeExe, {QStringLiteral("--status")});
}

void OmarchyControls::toggleStayAwake() {
    if (m_testMode) {
        m_stayAwakeKnown = true;
        m_stayAwakeEnabled = !m_stayAwakeEnabled;
        m_lastRunCommandId = QStringLiteral("omarchy:toggle-idle");
        emit commandsChanged();
        return;
    }
    runAllowlistedCommand(QStringLiteral("omarchy:toggle-idle"));
}

bool OmarchyControls::runAllowlistedCommand(const QString &id, QString *errorOut, bool *shouldDismissOut) {
    const OmarchyCommandSpec *spec = findCommand(id);
    if (!spec || !spec->available) {
        if (errorOut)
            *errorOut = QStringLiteral("Command unavailable");
        return false;
    }

    if (shouldDismissOut)
        *shouldDismissOut = spec->dismissBeforeRun;

    m_lastRunCommandId = spec->id;
    if (m_testMode) {
        if (spec->id == QLatin1String("omarchy:toggle-idle")) {
            m_stayAwakeKnown = true;
            m_stayAwakeEnabled = !m_stayAwakeEnabled;
            emit commandsChanged();
        }
        return true;
    }

    if (spec->resolvedPath.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Command executable not found");
        return false;
    }

    const QString exe = spec->resolvedPath;
    const QStringList args = spec->args;
    if (spec->dismissBeforeRun) {
        // Delay briefly so the layer-shell panel unmaps cleanly before screenshot/OCR/QR/lock.
        QTimer::singleShot(120, this, [exe, args]() {
            QProcess::startDetached(exe, args, QDir::homePath());
        });
        return true;
    }

    if (spec->id == QLatin1String("omarchy:toggle-idle")) {
        auto *proc = new QProcess(this);
        connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
            if (proc->property("handled").toBool())
                return;
            proc->setProperty("handled", true);
            if (status == QProcess::NormalExit && code == 0)
                refreshStayAwake();
            proc->deleteLater();
        });
        connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
            if (err != QProcess::FailedToStart || proc->property("handled").toBool())
                return;
            proc->setProperty("handled", true);
            refreshStayAwake();
            proc->deleteLater();
        });
        proc->setWorkingDirectory(QDir::homePath());
        proc->start(exe, args);
        return true;
    }

    if (!QProcess::startDetached(exe, args, QDir::homePath())) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to run %1").arg(spec->executableName);
        return false;
    }
    return true;
}

void OmarchyControls::setStateForTest(const NightLightState &state) {
    m_testMode = true;
    m_nightLight = state;
    emit nightLightChanged();
}

void OmarchyControls::setCommandsForTest(const QVector<OmarchyCommandSpec> &commands, bool testMode) {
    m_testMode = testMode;
    m_commands = commands;
    emit commandsChanged();
}

void OmarchyControls::finishProcess() {
    if (!m_proc)
        return;

    QProcess *proc = m_proc;
    m_proc = nullptr;
    proc->disconnect(this);

    const bool wasToggle = m_pendingRefreshAfterToggle;
    m_pendingRefreshAfterToggle = false;
    m_busy = false;

    const bool ok = proc->error() != QProcess::FailedToStart
                    && proc->exitStatus() == QProcess::NormalExit
                    && proc->exitCode() == 0;

    if (wasToggle) {
        if (ok) {
            proc->deleteLater();
            refreshNightLight();
            return;
        }

        m_nightLight.error = extractProcessError(proc, QStringLiteral("omarchy-toggle-nightlight failed"));
        proc->deleteLater();
        emit nightLightChanged();
        return;
    }

    if (ok) {
        m_nightLight = parseNightLightStatusJson(proc->readAllStandardOutput());
    } else {
        m_nightLight = NightLightState{
            .available = false,
            .error = extractProcessError(proc, QStringLiteral("night light status failed")),
        };
    }

    proc->deleteLater();
    emit nightLightChanged();
}
