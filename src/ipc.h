#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>
#include <functional>

class IpcServer : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<QString(const QString &cmd)>;

    explicit IpcServer(const QString &socketPath, Handler handler, QObject *parent = nullptr);
    ~IpcServer() override;

    bool start(QString *errorOut = nullptr);
    void stop();
    QString socketPath() const { return m_socketPath; }

    static QString defaultSocketPath();
    static int sendCommand(const QString &socketPath, const QString &cmd);

private:
    void onNewConnection();

    QString m_socketPath;
    Handler m_handler;
    QLocalServer m_server;
};
