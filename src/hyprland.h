#pragma once

#include "models.h"

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>
#include <optional>

class HyprlandAdapter : public QObject {
    Q_OBJECT

public:
    explicit HyprlandAdapter(QObject *parent = nullptr);
    ~HyprlandAdapter() override;

    static bool isValidAddress(const QString &addr);
    static QString normalizeAddress(const QString &addr);
    static bool parseClientsJson(const QByteArray &json,
                                 QVector<HyprlandWindow> *out,
                                 QString *errorOut = nullptr);
    static QString parseActiveWindowAddressJson(const QByteArray &json);
    static bool parseLockedJson(const QByteArray &json, bool *lockedOut);
    static QString socketPathFromEnv(bool eventSocket = false);

    bool available() const { return m_available; }
    bool locked() const { return m_locked; }
    QString lastError() const { return m_lastError; }
    const QVector<HyprlandWindow> &windows() const { return m_windows; }
    QString activeWindowAddress() const { return m_activeAddress; }
    QString previousWindowAddress() const { return m_previousAddress; }
    std::optional<HyprlandWindow> findWindow(const QString &address) const;

    bool refresh(QString *errorOut = nullptr);
    bool refreshLockState(QString *errorOut = nullptr);
    void startEventStream();
    void stopEventStream();

    bool capturePreviousWindow();
    void clearPreviousWindow();
    bool focusWindow(const QString &address, QString *errorOut = nullptr);
    bool restorePreviousWindow(QString *errorOut = nullptr);
    bool dispatchWorkspace(int workspaceId, QString *errorOut = nullptr);

    // Offline / deterministic test controls (disables live socket I/O when enabled).
    void setTestMode(bool on);
    void setSnapshot(const QVector<HyprlandWindow> &windows, const QString &activeAddr = {});
    void setAvailable(bool available, const QString &error = {});
    void setLockedForTest(bool locked);
    QString lastFocusedAddress() const { return m_lastFocusedAddress; }
    int focusCallCount() const { return m_focusCallCount; }

signals:
    void windowsChanged();
    void availabilityChanged();
    void lockStateChanged(bool locked);

private:
    bool sendRequest(const QByteArray &request, QByteArray *replyOut, QString *errorOut) const;
    void setAvailabilityState(bool available, const QString &error);
    void onEventReadyRead();
    void reconnectEventStream();

    bool m_testMode = false;
    bool m_available = false;
    bool m_locked = false;
    QString m_lastError;
    QVector<HyprlandWindow> m_windows;
    QString m_activeAddress;
    QString m_previousAddress;
    QString m_lastFocusedAddress;
    int m_focusCallCount = 0;

    QLocalSocket *m_eventSocket = nullptr;
    QByteArray m_eventBuffer;
    QTimer m_refreshTimer;
    QTimer m_reconnectTimer;
};
