#include "omarchy_controls.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QStandardPaths>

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

} // namespace

OmarchyControls::OmarchyControls(const QString &nightLightExecutable, QObject *parent)
    : QObject(parent)
    , m_nightLightExe(nightLightExecutable.isEmpty() ? defaultNightLightExecutable() : nightLightExecutable) {
    if (m_nightLightExe.isEmpty()) {
        m_nightLight.available = false;
        m_nightLight.error = QStringLiteral("omarchy-toggle-nightlight not found");
    }
}

OmarchyControls::~OmarchyControls() {
    if (m_proc) {
        QProcess *proc = m_proc;
        m_proc = nullptr;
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

QString OmarchyControls::defaultNightLightExecutable() {
    const QStringList candidates = {
        QStringLiteral("/usr/share/omarchy/bin/omarchy-toggle-nightlight"),
        QStringLiteral("/usr/bin/omarchy-toggle-nightlight"),
    };
    for (const QString &candidate : candidates) {
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isFile() && fi.isExecutable()) {
            return candidate;
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("omarchy-toggle-nightlight"));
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

    if (m_busy) {
        return;
    }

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

    if (m_nightLightExe.isEmpty() || m_busy) {
        return;
    }

    m_busy = true;
    m_pendingRefreshAfterToggle = true;
    startNightLightProcess(this, m_proc, m_nightLightExe, {}, [this]() {
        finishProcess();
    });
}

void OmarchyControls::setStateForTest(const NightLightState &state) {
    m_testMode = true;
    m_nightLight = state;
    emit nightLightChanged();
}

void OmarchyControls::finishProcess() {
    if (!m_proc) {
        return;
    }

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
