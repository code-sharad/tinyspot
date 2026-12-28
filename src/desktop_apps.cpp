#include "desktop_apps.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <array>
#include <utility>

namespace {

bool isFieldCodeChar(QChar c) {
    switch (c.unicode()) {
    case u'f':
    case u'F':
    case u'u':
    case u'U':
    case u'i':
    case u'c':
    case u'k':
    case u'd':
    case u'D':
    case u'n':
    case u'N':
    case u'v':
    case u'm':
        return true;
    default:
        return false;
    }
}

bool matchesSupportedDesktop(const QString &listValue) {
    const QStringList items = listValue.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &item : items) {
        const QString name = item.trimmed();
        if (name.compare(QLatin1String("Hyprland"), Qt::CaseInsensitive) == 0 ||
            name.compare(QLatin1String("Omarchy"), Qt::CaseInsensitive) == 0 ||
            name.compare(QLatin1String("wlroots"), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

QStringList DesktopApps::defaultApplicationDirs() {
    QStringList dirs;
    QSet<QString> seen;

    auto addAppDir = [&dirs, &seen](const QString &dataDir) {
        const QString trimmed = dataDir.trimmed();
        if (trimmed.isEmpty()) {
            return;
        }
        const QString appDir = QDir::cleanPath(trimmed + QStringLiteral("/applications"));
        if (!seen.contains(appDir)) {
            seen.insert(appDir);
            dirs.append(appDir);
        }
    };

    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME").trimmed();
    if (dataHome.isEmpty()) {
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    }
    addAppDir(dataHome);

    QString dataDirs = qEnvironmentVariable("XDG_DATA_DIRS").trimmed();
    if (dataDirs.isEmpty()) {
        dataDirs = QStringLiteral("/usr/local/share:/usr/share");
    }
    const QStringList splitDirs = dataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &dir : splitDirs) {
        addAppDir(dir);
    }

    return dirs;
}

bool DesktopApps::splitExecLine(const QString &execRaw,
                                QString *programOut,
                                QStringList *argsOut) {
    if (programOut) {
        programOut->clear();
    }
    if (argsOut) {
        argsOut->clear();
    }

    struct RawToken {
        QString value;
        bool quoted = false;
    };

    QVector<RawToken> rawTokens;
    QString current;
    bool inToken = false;
    bool tokenQuoted = false;
    bool inSingle = false;
    bool inDouble = false;

    for (qsizetype i = 0; i < execRaw.size(); ++i) {
        const QChar ch = execRaw.at(i);

        if (inSingle) {
            if (ch == QLatin1Char('\'')) {
                inSingle = false;
            } else {
                current.append(ch);
            }
            continue;
        }

        if (inDouble) {
            if (ch == QLatin1Char('"')) {
                inDouble = false;
            } else if (ch == QLatin1Char('\\')) {
                if (i + 1 >= execRaw.size()) {
                    return false;
                }
                current.append(execRaw.at(++i));
            } else {
                current.append(ch);
            }
            continue;
        }

        if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t')) {
            if (inToken) {
                rawTokens.append(RawToken{current, tokenQuoted});
                current.clear();
                inToken = false;
                tokenQuoted = false;
            }
        } else if (ch == QLatin1Char('\'')) {
            inSingle = true;
            inToken = true;
            tokenQuoted = true;
        } else if (ch == QLatin1Char('"')) {
            inDouble = true;
            inToken = true;
            tokenQuoted = true;
        } else if (ch == QLatin1Char('\\')) {
            if (i + 1 >= execRaw.size()) {
                return false;
            }
            current.append(execRaw.at(++i));
            inToken = true;
        } else {
            current.append(ch);
            inToken = true;
        }
    }

    if (inSingle || inDouble) {
        return false;
    }

    if (inToken) {
        rawTokens.append(RawToken{current, tokenQuoted});
    }

    QStringList finalTokens;
    finalTokens.reserve(rawTokens.size());

    for (const RawToken &tok : rawTokens) {
        QString processed;
        processed.reserve(tok.value.size());
        bool strippedFieldCode = false;

        for (qsizetype i = 0; i < tok.value.size(); ++i) {
            const QChar ch = tok.value.at(i);
            if (ch == QLatin1Char('%') && i + 1 < tok.value.size()) {
                const QChar next = tok.value.at(i + 1);
                if (next == QLatin1Char('%')) {
                    processed.append(QLatin1Char('%'));
                    ++i;
                    continue;
                }
                if (isFieldCodeChar(next)) {
                    strippedFieldCode = true;
                    ++i;
                    continue;
                }
            }
            processed.append(ch);
        }

        if (processed.isEmpty() && strippedFieldCode) {
            continue;
        }
        if (processed.isEmpty() && !tok.quoted) {
            continue;
        }
        finalTokens.append(processed);
    }

    if (finalTokens.isEmpty() || finalTokens.first().isEmpty()) {
        return false;
    }

    if (programOut) {
        *programOut = finalTokens.first();
    }
    if (argsOut) {
        *argsOut = finalTokens.mid(1);
    }
    return true;
}

bool DesktopApps::parseDesktopEntry(const QString &filePath,
                                    const QString &desktopId,
                                    const QString &content,
                                    DesktopApp *out) {
    if (!out) {
        return false;
    }

    DesktopApp parsed;
    parsed.desktopFile = filePath;
    parsed.id = desktopId;

    bool inDesktopEntry = false;
    bool sawDesktopEntry = false;
    QString currentActionId;
    QStringList actionOrder;
    QHash<QString, DesktopAppAction> rawActions;
    QString type;
    bool hidden = false;
    bool noDisplay = false;
    bool hasOnlyShowIn = false;
    QString onlyShowIn;
    bool hasNotShowIn = false;
    QString notShowIn;

    const QStringList lines = content.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }

        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            inDesktopEntry = (line == QLatin1String("[Desktop Entry]"));
            if (inDesktopEntry) {
                sawDesktopEntry = true;
            }
            static const QString kActionPrefix = QStringLiteral("[Desktop Action ");
            if (line.startsWith(kActionPrefix)) {
                currentActionId = line.mid(kActionPrefix.size(),
                                           line.size() - kActionPrefix.size() - 1).trimmed();
                if (!currentActionId.isEmpty() && !rawActions.contains(currentActionId)) {
                    DesktopAppAction act;
                    act.id = currentActionId;
                    rawActions.insert(currentActionId, act);
                }
            } else {
                currentActionId.clear();
            }
            continue;
        }

        if (!inDesktopEntry && currentActionId.isEmpty()) {
            continue;
        }

        const qsizetype eqIdx = line.indexOf(QLatin1Char('='));
        if (eqIdx <= 0) {
            continue;
        }

        const QString key = line.left(eqIdx).trimmed();
        if (key.contains(QLatin1Char('['))) {
            continue;
        }
        const QString value = line.mid(eqIdx + 1).trimmed();

        if (!currentActionId.isEmpty()) {
            auto it = rawActions.find(currentActionId);
            if (it == rawActions.end()) {
                continue;
            }
            if (key == QLatin1String("Name")) {
                it->name = value;
            } else if (key == QLatin1String("Exec")) {
                it->execRaw = value;
            }
            continue;
        }

        if (key == QLatin1String("Type")) {
            type = value;
        } else if (key == QLatin1String("Hidden")) {
            hidden = (value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("NoDisplay")) {
            noDisplay = (value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("OnlyShowIn")) {
            hasOnlyShowIn = true;
            onlyShowIn = value;
        } else if (key == QLatin1String("NotShowIn")) {
            hasNotShowIn = true;
            notShowIn = value;
        } else if (key == QLatin1String("Name")) {
            parsed.name = value;
        } else if (key == QLatin1String("GenericName")) {
            parsed.genericName = value;
        } else if (key == QLatin1String("Comment")) {
            parsed.comment = value;
        } else if (key == QLatin1String("Keywords")) {
            parsed.keywords.clear();
            const QStringList parts = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
            for (const QString &part : parts) {
                const QString kw = part.trimmed();
                if (!kw.isEmpty()) {
                    parsed.keywords.append(kw);
                }
            }
        } else if (key == QLatin1String("Exec")) {
            parsed.execRaw = value;
        } else if (key == QLatin1String("Icon")) {
            parsed.icon = value;
        } else if (key == QLatin1String("StartupWMClass")) {
            parsed.wmClass = value;
        } else if (key == QLatin1String("Path")) {
            parsed.workingPath = value;
        } else if (key == QLatin1String("Terminal")) {
            parsed.terminal = (value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("Actions")) {
            actionOrder.clear();
            const QStringList parts = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
            for (const QString &part : parts) {
                const QString id = part.trimmed();
                if (!id.isEmpty()) {
                    actionOrder.append(id);
                }
            }
        }
    }

    if (!sawDesktopEntry || type != QLatin1String("Application")) {
        return false;
    }
    if (hidden || noDisplay) {
        return false;
    }
    if (hasOnlyShowIn && !matchesSupportedDesktop(onlyShowIn)) {
        return false;
    }
    if (hasNotShowIn && matchesSupportedDesktop(notShowIn)) {
        return false;
    }
    if (!splitExecLine(parsed.execRaw, &parsed.program, &parsed.args)) {
        return false;
    }

    for (const QString &actId : actionOrder) {
        auto it = rawActions.find(actId);
        if (it == rawActions.end() || it->name.isEmpty() || it->execRaw.isEmpty()) {
            continue;
        }
        if (it->execRaw == parsed.execRaw) {
            continue;
        }
        if (!splitExecLine(it->execRaw, &it->program, &it->args)) {
            continue;
        }
        parsed.actions.append(*it);
        if (parsed.actions.size() >= 4) {
            break;
        }
    }

    *out = std::move(parsed);
    return true;
}

QVector<DesktopApp> DesktopApps::scanDirectories(const QStringList &dirs) {
    QVector<DesktopApp> apps;
    QSet<QString> seenIds;

    for (const QString &dirPath : dirs) {
        const QFileInfo dirInfo(dirPath);
        if (!dirInfo.exists() || !dirInfo.isDir()) {
            continue;
        }

        const QDir baseDir(dirPath);
        QDirIterator it(dirPath,
                        QStringList{QStringLiteral("*.desktop")},
                        QDir::Files | QDir::Readable,
                        QDirIterator::Subdirectories);

        while (it.hasNext()) {
            const QString filePath = it.next();
            QString desktopId = baseDir.relativeFilePath(filePath);
            if (desktopId.endsWith(QLatin1String(".desktop"))) {
                desktopId.chop(8);
            }
            desktopId.replace(QLatin1Char('/'), QLatin1Char('-'));

            if (desktopId.isEmpty() || seenIds.contains(desktopId)) {
                continue;
            }

            QFile file(filePath);
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }

            seenIds.insert(desktopId);

            const QString content = QString::fromUtf8(file.readAll());
            DesktopApp app;
            if (parseDesktopEntry(filePath, desktopId, content, &app)) {
                apps.append(std::move(app));
            }
        }
    }

    std::sort(apps.begin(), apps.end(), [](const DesktopApp &a, const DesktopApp &b) {
        const QString aName = a.name.toLower();
        const QString bName = b.name.toLower();
        if (aName != bName) {
            return aName < bName;
        }
        return a.id < b.id;
    });

    return apps;
}

QVector<DesktopApp> DesktopApps::scanDefaultDirectories() {
    return scanDirectories(defaultApplicationDirs());
}

namespace {

QString stripIconExt(const QString &name) {
    for (const QLatin1String ext : {QLatin1String(".png"), QLatin1String(".svg"),
                                    QLatin1String(".svgz"), QLatin1String(".xpm")}) {
        if (name.endsWith(ext, Qt::CaseInsensitive))
            return name.left(name.size() - ext.size());
    }
    return name;
}

QString probeIconBasePath(const QString &dirPath, const QString &bareName, bool hasExt, const QString &rawName) {
    if (hasExt) {
        const QString full = dirPath + QLatin1Char('/') + rawName;
        if (QFileInfo::exists(full))
            return full;
    }
    for (const QLatin1String ext : {QLatin1String(".png"), QLatin1String(".svg"), QLatin1String(".xpm")}) {
        const QString full = dirPath + QLatin1Char('/') + bareName + ext;
        if (QFileInfo::exists(full))
            return full;
    }
    return {};
}

} // namespace

void DesktopApps::resolveIconUrls(QVector<DesktopApp> &apps) {
    bool anyUnresolved = false;
    for (DesktopApp &app : apps) {
        const QString raw = app.icon.trimmed();
        if (raw.isEmpty() || !app.iconUrl.isEmpty())
            continue;
        if (raw.startsWith(QLatin1Char('/'))) {
            if (QFileInfo::exists(raw))
                app.iconUrl = QUrl::fromLocalFile(raw).toString();
            continue;
        }
        anyUnresolved = true;
    }

    if (!anyUnresolved)
        return;

    QStringList dataDirs;
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME").trimmed();
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    dataDirs.append(dataHome);

    QString xdgDirs = qEnvironmentVariable("XDG_DATA_DIRS").trimmed();
    if (xdgDirs.isEmpty())
        xdgDirs = QStringLiteral("/usr/local/share:/usr/share");
    for (const QString &d : xdgDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
        const QString clean = QDir::cleanPath(d.trimmed());
        if (!clean.isEmpty() && !dataDirs.contains(clean))
            dataDirs.append(clean);
    }

    // Build only the existing candidate directories once (avoids recursive tree walks).
    QStringList searchDirs;
    auto addIfDir = [&](const QString &dir) {
        if (QFileInfo(dir).isDir())
            searchDirs.append(dir);
    };

    const QStringList hicolorSubdirs = {
        QStringLiteral("48x48/apps"),
        QStringLiteral("32x32/apps"),
        QStringLiteral("64x64/apps"),
        QStringLiteral("scalable/apps"),
        QStringLiteral("128x128/apps"),
        QStringLiteral("24x24/apps"),
        QStringLiteral("256x256/apps"),
        QStringLiteral("16x16/apps"),
        QStringLiteral("512x512/apps"),
        QStringLiteral("48x48/devices"),
        QStringLiteral("scalable/devices"),
        QStringLiteral("48x48/categories"),
        QStringLiteral("scalable/categories"),
    };
    for (const QString &sub : hicolorSubdirs) {
        for (const QString &dataDir : dataDirs)
            addIfDir(dataDir + QStringLiteral("/icons/hicolor/") + sub);
    }

    addIfDir(QDir::homePath() + QStringLiteral("/.local/share/pixmaps"));
    addIfDir(QStringLiteral("/usr/share/pixmaps"));

    const QStringList fallbackThemes = {
        QStringLiteral("breeze-dark"),
        QStringLiteral("Adwaita"),
        QStringLiteral("breeze"),
        QStringLiteral("elementary"),
        QStringLiteral("AdwaitaLegacy"),
    };
    const QStringList fallbackSubdirs = {
        QStringLiteral("apps/48"),
        QStringLiteral("apps/scalable"),
        QStringLiteral("apps/32"),
        QStringLiteral("apps/64"),
        QStringLiteral("scalable/apps"),
        QStringLiteral("48x48/apps"),
        QStringLiteral("devices/48"),
        QStringLiteral("scalable/devices"),
        QStringLiteral("categories/48"),
        QStringLiteral("scalable/categories"),
        QStringLiteral("places/48"),
        QStringLiteral("scalable/places"),
        QStringLiteral("apps/24"),
        QStringLiteral("apps/22"),
        QStringLiteral("apps/16"),
    };
    for (const QString &theme : fallbackThemes) {
        for (const QString &dataDir : dataDirs) {
            const QString root = dataDir + QStringLiteral("/icons/") + theme;
            if (!QFileInfo(root).isDir())
                continue;
            for (const QString &sub : fallbackSubdirs)
                addIfDir(root + QLatin1Char('/') + sub);
        }
    }

    // Small per-reload cache for duplicate icons (e.g. multiple Thunar/foot entries).
    QHash<QString, QString> cache;
    for (DesktopApp &app : apps) {
        if (!app.iconUrl.isEmpty())
            continue;
        const QString raw = app.icon.trimmed();
        if (raw.isEmpty())
            continue;

        auto cached = cache.constFind(raw);
        if (cached != cache.constEnd()) {
            app.iconUrl = *cached;
            continue;
        }

        const QString bare = stripIconExt(raw);
        const bool hasExt = (bare != raw);
        QString resolved;
        for (const QString &dir : searchDirs) {
            const QString found = probeIconBasePath(dir, bare, hasExt, raw);
            if (!found.isEmpty()) {
                resolved = QUrl::fromLocalFile(found).toString();
                break;
            }
        }
        cache.insert(raw, resolved);
        app.iconUrl = resolved;
    }
}

bool DesktopApps::matchesWindowClass(const DesktopApp &app, const HyprlandWindow &win) {
    const QString winClass = win.windowClass.trimmed().toLower();
    const QString initClass = win.initialClass.trimmed().toLower();
    if (winClass.isEmpty() && initClass.isEmpty()) {
        return false;
    }

    const QString wmClass = app.wmClass.trimmed().toLower();
    const QString idLower = app.id.trimmed().toLower();
    const QString trimmedProgram = app.program.trimmed();
    const QString programBase = trimmedProgram.isEmpty()
        ? QString()
        : QFileInfo(trimmedProgram).fileName().trimmed().toLower();
    const QString nameLower = app.name.trimmed().toLower();

    auto matchesOne = [&](const QString &cls) -> bool {
        if (cls.isEmpty()) {
            return false;
        }
        if ((!wmClass.isEmpty() && wmClass == cls) ||
            (!idLower.isEmpty() && idLower == cls) ||
            (!programBase.isEmpty() && programBase == cls) ||
            (!nameLower.isEmpty() && nameLower == cls)) {
            return true;
        }
        if (!idLower.isEmpty() && idLower.endsWith(QLatin1Char('.') + cls)) {
            return true;
        }
        return false;
    };

    return matchesOne(winClass) || matchesOne(initClass);
}

namespace {

bool launchProgramWithAppContext(const DesktopApp &app,
                                 const QString &program,
                                 const QStringList &args,
                                 QString *errorOut) {
    if (errorOut) {
        errorOut->clear();
    }

    if (program.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Application has no executable program.");
        }
        return false;
    }

    QString launchProgram = program;
    QStringList launchArgs = args;

    if (app.terminal) {
        static constexpr std::array<QLatin1String, 5> kTerminals = {
            QLatin1String("xdg-terminal-exec"),
            QLatin1String("ghostty"),
            QLatin1String("foot"),
            QLatin1String("kitty"),
            QLatin1String("alacritty"),
        };

        QString termExe;
        QLatin1String termName("");
        for (const QLatin1String candidate : kTerminals) {
            const QString found = QStandardPaths::findExecutable(candidate);
            if (!found.isEmpty()) {
                termExe = found;
                termName = candidate;
                break;
            }
        }

        if (termExe.isEmpty()) {
            if (errorOut) {
                *errorOut = QStringLiteral("No supported terminal emulator found in PATH.");
            }
            return false;
        }

        launchArgs.prepend(program);
        if (termName != QLatin1String("xdg-terminal-exec")) {
            launchArgs.prepend(QStringLiteral("-e"));
        }
        launchProgram = termExe;
    }

    // Desktop entries without Path= should launch from the user's home directory,
    // never from the launcher daemon's own working directory.
    QString workingDir = app.workingPath.trimmed();
    if (workingDir == QLatin1Char('~'))
        workingDir = QDir::homePath();
    else if (workingDir.startsWith(QLatin1String("~/")))
        workingDir = QDir::homePath() + workingDir.mid(1);
    if (!workingDir.isEmpty() && (!QDir::isAbsolutePath(workingDir) || !QFileInfo(workingDir).isDir()))
        workingDir.clear();
    if (workingDir.isEmpty())
        workingDir = QDir::homePath();

    if (!QProcess::startDetached(launchProgram, launchArgs, workingDir)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to launch %1").arg(launchProgram);
        }
        return false;
    }

    return true;
}

} // namespace

bool DesktopApps::launchApp(const DesktopApp &app, QString *errorOut) {
    return launchProgramWithAppContext(app, app.program, app.args, errorOut);
}

bool DesktopApps::launchAppAction(const DesktopApp &app,
                                  const QString &actionId,
                                  QString *errorOut) {
    for (const DesktopAppAction &act : app.actions) {
        if (act.id == actionId) {
            return launchProgramWithAppContext(app, act.program, act.args, errorOut);
        }
    }
    if (errorOut) {
        *errorOut = QStringLiteral("Desktop action not found.");
    }
    return false;
}
