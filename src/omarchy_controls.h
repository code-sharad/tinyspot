#pragma once

#include "models.h"

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>

class OmarchyControls : public QObject {
    Q_OBJECT

public:
    explicit OmarchyControls(const QString &nightLightExecutable = {}, QObject *parent = nullptr);
    ~OmarchyControls() override;

    static QString defaultNightLightExecutable();
    static NightLightState parseNightLightStatusJson(const QByteArray &json);

    NightLightState nightLight() const { return m_nightLight; }
    bool isBusy() const { return m_busy; }

    void refreshNightLight();
    void toggleNightLight();

    // Offline test mode: prevents spawning subprocesses and toggles deterministically in memory.
    void setStateForTest(const NightLightState &state);

signals:
    void nightLightChanged();

private:
    void finishProcess();

    QString m_nightLightExe;
    NightLightState m_nightLight;
    bool m_testMode = false;
    bool m_busy = false;
    QProcess *m_proc = nullptr;
    bool m_pendingRefreshAfterToggle = false;
};
