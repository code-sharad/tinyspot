#include "backend.h"
#include "file_drag.h"
#include "hyprland.h"
#include "icon_provider.h"
#include "ipc.h"
#include "omarchy_controls.h"
#include "theme.h"
#include "tray_icon.h"

#include <LayerShellQt/Window>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QDrag>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QLocalSocket>
#include <QMimeData>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSize>
#include <QStandardPaths>
#include <QStringList>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <chrono>
#include <csignal>

namespace {

constexpr int kPanelWidth = 750;
constexpr int kPanelHeight = 475;

qint64 monotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

void printUsage() {
    QTextStream err(stderr);
    err << "tinyspot — M1 native Wayland palette (Qt Quick + layer-shell-qt)\n\n"
        << "Usage:\n"
        << "  tinyspot [serve] [options]      Run the warm launcher daemon\n"
        << "  tinyspot toggle [options]       Toggle visibility of running daemon\n"
        << "  tinyspot show [options]         Show the palette\n"
        << "  tinyspot hide [options]         Hide the palette\n"
        << "  tinyspot open [options]         Open TinySpot (Welcome Guide on first run)\n"
        << "  tinyspot onboarding [options]   Open the Welcome Guide\n"
        << "  tinyspot settings [options]     Show the palette on the Settings page\n"
        << "  tinyspot refresh [options]      Refresh apps, windows, bookmarks, and controls\n"
        << "  tinyspot status [options]       Print daemon visibility and state\n"
        << "  tinyspot stats [options]        Print open/key frameSwapped latency stats\n"
        << "  tinyspot quit [options]         Stop the running daemon\n"
        << "  tinyspot probe                  Test Wayland layer-shell open/close\n\n"
        << "Worktree IPC commands (tab-separated or space-separated args):\n"
        << "  register-worktree <path> [name]\n"
        << "  link-worktree <path> <editor|terminal> <0xaddr>\n"
        << "  unlink-worktree <path> <editor|terminal>\n\n"
        << "Options:\n"
        << "  --socket PATH              Override Unix control socket path\n"
        << "  --backend software|gpu     Select Qt Quick renderer (default: software)\n"
        << "  --sample                   Use M0 8-row sample dataset instead of live sources\n"
        << "  --start-hidden             Start daemon without mapping the panel\n"
        << "  --dismiss-on-blur          Hide panel when keyboard focus leaves\n"
        << "  --no-tray                  Do not register a system tray icon\n"
        << "  --help, -h                 Show this help\n";
}

struct Options {
    QString cmd = QStringLiteral("serve");
    QStringList cmdArgs;
    QString socketPath = IpcServer::defaultSocketPath();
    QString backend = QStringLiteral("software");
    bool backendExplicit = false;
    bool sampleMode = false;
    bool startHidden = false;
    bool dismissOnBlur = false;
    bool noTray = false;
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
        } else if (a == QStringLiteral("--no-tray")) {
            out->noTray = true;
        } else if (a == QStringLiteral("--sample")) {
            out->sampleMode = true;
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
                   a == QStringLiteral("hide") || a == QStringLiteral("open") || a == QStringLiteral("onboarding") ||
                   a == QStringLiteral("settings") || a == QStringLiteral("status") ||
                   a == QStringLiteral("stats") || a == QStringLiteral("refresh") || a == QStringLiteral("quit") ||
                   a == QStringLiteral("probe") || a == QStringLiteral("register-worktree") ||
                   a == QStringLiteral("link-worktree") || a == QStringLiteral("unlink-worktree")) {
            out->cmd = a;
            // Collect positional arguments for worktree IPC subcommands.
            if (a == QStringLiteral("register-worktree") || a == QStringLiteral("link-worktree") ||
                a == QStringLiteral("unlink-worktree")) {
                while (i + 1 < argc) {
                    const QString next = QString::fromLocal8Bit(argv[i + 1]);
                    if (next == QStringLiteral("--socket") || next == QStringLiteral("--help") || next == QStringLiteral("-h"))
                        break;
                    out->cmdArgs.push_back(next);
                    ++i;
                }
            }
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
    ls->setScope(QStringLiteral("tinyspot"));
    ls->setLayer(LayerShellQt::Window::LayerOverlay);
    ls->setAnchors(LayerShellQt::Window::AnchorNone);
    ls->setExclusiveZone(0);
    ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    ls->setDesiredSize(QSize(win->width() > 0 ? win->width() : kPanelWidth,
                             win->height() > 0 ? win->height() : kPanelHeight));
    auto syncDesiredSize = [win]() {
        if (auto *layer = LayerShellQt::Window::get(win))
            layer->setDesiredSize(QSize(win->width(), win->height()));
    };
    QObject::connect(win, &QQuickWindow::widthChanged, win, [syncDesiredSize](int) { syncDesiredSize(); });
    QObject::connect(win, &QQuickWindow::heightChanged, win, [syncDesiredSize](int) { syncDesiredSize(); });
    return true;
}

bool socketReachable(const QString &socketPath) {
    QLocalSocket probe;
    probe.connectToServer(socketPath);
    if (!probe.waitForConnected(120))
        return false;
    probe.disconnectFromServer();
    return true;
}

int sendWithAutoStart(const Options &opts, const QString &payload) {
    if (!socketReachable(opts.socketPath)) {
        QString exe = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
        if (exe.isEmpty())
            exe = QStandardPaths::findExecutable(QStringLiteral("tinyspot"));
        if (exe.isEmpty()) {
            QTextStream(stderr) << "error: could not find the tinyspot binary\n";
            return 1;
        }
        QStringList args{QStringLiteral("serve"), QStringLiteral("--start-hidden")};
        if (opts.backendExplicit)
            args << QStringLiteral("--backend") << opts.backend;
        if (opts.sampleMode)
            args << QStringLiteral("--sample");
        if (opts.dismissOnBlur)
            args << QStringLiteral("--dismiss-on-blur");
        if (opts.noTray)
            args << QStringLiteral("--no-tray");
        if (opts.socketPath != IpcServer::defaultSocketPath())
            args << QStringLiteral("--socket") << opts.socketPath;

        QProcess daemon;
        daemon.setProgram(exe);
        daemon.setArguments(args);
        daemon.setWorkingDirectory(QDir::homePath());
        daemon.setStandardInputFile(QProcess::nullDevice());
        daemon.setStandardOutputFile(QProcess::nullDevice());
        daemon.setStandardErrorFile(QProcess::nullDevice());
        if (!daemon.startDetached()) {
            QTextStream(stderr) << "error: could not start the tinyspot daemon\n";
            return 1;
        }
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 3000 && !socketReachable(opts.socketPath))
            QThread::msleep(50);
        if (!socketReachable(opts.socketPath)) {
            QTextStream(stderr) << "error: tinyspot daemon did not respond after starting\n";
            return 1;
        }
    }
    return IpcServer::sendCommand(opts.socketPath, payload);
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
        if (opts.cmd == QStringLiteral("open"))
            return sendWithAutoStart(opts, QStringLiteral("open"));
        if (opts.cmd == QStringLiteral("onboarding"))
            return sendWithAutoStart(opts, QStringLiteral("welcome"));
        QString payload = opts.cmd;
        if (!opts.cmdArgs.isEmpty())
            payload += QLatin1Char('\t') + opts.cmdArgs.join(QLatin1Char('\t'));
        return IpcServer::sendCommand(opts.socketPath, payload);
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
    app.setApplicationName(QStringLiteral("tinyspot"));
    app.setDesktopFileName(QStringLiteral("tinyspot"));
    app.setQuitOnLastWindowClosed(false);

    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    std::signal(SIGTERM, [](int) { QCoreApplication::quit(); });

    Theme theme;
    Backend backend(opts.backend, opts.sampleMode ? Backend::Mode::Sample : Backend::Mode::Live);
    theme.setAppearanceMode(backend.appearanceMode());
    theme.setSurfaceMode(backend.surfaceMode());
    theme.setThemeSelection(backend.themeId());
    theme.setRadiusOverride(backend.cornerRadiusOverride());
    QObject::connect(&backend, &Backend::themeSettingChanged, &theme, &Theme::setThemeSelection);
    QObject::connect(&backend, &Backend::appearanceSettingChanged, &theme, &Theme::setAppearanceMode);
    QObject::connect(&backend, &Backend::surfaceSettingChanged, &theme, &Theme::setSurfaceMode);
    QObject::connect(&backend, &Backend::cornerRadiusSettingChanged, &theme, &Theme::setRadiusOverride);
    if (!opts.sampleMode)
        backend.hyprland()->startEventStream();
    QQmlApplicationEngine engine;
    installIconImageProvider(engine);
    engine.addImageProvider(QStringLiteral("filepreview"), backend.createFilePreviewImageProvider());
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

    const QString lookShotPath = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    if (!lookShotPath.isEmpty()) {
        if (const QString lookSurface = qEnvironmentVariable("OMARCHY_LOOK_SURFACE"); !lookSurface.isEmpty())
            backend.setSurfaceMode(lookSurface);
        if (const QString lookAppearance = qEnvironmentVariable("OMARCHY_LOOK_APPEARANCE"); !lookAppearance.isEmpty())
            backend.setAppearanceMode(lookAppearance);
        if (const QString lookTheme = qEnvironmentVariable("OMARCHY_LOOK_THEME"); !lookTheme.isEmpty())
            theme.setThemeSelection(lookTheme);
        if (const QString lookRadius = qEnvironmentVariable("OMARCHY_LOOK_RADIUS"); !lookRadius.isEmpty())
            theme.setRadiusForPreview(lookRadius.toInt());
        if (const QString lookQuery = qEnvironmentVariable("OMARCHY_LOOK_QUERY"); !lookQuery.isEmpty())
            backend.setQuery(lookQuery);
        if (const QString lookSelect = qEnvironmentVariable("OMARCHY_LOOK_SELECT"); !lookSelect.isEmpty())
            backend.setSelectedIndex(lookSelect.toInt());
        if (qEnvironmentVariableIntValue("OMARCHY_LOOK_ACTIONS") > 0)
            backend.openActions();
        if (qEnvironmentVariableIntValue("OMARCHY_LOOK_SETTINGS") > 0)
            backend.openSettings();
        if (qEnvironmentVariableIntValue("OMARCHY_LOOK_OPTIONS") > 0
            || qEnvironmentVariableIntValue("OMARCHY_LOOK_APP_MENU") > 0)
            QMetaObject::invokeMethod(win, "toggleOptions");
        if (qEnvironmentVariableIntValue("OMARCHY_LOOK_HIDE_FOOTER") > 0)
            backend.setShowFooterStrip(false);
        const bool lookOnboarding = qEnvironmentVariableIntValue("OMARCHY_LOOK_ONBOARDING") > 0;
        if (lookOnboarding) {
            backend.openOnboarding();
            const int lookStep = qEnvironmentVariableIntValue("OMARCHY_LOOK_ONBOARDING_STEP");
            if (lookStep > 0) {
                QTimer::singleShot(60, win, [win, lookStep]() {
                    if (auto *view = win->findChild<QQuickItem *>(QStringLiteral("onboardingView")))
                        view->setProperty("currentStep", lookStep);
                });
            }
        }
        if (qEnvironmentVariableIntValue("OMARCHY_LOOK_EMOJI_MENU") > 0)
            QMetaObject::invokeMethod(win, "toggleEmojiMenu");
        if (const int lookTab = qEnvironmentVariableIntValue("OMARCHY_LOOK_TAB"); lookTab > 0) {
            QTimer::singleShot(60, win, [win, lookTab]() {
                if (auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView")))
                    settingsView->setProperty("activeTab", lookTab);
            });
        }
        if (const QString lookKeys = qEnvironmentVariable("OMARCHY_LOOK_KEYS"); !lookKeys.isEmpty()) {
            const QStringList tokens = lookKeys.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            for (const QString &tok : tokens) {
                if (tok.compare(QStringLiteral("Down"), Qt::CaseInsensitive) == 0)
                    backend.moveSelection(1);
                else if (tok.compare(QStringLiteral("Up"), Qt::CaseInsensitive) == 0)
                    backend.moveSelection(-1);
                else if (tok.compare(QStringLiteral("Ctrl+K"), Qt::CaseInsensitive) == 0)
                    backend.toggleActions();
                else if (tok.compare(QStringLiteral("Escape"), Qt::CaseInsensitive) == 0)
                    QMetaObject::invokeMethod(win, "handleEscape");
            }
        }
        win->setColor(Qt::transparent);
        backend.setPanelVisible(true);
        win->show();
        QTimer::singleShot(lookOnboarding ? 1150 : 160, &app, [win, lookShotPath]() {
            const QImage img = win->grabWindow();
            if (!img.save(lookShotPath)) {
                QTextStream(stderr) << "error: failed to save screenshot to " << lookShotPath << '\n';
                QCoreApplication::exit(4);
                return;
            }
            QCoreApplication::quit();
        });
        return app.exec();
    }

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

    auto showPanel = [&](bool focusSearchOnOpen = true, bool forceOnboarding = false) {
        if (win->isVisible()) {
            if (forceOnboarding && !backend.onboardingOpen())
                backend.openOnboarding();
            win->requestActivate();
            return;
        }
        backend.resetForOpen();
        pendingOpenStartNs = monotonicNs();
        backend.setPanelVisible(true);
        if (forceOnboarding || !backend.hasCompletedOnboarding())
            backend.openOnboarding();
        win->show();
        win->requestActivate();
        if (!backend.onboardingOpen() && focusSearchOnOpen)
            QMetaObject::invokeMethod(win, "focusSearch", Qt::QueuedConnection);
    };

    bool draggingFile = false;
    auto hidePanel = [&]() {
        if (!win->isVisible())
            return;
        pendingOpenStartNs = 0;
        win->hide();
        backend.clearSensitiveCaches();
        backend.setPanelVisible(false);
        backend.recordHide();
    };

    // Keep the source surface mapped until Wayland finishes the transfer.
    // The delegate can disappear while exec() processes events.
    QObject::connect(&backend, &Backend::fileDragRequested, win, [&](const QUrl &url) {
        if (draggingFile || !(QGuiApplication::mouseButtons() & Qt::LeftButton))
            return;
        const auto generation = backend.queryGeneration();
        auto *drag = new QDrag(win);
        auto *mime = new QMimeData;
        mime->setUrls({url});
        drag->setMimeData(mime);
        drag->setPixmap(FileDragPresentation::badge(url.fileName(), theme, win->devicePixelRatio()));
        drag->setHotSpot(QPoint(-12, -14));
        draggingFile = true;
        FileDragPresentation presentation(*win, backend.reducedMotion());
        const auto action = presentation.exec(drag);
        draggingFile = false;
        if (action == Qt::CopyAction && backend.queryGeneration() == generation)
            hidePanel();
    });

    QObject::connect(&backend, &Backend::dismissRequested, &app, hidePanel);
    QObject::connect(&backend, &Backend::executed, &app, [](const QString &outcome) {
        QTextStream(stderr) << "action: " << outcome << '\n';
    });

    QObject::connect(win, &QWindow::activeChanged, &app, [&]() {
        if (!draggingFile && (opts.dismissOnBlur || backend.closeOnBlur()) && !backend.onboardingOpen() &&
            win->isVisible() && !win->isActive())
            hidePanel();
    });

    auto refreshAll = [&]() {
        backend.reloadDesktopApps();
        backend.rescanBookmarks();
        backend.rescanFiles();
        backend.omarchyControls()->refreshCommandAvailability();
        backend.refreshLiveState();
    };

    auto openWelcomeForUser = [&]() {
        if (!win->isVisible()) {
            showPanel(false, true);
            return;
        }
        backend.openOnboarding();
        win->requestActivate();
    };

    auto openSettingsForUser = [&]() {
        if (win->isVisible() && backend.onboardingOpen()) {
            win->requestActivate();
            return;
        }
        if (!backend.hasCompletedOnboarding()) {
            showPanel(false);
            return;
        }
        showPanel(false);
        backend.openSettings();
    };

    IpcServer server(opts.socketPath, [&](const QString &rawCmd) -> QString {
        const QStringList parts = rawCmd.contains(QLatin1Char('\t'))
            ? rawCmd.split(QLatin1Char('\t'), Qt::KeepEmptyParts)
            : rawCmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const QString cmd = parts.isEmpty() ? QString() : parts.constFirst();

        if (cmd == QStringLiteral("toggle")) {
            if (backend.onboardingOpen()) {
                if (!win->isVisible())
                    showPanel();
                backend.noteShortcutActivated();
                win->requestActivate();
                return QStringLiteral("ok shortcut");
            }
            if (win->isVisible()) {
                hidePanel();
                return QStringLiteral("ok hiding");
            }
            showPanel();
            return QStringLiteral("ok showing");
        }
        if (cmd == QStringLiteral("show") || cmd == QStringLiteral("open")) {
            showPanel();
            return backend.onboardingOpen() ? QStringLiteral("ok onboarding")
                                            : QStringLiteral("ok showing");
        }
        if (cmd == QStringLiteral("welcome")) {
            openWelcomeForUser();
            return QStringLiteral("ok onboarding");
        }
        if (cmd == QStringLiteral("settings")) {
            openSettingsForUser();
            return backend.onboardingOpen() ? QStringLiteral("ok onboarding")
                                            : QStringLiteral("ok settings");
        }
        if (cmd == QStringLiteral("hide")) {
            hidePanel();
            return QStringLiteral("ok hiding");
        }
        if (cmd == QStringLiteral("refresh")) {
            refreshAll();
            return QStringLiteral("ok refreshed");
        }
        if (cmd == QStringLiteral("register-worktree")) {
            if (parts.size() < 2)
                return QStringLiteral("error usage register-worktree <path> [name]");
            const QString wtPath = parts.at(1);
            const QString wtName = parts.size() >= 3 ? parts.at(2) : QString();
            QString err;
            if (!backend.registerWorktree(wtPath, wtName, &err))
                return QStringLiteral("error %1").arg(err);
            return QStringLiteral("ok registered");
        }
        if (cmd == QStringLiteral("link-worktree")) {
            if (parts.size() < 4)
                return QStringLiteral("error usage link-worktree <path> <editor|terminal> <0xaddr>");
            QString err;
            if (!backend.linkWorktreeWindow(parts.at(1), parts.at(2), parts.at(3), &err))
                return QStringLiteral("error %1").arg(err);
            return QStringLiteral("ok linked");
        }
        if (cmd == QStringLiteral("unlink-worktree")) {
            if (parts.size() < 3)
                return QStringLiteral("error usage unlink-worktree <path> <editor|terminal>");
            if (!backend.unlinkWorktreeWindow(parts.at(1), parts.at(2)))
                return QStringLiteral("error not_linked");
            return QStringLiteral("ok unlinked");
        }
        if (cmd == QStringLiteral("status")) {
            return QStringLiteral("ok %1 backend=%2 mode=%3 windows=%4 query=%5 onboarding=%6")
                .arg(win->isVisible() ? QStringLiteral("visible") : QStringLiteral("hidden"),
                     backend.backendName(),
                     backend.liveMode() ? QStringLiteral("live") : QStringLiteral("sample"),
                     backend.windowsAvailable() ? QStringLiteral("ok") : QStringLiteral("unavailable"))
                .arg(backend.query().size())
                .arg(backend.onboardingOpen() ? 1 : 0);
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

    TrayIcon tray;
    auto restartDaemon = [&]() {
        // When supervised by the transient systemd user unit, ask systemd to restart it
        // cleanly so the replacement is not torn down with the current cgroup.
        if (qEnvironmentVariableIsSet("INVOCATION_ID")) {
            QProcess check;
            check.start(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"), QStringLiteral("show"),
                         QStringLiteral("-p"), QStringLiteral("MainPID"),
                         QStringLiteral("--value"), QStringLiteral("tinyspot.service")});
            if (check.waitForFinished(1500) && check.exitStatus() == QProcess::NormalExit && check.exitCode() == 0) {
                const qint64 unitPid = QString::fromUtf8(check.readAllStandardOutput()).trimmed().toLongLong();
                if (unitPid == QCoreApplication::applicationPid()) {
                    QProcess::startDetached(QStringLiteral("systemctl"),
                                            {QStringLiteral("--user"), QStringLiteral("restart"),
                                             QStringLiteral("tinyspot.service")},
                                            QDir::homePath());
                    return;
                }
            }
        }

        QStringList restartArgs{QStringLiteral("serve"), QStringLiteral("--start-hidden")};
        if (opts.backendExplicit) {
            restartArgs.push_back(QStringLiteral("--backend"));
            restartArgs.push_back(opts.backend);
        }
        if (opts.sampleMode)
            restartArgs.push_back(QStringLiteral("--sample"));
        if (opts.dismissOnBlur)
            restartArgs.push_back(QStringLiteral("--dismiss-on-blur"));
        if (opts.noTray)
            restartArgs.push_back(QStringLiteral("--no-tray"));
        if (opts.socketPath != IpcServer::defaultSocketPath()) {
            restartArgs.push_back(QStringLiteral("--socket"));
            restartArgs.push_back(opts.socketPath);
        }

        tray.stop();
        server.stop();
        if (QProcess::startDetached(QCoreApplication::applicationFilePath(), restartArgs, QDir::homePath())) {
            QTimer::singleShot(0, &app, &QCoreApplication::quit);
        } else {
            QTextStream(stderr) << "error: failed to restart tinyspot\n";
            server.start();
            if (!opts.noTray)
                tray.start();
        }
    };

    if (!opts.noTray) {
        tray.setPanelVisible(win->isVisible());
        QObject::connect(&backend, &Backend::panelVisibleChanged, &tray, [&]() {
            tray.setPanelVisible(backend.panelVisible());
        });
        QObject::connect(&tray, &TrayIcon::toggleRequested, &app, [&]() {
            if (backend.onboardingOpen() && win->isVisible()) {
                win->requestActivate();
                return;
            }
            if (win->isVisible())
                hidePanel();
            else
                showPanel();
        });
        QObject::connect(&tray, &TrayIcon::openSettingsRequested, &app, openSettingsForUser);
        QObject::connect(&tray, &TrayIcon::refreshRequested, &app, refreshAll);
        QObject::connect(&tray, &TrayIcon::restartRequested, &app, restartDaemon);
        QObject::connect(&tray, &TrayIcon::quitRequested, &app, &QCoreApplication::quit);
        tray.start();
    }

    QTextStream(stderr) << "ready: socket=" << opts.socketPath
                        << " backend=" << opts.backend
                        << " layer_shell=" << (hasLayerShell ? "true" : "false")
                        << " visible=" << (!opts.startHidden ? "true" : "false") << '\n';

    if (!opts.startHidden)
        showPanel();

    return app.exec();
}
