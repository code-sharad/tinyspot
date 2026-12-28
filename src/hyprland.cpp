#include "hyprland.h"

#include <QElapsedTimer>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QtMath>
#include <utility>

namespace {

constexpr int kConnectTimeoutMs = 120;
constexpr int kWriteTimeoutMs = 150;
constexpr int kReadTimeoutMs = 250;
constexpr int kRefreshDebounceMs = 35;
constexpr int kReconnectIntervalMs = 2000;
constexpr qsizetype kMaxEventBufferBytes = 1024 * 1024;

bool isHexChar(QChar c) {
    const ushort u = c.unicode();
    return (u >= '0' && u <= '9') ||
           (u >= 'a' && u <= 'f') ||
           (u >= 'A' && u <= 'F');
}

bool windowEqual(const HyprlandWindow &a, const HyprlandWindow &b) {
    return a.address == b.address &&
           a.windowClass == b.windowClass &&
           a.initialClass == b.initialClass &&
           a.title == b.title &&
           a.initialTitle == b.initialTitle &&
           a.workspaceId == b.workspaceId &&
           a.workspaceName == b.workspaceName &&
           a.monitorId == b.monitorId &&
           a.pid == b.pid &&
           a.focusHistoryId == b.focusHistoryId &&
           a.mapped == b.mapped &&
           a.hidden == b.hidden &&
           a.fullscreen == b.fullscreen &&
           a.floating == b.floating;
}

bool windowsEqual(const QVector<HyprlandWindow> &a, const QVector<HyprlandWindow> &b) {
    if (a.size() != b.size())
        return false;
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (!windowEqual(a[i], b[i]))
            return false;
    }
    return true;
}

bool isRelevantEventLine(const QByteArray &line) {
    return line.startsWith("openwindow>>") ||
           line.startsWith("closewindow>>") ||
           line.startsWith("activewindow>>") ||
           line.startsWith("windowtitle>>") ||
           line.startsWith("movewindow>>") ||
           line.startsWith("workspace>>") ||
           line.startsWith("focusedmon>>") ||
           line.startsWith("fullscreen>>");
}

} // namespace

HyprlandAdapter::HyprlandAdapter(QObject *parent)
    : QObject(parent) {
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(kRefreshDebounceMs);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this]() {
        refresh();
    });

    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setInterval(kReconnectIntervalMs);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &HyprlandAdapter::reconnectEventStream);
}

HyprlandAdapter::~HyprlandAdapter() {
    stopEventStream();
}

bool HyprlandAdapter::isValidAddress(const QString &addr) {
    const QString trimmed = addr.trimmed();
    if (trimmed.size() < 3 || trimmed.size() > 18)
        return false;
    if (trimmed[0] != QLatin1Char('0') || trimmed[1] != QLatin1Char('x'))
        return false;
    for (qsizetype i = 2; i < trimmed.size(); ++i) {
        if (!isHexChar(trimmed[i]))
            return false;
    }
    return true;
}

QString HyprlandAdapter::normalizeAddress(const QString &addr) {
    const QString trimmed = addr.trimmed();
    if (!isValidAddress(trimmed))
        return {};
    return trimmed.toLower();
}

bool HyprlandAdapter::parseClientsJson(const QByteArray &json,
                                       QVector<HyprlandWindow> *out,
                                       QString *errorOut) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid Hyprland clients JSON: %1").arg(parseError.errorString());
        return false;
    }
    if (!doc.isArray()) {
        if (errorOut)
            *errorOut = QStringLiteral("Hyprland clients JSON is not an array");
        return false;
    }

    const QJsonArray arr = doc.array();
    QVector<HyprlandWindow> parsed;
    parsed.reserve(arr.size());

    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;

        const QJsonObject obj = val.toObject();
        const QString addr = normalizeAddress(obj.value(QStringLiteral("address")).toString());
        if (addr.isEmpty())
            continue;

        const bool mapped = obj.value(QStringLiteral("mapped")).toBool(true);
        if (!mapped)
            continue;

        HyprlandWindow win;
        win.address = addr;
        win.windowClass = obj.value(QStringLiteral("class")).toString();
        win.initialClass = obj.value(QStringLiteral("initialClass")).toString();
        win.title = obj.value(QStringLiteral("title")).toString();
        win.initialTitle = obj.value(QStringLiteral("initialTitle")).toString();

        const QJsonObject wsObj = obj.value(QStringLiteral("workspace")).toObject();
        win.workspaceId = wsObj.value(QStringLiteral("id")).toInt(0);
        win.workspaceName = wsObj.value(QStringLiteral("name")).toString();

        win.monitorId = obj.value(QStringLiteral("monitor")).toInt(-1);
        win.pid = static_cast<qint64>(obj.value(QStringLiteral("pid")).toInteger(0));
        win.focusHistoryId = obj.value(QStringLiteral("focusHistoryID")).toInt(0);
        win.mapped = mapped;
        win.hidden = obj.value(QStringLiteral("hidden")).toBool(false);

        const QJsonValue fsVal = obj.value(QStringLiteral("fullscreen"));
        if (fsVal.isBool())
            win.fullscreen = fsVal.toBool();
        else if (fsVal.isDouble())
            win.fullscreen = (fsVal.toInteger(0) != 0);
        else
            win.fullscreen = false;

        win.floating = obj.value(QStringLiteral("floating")).toBool(false);
        parsed.append(std::move(win));
    }

    if (out)
        *out = std::move(parsed);
    if (errorOut)
        errorOut->clear();
    return true;
}

QString HyprlandAdapter::parseActiveWindowAddressJson(const QByteArray &json) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return {};
    return normalizeAddress(doc.object().value(QStringLiteral("address")).toString());
}

bool HyprlandAdapter::parseLockedJson(const QByteArray &json, bool *lockedOut) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonValue val = doc.object().value(QStringLiteral("locked"));
    if (!val.isBool())
        return false;
    if (lockedOut)
        *lockedOut = val.toBool();
    return true;
}

QString HyprlandAdapter::socketPathFromEnv(bool eventSocket) {
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (runtimeDir.isEmpty() || sig.isEmpty())
        return {};
    const QString sockName = eventSocket ? QStringLiteral(".socket2.sock")
                                         : QStringLiteral(".socket.sock");
    return QStringLiteral("%1/hypr/%2/%3").arg(runtimeDir, sig, sockName);
}

std::optional<HyprlandWindow> HyprlandAdapter::findWindow(const QString &address) const {
    const QString norm = normalizeAddress(address);
    if (norm.isEmpty())
        return std::nullopt;
    for (const HyprlandWindow &win : m_windows) {
        if (normalizeAddress(win.address) == norm)
            return win;
    }
    return std::nullopt;
}

bool HyprlandAdapter::sendRequest(const QByteArray &request,
                                  QByteArray *replyOut,
                                  QString *errorOut) const {
    if (replyOut)
        replyOut->clear();

    const QString sockPath = socketPathFromEnv(false);
    if (sockPath.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Hyprland socket environment is not set");
        return false;
    }

    QLocalSocket sock;
    sock.connectToServer(sockPath);
    if (!sock.waitForConnected(kConnectTimeoutMs)) {
        if (errorOut)
            *errorOut = sock.errorString();
        return false;
    }

    const qint64 written = sock.write(request);
    if (written != request.size()) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write full Hyprland request");
        sock.abort();
        return false;
    }
    sock.flush();
    if (sock.bytesToWrite() > 0 && !sock.waitForBytesWritten(kWriteTimeoutMs)) {
        if (errorOut)
            *errorOut = sock.errorString();
        sock.abort();
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    QByteArray reply;
    while (true) {
        if (sock.bytesAvailable() > 0)
            reply.append(sock.readAll());
        if (sock.state() != QLocalSocket::ConnectedState)
            break;

        const qint64 remaining = kReadTimeoutMs - timer.elapsed();
        if (remaining <= 0) {
            if (errorOut)
                *errorOut = QStringLiteral("Timed out reading from Hyprland socket");
            sock.abort();
            return false;
        }

        if (!sock.waitForReadyRead(static_cast<int>(remaining))) {
            if (sock.bytesAvailable() > 0)
                reply.append(sock.readAll());
            if (sock.state() != QLocalSocket::ConnectedState &&
                sock.error() == QLocalSocket::PeerClosedError) {
                break;
            }
            if (sock.state() == QLocalSocket::UnconnectedState && !reply.isEmpty()) {
                break;
            }
            if (errorOut)
                *errorOut = sock.errorString();
            sock.abort();
            return false;
        }
    }

    if (sock.bytesAvailable() > 0)
        reply.append(sock.readAll());

    if (replyOut)
        *replyOut = std::move(reply);
    if (errorOut)
        errorOut->clear();
    return true;
}

void HyprlandAdapter::setAvailabilityState(bool available, const QString &error) {
    if (m_available == available && m_lastError == error)
        return;
    m_available = available;
    m_lastError = error;
    emit availabilityChanged();
}

bool HyprlandAdapter::refresh(QString *errorOut) {
    if (m_testMode) {
        if (errorOut) {
            if (!m_available)
                *errorOut = m_lastError;
            else
                errorOut->clear();
        }
        return m_available;
    }

    QByteArray clientsReply;
    QString err;
    if (!sendRequest(QByteArrayLiteral("j/clients"), &clientsReply, &err)) {
        if (err.isEmpty())
            err = QStringLiteral("Window search unavailable");
        setAvailabilityState(false, err);
        if (errorOut)
            *errorOut = err;
        return false;
    }

    QVector<HyprlandWindow> nextWindows;
    if (!parseClientsJson(clientsReply, &nextWindows, &err)) {
        if (err.isEmpty())
            err = QStringLiteral("Window search unavailable");
        setAvailabilityState(false, err);
        if (errorOut)
            *errorOut = err;
        return false;
    }

    QByteArray activeReply;
    if (!sendRequest(QByteArrayLiteral("j/activewindow"), &activeReply, &err)) {
        if (err.isEmpty())
            err = QStringLiteral("Window search unavailable");
        setAvailabilityState(false, err);
        if (errorOut)
            *errorOut = err;
        return false;
    }

    const QString nextActive = parseActiveWindowAddressJson(activeReply);
    const bool changed = !windowsEqual(m_windows, nextWindows) || m_activeAddress != nextActive;

    m_windows = std::move(nextWindows);
    m_activeAddress = nextActive;
    setAvailabilityState(true, {});

    if (errorOut)
        errorOut->clear();
    if (changed)
        emit windowsChanged();
    return true;
}

bool HyprlandAdapter::refreshLockState(QString *errorOut) {
    if (errorOut)
        errorOut->clear();
    if (m_testMode)
        return true;

    QByteArray reply;
    QString err;
    if (!sendRequest(QByteArrayLiteral("j/locked"), &reply, &err)) {
        if (errorOut)
            *errorOut = err.isEmpty() ? QStringLiteral("Hyprland lock state unavailable") : err;
        return false;
    }
    bool nextLocked = false;
    if (!parseLockedJson(reply, &nextLocked)) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid Hyprland lock state JSON");
        return false;
    }
    if (m_locked != nextLocked) {
        m_locked = nextLocked;
        emit lockStateChanged(m_locked);
    }
    return true;
}

void HyprlandAdapter::startEventStream() {
    if (m_testMode)
        return;

    m_reconnectTimer.stop();

    if (m_eventSocket) {
        const auto state = m_eventSocket->state();
        if (state == QLocalSocket::ConnectedState || state == QLocalSocket::ConnectingState)
            return;
        QLocalSocket *oldSock = m_eventSocket;
        m_eventSocket = nullptr;
        oldSock->disconnect(this);
        oldSock->deleteLater();
    }

    const QString path = socketPathFromEnv(true);
    if (path.isEmpty())
        return;

    m_eventBuffer.clear();
    m_eventSocket = new QLocalSocket(this);
    QLocalSocket *sock = m_eventSocket;

    connect(sock, &QLocalSocket::readyRead, this, &HyprlandAdapter::onEventReadyRead);
    connect(sock, &QLocalSocket::disconnected, this, [this, sock]() {
        if (m_eventSocket != sock)
            return;
        if (!m_testMode && !m_reconnectTimer.isActive())
            m_reconnectTimer.start();
    });
    connect(sock, &QLocalSocket::errorOccurred, this, [this, sock](QLocalSocket::LocalSocketError) {
        if (m_eventSocket != sock)
            return;
        if (!m_testMode && !m_reconnectTimer.isActive())
            m_reconnectTimer.start();
    });

    sock->connectToServer(path, QIODevice::ReadOnly);
}

void HyprlandAdapter::stopEventStream() {
    m_refreshTimer.stop();
    m_reconnectTimer.stop();
    m_eventBuffer.clear();
    if (m_eventSocket) {
        QLocalSocket *sock = m_eventSocket;
        m_eventSocket = nullptr;
        sock->disconnect(this);
        sock->abort();
        sock->deleteLater();
    }
}

void HyprlandAdapter::onEventReadyRead() {
    if (m_testMode || !m_eventSocket)
        return;

    m_eventBuffer.append(m_eventSocket->readAll());
    if (m_eventBuffer.size() > kMaxEventBufferBytes) {
        m_eventBuffer.clear();
        return;
    }

    bool shouldRefresh = false;
    while (true) {
        const qsizetype nl = m_eventBuffer.indexOf('\n');
        if (nl < 0)
            break;
        QByteArray line = m_eventBuffer.left(nl);
        m_eventBuffer.remove(0, nl + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (isRelevantEventLine(line))
            shouldRefresh = true;
    }

    if (shouldRefresh)
        m_refreshTimer.start();
}

void HyprlandAdapter::reconnectEventStream() {
    if (m_testMode)
        return;
    if (m_eventSocket) {
        QLocalSocket *sock = m_eventSocket;
        m_eventSocket = nullptr;
        sock->disconnect(this);
        sock->abort();
        sock->deleteLater();
    }
    m_eventBuffer.clear();
    startEventStream();
}

bool HyprlandAdapter::capturePreviousWindow() {
    if (m_testMode) {
        m_previousAddress = normalizeAddress(m_activeAddress);
        return !m_previousAddress.isEmpty();
    }

    QByteArray reply;
    QString err;
    if (!sendRequest(QByteArrayLiteral("j/activewindow"), &reply, &err)) {
        m_previousAddress.clear();
        return false;
    }

    m_previousAddress = parseActiveWindowAddressJson(reply);
    return !m_previousAddress.isEmpty();
}

void HyprlandAdapter::clearPreviousWindow() {
    m_previousAddress.clear();
}

bool HyprlandAdapter::focusWindow(const QString &address, QString *errorOut) {
    const QString norm = normalizeAddress(address);
    if (norm.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid window address");
        return false;
    }

    if (m_testMode) {
        if (!findWindow(norm).has_value()) {
            if (errorOut)
                *errorOut = QStringLiteral("Target window closed");
            return false;
        }
        m_lastFocusedAddress = norm;
        ++m_focusCallCount;
        m_activeAddress = norm;
        if (errorOut)
            errorOut->clear();
        emit windowsChanged();
        return true;
    }

    QString refreshErr;
    if (!refresh(&refreshErr)) {
        if (errorOut)
            *errorOut = refreshErr.isEmpty() ? QStringLiteral("Window search unavailable") : refreshErr;
        return false;
    }

    if (!findWindow(norm).has_value()) {
        if (errorOut)
            *errorOut = QStringLiteral("Target window closed");
        return false;
    }

    // Hyprland's focus dispatcher warps the pointer to the target window's
    // center. Launchers should not move the user's cursor when focusing a
    // result or restoring the previous window on cancel, so capture the cursor
    // position and restore it atomically with the focus dispatch.
    int cursorX = 0;
    int cursorY = 0;
    bool haveCursor = false;
    {
        QByteArray cursorReply;
        QString cursorErr;
        if (sendRequest(QByteArrayLiteral("j/cursorpos"), &cursorReply, &cursorErr)) {
            const QJsonDocument doc = QJsonDocument::fromJson(cursorReply);
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                const QJsonValue xVal = obj.value(QStringLiteral("x"));
                const QJsonValue yVal = obj.value(QStringLiteral("y"));
                if (xVal.isDouble() && yVal.isDouble()) {
                    cursorX = static_cast<int>(qRound(xVal.toDouble()));
                    cursorY = static_cast<int>(qRound(yVal.toDouble()));
                    haveCursor = true;
                }
            }
        }
        if (!haveCursor && sendRequest(QByteArrayLiteral("cursorpos"), &cursorReply, &cursorErr)) {
            const QList<QByteArray> parts = cursorReply.trimmed().split(',');
            if (parts.size() == 2) {
                bool okX = false;
                bool okY = false;
                const int x = parts.at(0).trimmed().toInt(&okX);
                const int y = parts.at(1).trimmed().toInt(&okY);
                if (okX && okY) {
                    cursorX = x;
                    cursorY = y;
                    haveCursor = true;
                }
            }
        }
    }

    // Hyprland 0.55+ Lua configs expect hl.dsp.focus({ window = "address:..." });
    // norm is strictly validated to ^0x[0-9a-fA-F]+$ above, so no injection is possible.
    QByteArray luaCmd;
    if (haveCursor) {
        // Move the pointer back while follow_mouse is temporarily off, otherwise
        // the synthetic motion refocuses whatever window happens to be under the
        // restored cursor position instead of the requested target.
        luaCmd = QByteArrayLiteral("dispatch function() "
                                   "local prev = hl.get_config(\"input.follow_mouse\") "
                                   "hl.config({ input = { follow_mouse = 0 } }) "
                                   "local ok, res = pcall(function() "
                                   "hl.dispatch(hl.dsp.focus({ window = \"address:") +
                 norm.toUtf8() + QByteArrayLiteral("\" })) "
                                   "hl.dispatch(hl.dsp.cursor.move({ x = ") +
                 QByteArray::number(cursorX) + QByteArrayLiteral(", y = ") +
                 QByteArray::number(cursorY) + QByteArrayLiteral(" })) "
                                   "end) "
                                   "hl.config({ input = { follow_mouse = prev } }) "
                                   "if not ok then error(res) end "
                                   "end");
    } else {
        luaCmd = QByteArrayLiteral("dispatch hl.dsp.focus({ window = \"address:") +
                 norm.toUtf8() + QByteArrayLiteral("\" })");
    }
    QByteArray reply;
    QString reqErr;
    if (!sendRequest(luaCmd, &reply, &reqErr)) {
        if (errorOut)
            *errorOut = reqErr;
        return false;
    }

    // Fall back to legacy hyprlang dispatcher syntax on older non-Lua Hyprland builds.
    QByteArray trimmedReply = reply.trimmed();
    if (!trimmedReply.startsWith("ok") &&
        (trimmedReply.contains("hl") || trimmedReply.contains("Invalid dispatcher") || trimmedReply.contains("syntax"))) {
        const QByteArray legacyCmd = QByteArrayLiteral("dispatch focuswindow address:") + norm.toUtf8();
        QByteArray legacyReply;
        QString legacyErr;
        if (sendRequest(legacyCmd, &legacyReply, &legacyErr) && legacyReply.trimmed().startsWith("ok")) {
            trimmedReply = legacyReply.trimmed();
        }
    }

    if (!trimmedReply.startsWith("ok")) {
        if (errorOut) {
            QString msg = QString::fromUtf8(trimmedReply).simplified();
            *errorOut = QStringLiteral("Hyprland focuswindow failed: %1").arg(msg);
        }
        return false;
    }

    m_lastFocusedAddress = norm;
    ++m_focusCallCount;
    m_activeAddress = norm;
    if (errorOut)
        errorOut->clear();
    emit windowsChanged();
    return true;
}

bool HyprlandAdapter::restorePreviousWindow(QString *errorOut) {
    if (m_previousAddress.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("No previous window captured");
        return false;
    }
    const QString addr = m_previousAddress;
    m_previousAddress.clear();
    return focusWindow(addr, errorOut);
}

bool HyprlandAdapter::dispatchWorkspace(int workspaceId, QString *errorOut) {
    if (workspaceId == 0) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid workspace ID");
        return false;
    }

    if (m_testMode) {
        if (errorOut)
            errorOut->clear();
        return true;
    }

    const QByteArray luaCmd =
        QByteArrayLiteral("dispatch hl.dsp.focus({ workspace = \"") + QByteArray::number(workspaceId) + QByteArrayLiteral("\" })");
    QByteArray reply;
    QString reqErr;
    if (!sendRequest(luaCmd, &reply, &reqErr)) {
        if (errorOut)
            *errorOut = reqErr;
        return false;
    }

    QByteArray trimmedReply = reply.trimmed();
    if (!trimmedReply.startsWith("ok") &&
        (trimmedReply.contains("hl") || trimmedReply.contains("Invalid dispatcher") || trimmedReply.contains("syntax"))) {
        const QByteArray legacyCmd = QByteArrayLiteral("dispatch workspace ") + QByteArray::number(workspaceId);
        QByteArray legacyReply;
        QString legacyErr;
        if (sendRequest(legacyCmd, &legacyReply, &legacyErr) && legacyReply.trimmed().startsWith("ok")) {
            trimmedReply = legacyReply.trimmed();
        }
    }

    if (!trimmedReply.startsWith("ok")) {
        if (errorOut) {
            QString msg = QString::fromUtf8(trimmedReply).simplified();
            *errorOut = QStringLiteral("Hyprland workspace dispatch failed: %1").arg(msg);
        }
        return false;
    }

    if (errorOut)
        errorOut->clear();
    return true;
}

void HyprlandAdapter::setTestMode(bool on) {
    if (m_testMode == on)
        return;
    m_testMode = on;
    if (m_testMode)
        stopEventStream();
}

void HyprlandAdapter::setSnapshot(const QVector<HyprlandWindow> &windows, const QString &activeAddr) {
    QVector<HyprlandWindow> normalized;
    normalized.reserve(windows.size());
    for (HyprlandWindow win : windows) {
        const QString norm = normalizeAddress(win.address);
        if (!norm.isEmpty())
            win.address = norm;
        normalized.append(std::move(win));
    }

    const QString normActive = normalizeAddress(activeAddr);
    const bool changed = !windowsEqual(m_windows, normalized) || m_activeAddress != normActive;

    m_windows = std::move(normalized);
    m_activeAddress = normActive;
    if (changed)
        emit windowsChanged();
}

void HyprlandAdapter::setAvailable(bool available, const QString &error) {
    setAvailabilityState(available, error);
}

void HyprlandAdapter::setLockedForTest(bool locked) {
    if (m_locked == locked)
        return;
    m_locked = locked;
    emit lockStateChanged(m_locked);
}
