#pragma once

#include <QByteArray>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QDBusServiceWatcher;
class SniAdaptor;
class DbusMenuAdaptor;

struct TrayIconPixmap {
    int width = 0;
    int height = 0;
    QByteArray data; // ARGB32 in network byte order (A, R, G, B)
};
Q_DECLARE_METATYPE(TrayIconPixmap)
Q_DECLARE_METATYPE(QList<TrayIconPixmap>)

struct TrayToolTip {
    QString iconName;
    QList<TrayIconPixmap> iconData;
    QString title;
    QString description;
};
Q_DECLARE_METATYPE(TrayToolTip)

struct DbusMenuLayoutItem {
    int id = 0;
    QVariantMap properties;
    QList<QDBusVariant> children;
};
Q_DECLARE_METATYPE(DbusMenuLayoutItem)

struct DbusMenuItemProps {
    int id = 0;
    QVariantMap properties;
};
Q_DECLARE_METATYPE(DbusMenuItemProps)
Q_DECLARE_METATYPE(QList<DbusMenuItemProps>)

struct DbusMenuRemovedProps {
    int id = 0;
    QStringList properties;
};
Q_DECLARE_METATYPE(DbusMenuRemovedProps)
Q_DECLARE_METATYPE(QList<DbusMenuRemovedProps>)

struct DbusMenuEvent {
    int id = 0;
    QString eventId;
    QDBusVariant data;
    uint timestamp = 0;
};
Q_DECLARE_METATYPE(DbusMenuEvent)
Q_DECLARE_METATYPE(QList<DbusMenuEvent>)

class TrayIcon : public QObject {
    Q_OBJECT

public:
    enum MenuId : int {
        RootId = 0,
        ToggleId = 1,
        SettingsId = 2,
        RefreshId = 3,
        SeparatorId = 4,
        RestartId = 5,
        QuitId = 6,
    };

    explicit TrayIcon(QObject *parent = nullptr);
    ~TrayIcon() override;

    bool start();
    void stop();
    bool isRegistered() const { return m_registered; }

    bool panelVisible() const { return m_panelVisible; }
    void setPanelVisible(bool visible);

    uint menuRevision() const { return m_menuRevision; }
    QString toggleLabel() const;
    DbusMenuLayoutItem buildMenuLayout(int parentId, int recursionDepth) const;
    QList<DbusMenuItemProps> groupProperties(const QList<int> &ids) const;
    QVariantMap itemProperties(int id) const;
    void triggerMenuItem(int id);

    static TrayIconPixmap buildIconPixmap(int size = 24);
    static void registerMetaTypes();

signals:
    void toggleRequested();
    void openSettingsRequested();
    void refreshRequested();
    void restartRequested();
    void quitRequested();

private:
    friend class SniAdaptor;
    friend class DbusMenuAdaptor;

    void registerWithWatcher();

    bool m_started = false;
    bool m_registered = false;
    bool m_panelVisible = false;
    uint m_menuRevision = 1;
    QString m_serviceName;
    TrayIconPixmap m_pixmap;
    QDBusServiceWatcher *m_watcher = nullptr;
    SniAdaptor *m_sniAdaptor = nullptr;
    DbusMenuAdaptor *m_menuAdaptor = nullptr;
};
