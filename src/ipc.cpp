#include "ipc.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>
#include <QTextStream>
#include <sys/stat.h>

namespace {

void writeReplyAndDisconnect(QLocalSocket *sock, const QByteArray &line) {
    sock->write(line);
    if (!line.endsWith('\n'))
        sock->write("\n");
    sock->flush();
    sock->disconnectFromServer();
}

} // namespace

IpcServer::IpcServer(const QString &socketPath, Handler handler, QObject *parent)
    : QObject(parent)
    , m_socketPath(socketPath)
    , m_handler(std::move(handler)) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &IpcServer::onNewConnection);
}

IpcServer::~IpcServer() {
    stop();
}

void IpcServer::stop() {
    if (m_server.isListening()) {
        m_server.close();
        QFile::remove(m_socketPath);
    }
}

QString IpcServer::defaultSocketPath() {
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtimeDir.isEmpty())
        return runtimeDir + QStringLiteral("/omarchy-launcher.sock");
    return QDir::tempPath() + QStringLiteral("/omarchy-launcher.sock");
}

bool IpcServer::start(QString *errorOut) {
    if (QFileInfo::exists(m_socketPath)) {
        // Refuse to clobber a live instance; remove only a stale socket.
        QLocalSocket probe;
        probe.connectToServer(m_socketPath);
        if (probe.waitForConnected(150)) {
            probe.disconnectFromServer();
            if (errorOut)
                *errorOut = QStringLiteral("another omarchy-launcher instance is already listening on %1").arg(m_socketPath);
            return false;
        }
        QLocalServer::removeServer(m_socketPath);
    }

    if (!m_server.listen(m_socketPath)) {
        if (errorOut)
            *errorOut = QStringLiteral("failed to bind Unix socket %1: %2").arg(m_socketPath, m_server.errorString());
        return false;
    }

    // Ensure owner-only permissions even if umask is permissive.
    ::chmod(m_socketPath.toLocal8Bit().constData(), 0600);
    return true;
}

void IpcServer::onNewConnection() {
    constexpr qint64 kMaxMessageBytes = 4096;
    while (QLocalSocket *sock = m_server.nextPendingConnection()) {
        auto dispatchLine = [this, sock](const QByteArray &rawLine) {
            if (sock->property("handled").toBool())
                return;
            sock->setProperty("handled", true);
            const QString cmd = QString::fromUtf8(rawLine.trimmed());
            const QString reply = m_handler ? m_handler(cmd) : QStringLiteral("error no_handler");
            writeReplyAndDisconnect(sock, reply.toUtf8() + '\n');
        };

        connect(sock, &QLocalSocket::readyRead, sock, [sock, dispatchLine]() {
            if (sock->property("handled").toBool())
                return;
            QByteArray buf = sock->property("buf").toByteArray();
            buf.append(sock->read(kMaxMessageBytes + 1 - buf.size()));
            if (buf.size() > kMaxMessageBytes) {
                sock->setProperty("handled", true);
                writeReplyAndDisconnect(sock, QByteArrayLiteral("error message_too_large\n"));
                return;
            }
            const qsizetype nl = buf.indexOf('\n');
            if (nl < 0) {
                sock->setProperty("buf", buf);
                return;
            }
            dispatchLine(buf.left(nl));
        });
        connect(sock, &QLocalSocket::readChannelFinished, sock, [sock, dispatchLine]() {
            if (sock->property("handled").toBool())
                return;
            const QByteArray buf = sock->property("buf").toByteArray();
            if (!buf.trimmed().isEmpty())
                dispatchLine(buf);
            else
                sock->disconnectFromServer();
        });
        connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
    }
}

int IpcServer::sendCommand(const QString &socketPath, const QString &cmd) {
    QLocalSocket sock;
    sock.connectToServer(socketPath);
    if (!sock.waitForConnected(1000)) {
        QTextStream(stderr) << "error: could not connect to launcher socket at " << socketPath << '\n';
        return 1;
    }
    sock.write(cmd.toUtf8());
    sock.write("\n");
    sock.flush();
    if (sock.bytesToWrite() > 0 && !sock.waitForBytesWritten(1000)) {
        QTextStream(stderr) << "error: failed to send command to " << socketPath << '\n';
        return 1;
    }
    QByteArray reply;
    while (sock.waitForReadyRead(1000)) {
        reply.append(sock.readAll());
        if (reply.contains('\n'))
            break;
    }
    if (reply.isEmpty()) {
        QTextStream(stderr) << "error: empty reply from launcher socket at " << socketPath << '\n';
        return 1;
    }
    const QString replyText = QString::fromUtf8(reply);
    QTextStream(stdout) << replyText;
    const qsizetype nl = replyText.indexOf(QLatin1Char('\n'));
    const QString firstLine = (nl >= 0 ? replyText.left(nl) : replyText).trimmed();
    if (firstLine == QLatin1String("error") ||
        firstLine.startsWith(QLatin1String("error ")) ||
        firstLine.startsWith(QLatin1String("error:"))) {
        return 1;
    }
    return 0;
}
