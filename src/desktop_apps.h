#pragma once

#include "models.h"

#include <QString>
#include <QStringList>
#include <QVector>

class DesktopApps {
public:
    static QStringList defaultApplicationDirs();
    static bool parseDesktopEntry(const QString &filePath,
                                  const QString &desktopId,
                                  const QString &content,
                                  DesktopApp *out);
    static bool splitExecLine(const QString &execRaw,
                              QString *programOut,
                              QStringList *argsOut);
    static QVector<DesktopApp> scanDirectories(const QStringList &dirs);
    static QVector<DesktopApp> scanDefaultDirectories();
    static void resolveIconUrls(QVector<DesktopApp> &apps);
    static bool matchesWindowClass(const DesktopApp &app, const HyprlandWindow &win);
    static bool launchApp(const DesktopApp &app, QString *errorOut = nullptr);
    static bool launchAppAction(const DesktopApp &app,
                                const QString &actionId,
                                QString *errorOut = nullptr);
};
