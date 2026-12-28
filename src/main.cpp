#include "backend.h"
#include "ipc.h"
#include "theme.h"

#include <LayerShellQt/Window>
#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSize>
#include <QStringList>
#include <QTextStream>
#include <QTimer>
#include <chrono>
#include <csignal>

namespace {

constexpr int kPanelWidth = 680;
constexpr int kPanelHeight = 492;

qint64 monotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

void printUsage() {
    QTextStream err(stderr);
    err << "omarchy-launcher — M0 native Wayland palette (Qt Quick + layer-shell-qt)\n\n"
        << "Usage:\n"
        << "  omarchy-launcher [serve] [options]   Run the warm launcher daemon\n"
        << "  omarchy-launcher toggle [options]    Toggle visibility of running daemon\n"
        << "  omarchy-launcher show [options]      Show the palette\n"
        << "  omarchy-launcher hide [options]      Hide the palette\n"
        << "  omarchy-launcher status [options]    Print daemon visibility and state\n"
        << "  omarchy-launcher stats [options]     Print open/key frameSwapped latency stats\n"
        << "  omarchy-launcher quit [options]      Stop the running daemon\n"
        << "  omarchy-launcher probe               Test Wayland layer-shell open/close\n\n"
        << "Options:\n"
        << "  --socket PATH              Override Unix control socket path\n"
        << "  --backend software|gpu     Select Qt Quick renderer (default: software)\n"
        << "  --start-hidden             Start daemon without mapping the panel\n"
        << "  --dismiss-on-blur          Hide panel when keyboard focus leaves\n"
        << "  --help, -h                 Show this help\n";
}

struct Options {
    QString cmd = QStringLiteral("serve");
    QString socketPath = IpcServer::defaultSocketPath();
    QString backend = QStringLiteral("software");
    bool backendExplicit = false;
    bool startHidden = false;
    bool dismissOnBlur = false;
    bool showHelp = false;
};

bool parseArgs(int argc, char *argv[], Options *out, QString *errOut) {
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QStringLiteral("--help") || a == QStringLiteral("-h")) {
            out->showHelp = true;
            return true;
        } else if (a == QStringLiteral("--start-hidden")) {
            out->startHidden = true;
        } else if (a == QStringLiteral("--dismiss-on-blur")) {
            out->dismissOnBlur = true;
        } else if (a == QStringLiteral("--socket")) {
            if (i + 1 >= argc) {
                *errOut = QStringLiteral("--socket requires a path");
                return false;
            }
            out->socketPath = QString::fromLocal8Bit(argv[++i]);
        } else if (a == QStringLiteral("--backend")) {
            if (i + 1 >= argc) {
                *errOut = QStringLiteral("--backend requires software or gpu");
                return false;
            }
            const QString val = QString::fromLocal8Bit(argv[++i]);
            if (val != QStringLiteral("software") && val != QStringLiteral("gpu")) {
                *errOut = QStringLiteral("invalid --backend '%1' (expected software or gpu)").arg(val);
                return false;
            }
            out->backend = val;
            out->backendExplicit = true;
        } else if (a == QStringLiteral("serve") || a == QStringLiteral("toggle") || a == QStringLiteral("show") ||
                   a == QStringLiteral("hide") || a == QStringLiteral("status") || a == QStringLiteral("stats") ||
                   a == QStringLiteral("quit") || a == QStringLiteral("probe")) {
            out->cmd = a;
        } else {
            *errOut = QStringLiteral("unknown argument '%1'").arg(a);
            return false;
        }
    }
    return true;
}

bool configureLayerShell(QQuickWindow *win) {
    if (!win)
        return false;
    auto *ls = LayerShellQt::Window::get(win);
    if (!ls)
        return false;
    ls->setScope(QStringLiteral("omarchy-launcher"));
    ls->setLayer(LayerShellQt::Window::LayerOverlay);
    ls->setAnchors(LayerShellQt::Window::AnchorNone);
    ls->setExclusiveZone(0);
    ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    ls->setDesiredSize(QSize(kPanelWidth, kPanelHeight));
    return true;
}

} // namespace

int main(int argc, char *argv[]) {
    Options opts;
    QString parseErr;
    if (!parseArgs(argc, argv, &opts, &parseErr)) {
        QTextStream(stderr) << "error: " << parseErr << '\n';
        printUsage();
        return 1;
    }
    if (opts.showHelp) {
        printUsage();
        return 0;
    }

    // IPC client commands need no display server or Qt Quick initialization.
    if (opts.cmd != QStringLiteral("serve") && opts.cmd != QStringLiteral("probe")) {
        return IpcServer::sendCommand(opts.socketPath, opts.cmd);
    }

    if (opts.backendExplicit) {
        if (opts.backend == QStringLiteral("software"))
            qputenv("QT_QUICK_BACKEND", "software");
        else
            qunsetenv("QT_QUICK_BACKEND");
    } else if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND")) {
        qputenv("QT_QUICK_BACKEND", "software");
    } else {
        const QString env = qEnvironmentVariable("QT_QUICK_BACKEND");
        opts.backend = (env == QStringLiteral("software")) ? QStringLiteral("software") : QStringLiteral("gpu");
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("omarchy-launcher"));
    app.setDesktopFileName(QStringLiteral("omarchy-launcher"));
    app.setQuitOnLastWindowClosed(false);

    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    std::signal(SIGTERM, [](int) { QCoreApplication::quit(); });

    Theme theme;
    Backend backend(opts.backend);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));

    if (engine.rootObjects().isEmpty()) {
        QTextStream(stderr) << "error: failed to load Main.qml\n";
        return 2;
    }

    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) {
        QTextStream(stderr) << "error: root QML object is not a QQuickWindow\n";
        return 2;
    }
    win->setColor(Qt::transparent);

    const bool isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    const bool hasLayerShell = isWayland && configureLayerShell(win);
    backend.setLayerShell(hasLayerShell);

    if (opts.cmd == QStringLiteral("probe")) {
        if (!hasLayerShell) {
            QTextStream(stderr) << "error: Wayland layer-shell is not available on platform '"
                                << QGuiApplication::platformName() << "'\n";
            return 3;
        }
        QObject::connect(win, &QQuickWindow::frameSwapped, &app, [&]() {
            QTextStream(stderr) << "ok: active Wayland overlay layer surface opened (" << opts.backend << ")\n";
            QTimer::singleShot(0, &app, &QCoreApplication::quit);
        });
        win->show();
        return app.exec();
    }

    qint64 pendingOpenStartNs = 0;
    QObject::connect(win, &QQuickWindow::frameSwapped, &backend, [&]() {
        if (pendingOpenStartNs > 0) {
            const qint64 dt = monotonicNs() - pendingOpenStartNs;
            pendingOpenStartNs = 0;
            if (dt >= 0)
                backend.recordOpenLatencyUs(static_cast<quint64>(dt / 1000));
        }
        backend.recordFrameRendered();
    });

    auto showPanel = [&]() {
        if (win->isVisible()) {
            win->requestActivate();
            return;
        }
        backend.resetForOpen();
        pendingOpenStartNs = monotonicNs();
        backend.setPanelVisible(true);
        win->show();
        win->requestActivate();
        QMetaObject::invokeMethod(win, "focusSearch", Qt::QueuedConnection);
    };

    auto hidePanel = [&]() {
        if (!win->isVisible())
            return;
        pendingOpenStartNs = 0;
        win->hide();
        backend.setPanelVisible(false);
        backend.recordHide();
    };

    QObject::connect(&backend, &Backend::dismissRequested, &app, hidePanel);
    QObject::connect(&backend, &Backend::executed, &app, [](const QString &outcome) {
        QTextStream(stderr) << "action: " << outcome << '\n';
    });

    if (opts.dismissOnBlur) {
        QObject::connect(win, &QWindow::activeChanged, &app, [&]() {
            if (win->isVisible() && !win->isActive())
                hidePanel();
        });
    }

    IpcServer server(opts.socketPath, [&](const QString &cmd) -> QString {
        if (cmd == QStringLiteral("toggle")) {
            if (win->isVisible()) {
                hidePanel();
                return QStringLiteral("ok hiding");
            }
            showPanel();
            return QStringLiteral("ok showing");
        }
        if (cmd == QStringLiteral("show")) {
            showPanel();
            return QStringLiteral("ok showing");
        }
        if (cmd == QStringLiteral("hide")) {
            hidePanel();
            return QStringLiteral("ok hiding");
        }
        if (cmd == QStringLiteral("status")) {
            return QStringLiteral("ok %1 backend=%2 query=%3")
                .arg(win->isVisible() ? QStringLiteral("visible") : QStringLiteral("hidden"),
                     backend.backendName())
                .arg(backend.query().size());
        }
        if (cmd == QStringLiteral("stats")) {
            return QStringLiteral("ok %1").arg(backend.statsLine());
        }
        if (cmd == QStringLiteral("ping")) {
            return QStringLiteral("ok pong");
        }
        if (cmd == QStringLiteral("quit")) {
            QTimer::singleShot(0, &app, &QCoreApplication::quit);
            return QStringLiteral("ok quitting");
        }
        return QStringLiteral("error unknown_command %1").arg(cmd);
    });

    QString ipcErr;
    if (!server.start(&ipcErr)) {
        QTextStream(stderr) << "error: " << ipcErr << '\n';
        return 1;
    }

    QTextStream(stderr) << "ready: socket=" << opts.socketPath
                        << " backend=" << opts.backend
                        << " layer_shell=" << (hasLayerShell ? "true" : "false")
                        << " visible=" << (!opts.startHidden ? "true" : "false") << '\n';

    if (!opts.startHidden)
        showPanel();

    return app.exec();
}
