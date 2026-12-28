#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QVariantMap>

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QColor border READ border NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)

public:
    explicit Theme(const QString &themeFileOverride = {}, QObject *parent = nullptr);

    QColor accent() const { return m_accent; }
    QColor accentForeground() const { return m_accentForeground; }
    QColor background() const { return m_background; }
    QColor surface() const { return m_surface; }
    QColor foreground() const { return m_foreground; }
    QColor muted() const { return m_muted; }
    QColor selection() const { return m_selection; }
    QColor border() const { return m_border; }
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    QVariantMap colors() const { return m_colors; }

    static QVariantMap parseColorsToml(const QString &content);

signals:
    void changed();

private:
    void reloadColors();
    void rearmWatcher();
    void connectHyprlandSocket();
    void refreshHyprlandRounding();
    static QColor contrastInk(const QColor &bg);
    static QColor blend(const QColor &a, const QColor &b, double t);

    QString m_themeFile;
    QFileSystemWatcher m_watcher;
    QLocalSocket *m_hyprSocket = nullptr;
    QProcess *m_hyprProc = nullptr;
    QByteArray m_hyprBuffer;

    QColor m_accent{QStringLiteral("#89b4fa")};
    QColor m_accentForeground{QStringLiteral("#11111b")};
    QColor m_background{QStringLiteral("#14151b")};
    QColor m_surface{QStringLiteral("#1b1c24")};
    QColor m_foreground{QStringLiteral("#f2f4f8")};
    QColor m_muted{QStringLiteral("#8b90a3")};
    QColor m_selection{QStringLiteral("#272a38")};
    QColor m_border{QStringLiteral("#323546")};
    bool m_light = false;
    int m_radius = 10;
    QVariantMap m_colors;
};
