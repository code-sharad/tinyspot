#include "tray_icon.h"

#include <QColor>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusAbstractAdaptor>
#include <QDBusServiceWatcher>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace {

constexpr auto kWatcherService = "org.kde.StatusNotifierWatcher";
constexpr auto kWatcherPath = "/StatusNotifierWatcher";
constexpr auto kWatcherIface = "org.kde.StatusNotifierWatcher";
constexpr auto kSniPath = "/StatusNotifierItem";
constexpr auto kMenuPath = "/MenuBar";

} // namespace

QDBusArgument &operator<<(QDBusArgument &arg, const TrayIconPixmap &p) {
    arg.beginStructure();
    arg << p.width << p.height << p.data;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayIconPixmap &p) {
    arg.beginStructure();
    arg >> p.width >> p.height >> p.data;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const TrayToolTip &t) {
    arg.beginStructure();
    arg << t.iconName << t.iconData << t.title << t.description;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayToolTip &t) {
    arg.beginStructure();
    arg >> t.iconName >> t.iconData >> t.title >> t.description;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DbusMenuLayoutItem &item) {
    arg.beginStructure();
    arg << item.id << item.properties << item.children;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DbusMenuLayoutItem &item) {
    arg.beginStructure();
    arg >> item.id >> item.properties >> item.children;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DbusMenuItemProps &item) {
    arg.beginStructure();
    arg << item.id << item.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DbusMenuItemProps &item) {
    arg.beginStructure();
    arg >> item.id >> item.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DbusMenuRemovedProps &item) {
    arg.beginStructure();
    arg << item.id << item.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DbusMenuRemovedProps &item) {
    arg.beginStructure();
    arg >> item.id >> item.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DbusMenuEvent &e) {
    arg.beginStructure();
    arg << e.id << e.eventId << e.data << e.timestamp;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DbusMenuEvent &e) {
    arg.beginStructure();
    arg >> e.id >> e.eventId >> e.data >> e.timestamp;
    arg.endStructure();
    return arg;
}

class SniAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(int WindowId READ windowId)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(QList<TrayIconPixmap> IconPixmap READ iconPixmap)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    Q_PROPERTY(QDBusObjectPath Menu READ menu)
    Q_PROPERTY(TrayToolTip ToolTip READ toolTip)

public:
    explicit SniAdaptor(TrayIcon *owner)
        : QDBusAbstractAdaptor(owner)
        , m_owner(owner) {}

    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const { return QStringLiteral("tinyspot"); }
    QString title() const { return QStringLiteral("TinySpot"); }
    QString status() const { return QStringLiteral("Active"); }
    int windowId() const { return 0; }
    QString iconName() const { return {}; }
    QList<TrayIconPixmap> iconPixmap() const { return {m_owner->m_pixmap}; }
    bool itemIsMenu() const { return false; }
    QDBusObjectPath menu() const { return QDBusObjectPath(QString::fromLatin1(kMenuPath)); }
    TrayToolTip toolTip() const {
        return TrayToolTip{
            {},
            {},
            QStringLiteral("TinySpot"),
            m_owner->m_panelVisible ? QStringLiteral("Click to hide launcher")
                                    : QStringLiteral("Click to open launcher"),
        };
    }

public slots:
    void Activate(int, int) { emit m_owner->toggleRequested(); }
    void SecondaryActivate(int, int) { emit m_owner->toggleRequested(); }
    void ContextMenu(int, int) {}
    void Scroll(int, const QString &) {}

signals:
    void NewTitle();
    void NewIcon();
    void NewToolTip();
    void NewStatus(const QString &status);

private:
    TrayIcon *m_owner = nullptr;
};

class DbusMenuAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version)
    Q_PROPERTY(QString TextDirection READ textDirection)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

public:
    explicit DbusMenuAdaptor(TrayIcon *owner, QObject *parent)
        : QDBusAbstractAdaptor(parent)
        , m_owner(owner) {}

    uint version() const { return 3; }
    QString textDirection() const { return QStringLiteral("ltr"); }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }

public slots:
    uint GetLayout(int parentId, int recursionDepth, const QStringList &, DbusMenuLayoutItem &layout) {
        layout = m_owner->buildMenuLayout(parentId, recursionDepth);
        return m_owner->m_menuRevision;
    }

    QList<DbusMenuItemProps> GetGroupProperties(const QList<int> &ids, const QStringList &) {
        return m_owner->groupProperties(ids);
    }

    QDBusVariant GetProperty(int id, const QString &name) {
        return QDBusVariant(m_owner->itemProperties(id).value(name));
    }

    void Event(int id, const QString &eventId, const QDBusVariant &, uint) {
        if (eventId == QLatin1String("clicked"))
            m_owner->triggerMenuItem(id);
    }

    QList<int> EventGroup(const QList<DbusMenuEvent> &events) {
        for (const DbusMenuEvent &e : events) {
            if (e.eventId == QLatin1String("clicked"))
                m_owner->triggerMenuItem(e.id);
        }
        return {};
    }

    bool AboutToShow(int) { return false; }

    QList<int> AboutToShowGroup(const QList<int> &, QList<int> &idErrors) {
        idErrors.clear();
        return {};
    }

signals:
    void LayoutUpdated(uint revision, int parentId);
    void ItemsPropertiesUpdated(const QList<DbusMenuItemProps> &updatedProps,
                                const QList<DbusMenuRemovedProps> &removedProps);

private:
    TrayIcon *m_owner = nullptr;
};

void TrayIcon::registerMetaTypes() {
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    qDBusRegisterMetaType<TrayIconPixmap>();
    qDBusRegisterMetaType<QList<TrayIconPixmap>>();
    qDBusRegisterMetaType<TrayToolTip>();
    qDBusRegisterMetaType<DbusMenuLayoutItem>();
    qDBusRegisterMetaType<DbusMenuItemProps>();
    qDBusRegisterMetaType<QList<DbusMenuItemProps>>();
    qDBusRegisterMetaType<DbusMenuRemovedProps>();
    qDBusRegisterMetaType<QList<DbusMenuRemovedProps>>();
    qDBusRegisterMetaType<DbusMenuEvent>();
    qDBusRegisterMetaType<QList<DbusMenuEvent>>();
}

TrayIconPixmap TrayIcon::buildIconPixmap(int size) {
    const int s = qMax(16, size);
    QImage img(s, s, QImage::Format_ARGB32);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Subtle rounded square badge + TinySpot's bolt-T mark so it reads cleanly on dark & light bars.
    const qreal pad = s * 0.10;
    const qreal radius = s * 0.24;
    p.setPen(QPen(QColor(235, 235, 240, 220), qMax<qreal>(1.4, s * 0.065)));
    p.setBrush(QColor(24, 24, 28, 190));
    p.drawRoundedRect(QRectF(pad, pad, s - 2.0 * pad, s - 2.0 * pad), radius, radius);

    // Monochrome bolt-T mark with its yellow spot, inset from the 32-unit brand grid.
    p.scale(s / 32.0, s / 32.0);
    p.translate(2.11, 1.38);
    p.scale(0.86, 0.86);
    QPainterPath mark;
    mark.moveTo(7.5, 6.0);
    mark.lineTo(28.0, 6.0);
    mark.lineTo(24.6, 11.6);
    mark.lineTo(18.0, 11.6);
    mark.lineTo(15.5, 15.2);
    mark.lineTo(21.0, 15.2);
    mark.lineTo(7.8, 28.0);
    mark.lineTo(11.5, 19.0);
    mark.lineTo(7.9, 19.0);
    mark.lineTo(12.1, 11.6);
    mark.lineTo(4.3, 11.6);
    mark.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(245, 245, 250, 255));
    p.drawPath(mark);
    p.setBrush(QColor(255, 235, 87, 255));
    p.drawEllipse(QPointF(24.0, 21.0), 3.35, 3.35);
    p.end();

    QByteArray argb;
    argb.reserve(s * s * 4);
    for (int y = 0; y < s; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < s; ++x) {
            const QRgb px = line[x];
            argb.append(static_cast<char>(qAlpha(px)));
            argb.append(static_cast<char>(qRed(px)));
            argb.append(static_cast<char>(qGreen(px)));
            argb.append(static_cast<char>(qBlue(px)));
        }
    }
    return TrayIconPixmap{s, s, argb};
}

TrayIcon::TrayIcon(QObject *parent)
    : QObject(parent)
    , m_pixmap(buildIconPixmap(24)) {
    registerMetaTypes();
}

TrayIcon::~TrayIcon() {
    stop();
}

bool TrayIcon::start() {
    if (m_started)
        return m_registered;

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;

    m_serviceName = QStringLiteral("org.kde.StatusNotifierItem-%1-1")
                        .arg(QCoreApplication::applicationPid());
    if (!bus.registerService(m_serviceName))
        return false;

    m_sniAdaptor = new SniAdaptor(this);
    if (!bus.registerObject(QString::fromLatin1(kSniPath), this)) {
        bus.unregisterService(m_serviceName);
        delete m_sniAdaptor;
        m_sniAdaptor = nullptr;
        return false;
    }

    // Separate child QObject hosts com.canonical.dbusmenu at /MenuBar.
    auto *menuObj = new QObject(this);
    menuObj->setObjectName(QStringLiteral("trayMenuObject"));
    m_menuAdaptor = new DbusMenuAdaptor(this, menuObj);
    if (!bus.registerObject(QString::fromLatin1(kMenuPath), menuObj)) {
        bus.unregisterObject(QString::fromLatin1(kSniPath));
        bus.unregisterService(m_serviceName);
        delete menuObj;
        m_menuAdaptor = nullptr;
        delete m_sniAdaptor;
        m_sniAdaptor = nullptr;
        return false;
    }

    m_watcher = new QDBusServiceWatcher(
        QString::fromLatin1(kWatcherService),
        bus,
        QDBusServiceWatcher::WatchForRegistration,
        this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this](const QString &) {
        registerWithWatcher();
    });

    m_started = true;
    registerWithWatcher();
    return true;
}

void TrayIcon::stop() {
    if (!m_started)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.unregisterObject(QString::fromLatin1(kMenuPath));
        bus.unregisterObject(QString::fromLatin1(kSniPath));
        if (!m_serviceName.isEmpty())
            bus.unregisterService(m_serviceName);
    }
    m_started = false;
    m_registered = false;
}

void TrayIcon::registerWithWatcher() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || m_serviceName.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kWatcherService),
        QString::fromLatin1(kWatcherPath),
        QString::fromLatin1(kWatcherIface),
        QStringLiteral("RegisterStatusNotifierItem"));
    msg << m_serviceName;
    m_registered = bus.send(msg);
}

void TrayIcon::setPanelVisible(bool visible) {
    if (m_panelVisible == visible)
        return;
    m_panelVisible = visible;
    ++m_menuRevision;
    if (m_sniAdaptor)
        emit m_sniAdaptor->NewToolTip();
    if (m_menuAdaptor) {
        emit m_menuAdaptor->ItemsPropertiesUpdated(
            {DbusMenuItemProps{ToggleId, itemProperties(ToggleId)}},
            {});
        emit m_menuAdaptor->LayoutUpdated(m_menuRevision, RootId);
    }
}

QString TrayIcon::toggleLabel() const {
    return m_panelVisible ? QStringLiteral("Hide Launcher") : QStringLiteral("Open Launcher");
}

QVariantMap TrayIcon::itemProperties(int id) const {
    switch (id) {
    case RootId:
        return {{QStringLiteral("children-display"), QStringLiteral("submenu")}};
    case ToggleId:
        return {
            {QStringLiteral("label"), toggleLabel()},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("visible"), true},
        };
    case SettingsId:
        return {
            {QStringLiteral("label"), QStringLiteral("Settings")},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("visible"), true},
        };
    case RefreshId:
        return {
            {QStringLiteral("label"), QStringLiteral("Refresh Index")},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("visible"), true},
        };
    case SeparatorId:
        return {
            {QStringLiteral("type"), QStringLiteral("separator")},
            {QStringLiteral("visible"), true},
        };
    case RestartId:
        return {
            {QStringLiteral("label"), QStringLiteral("Restart")},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("visible"), true},
        };
    case QuitId:
        return {
            {QStringLiteral("label"), QStringLiteral("Quit")},
            {QStringLiteral("enabled"), true},
            {QStringLiteral("visible"), true},
        };
    default:
        return {};
    }
}

DbusMenuLayoutItem TrayIcon::buildMenuLayout(int parentId, int recursionDepth) const {
    DbusMenuLayoutItem item;
    item.id = parentId;
    item.properties = itemProperties(parentId);
    if (parentId == RootId && recursionDepth != 0) {
        const int nextDepth = (recursionDepth < 0) ? -1 : (recursionDepth - 1);
        for (int childId : {ToggleId, SettingsId, RefreshId, SeparatorId, RestartId, QuitId}) {
            const DbusMenuLayoutItem child = buildMenuLayout(childId, nextDepth);
            item.children.append(QDBusVariant(QVariant::fromValue(child)));
        }
    }
    return item;
}

QList<DbusMenuItemProps> TrayIcon::groupProperties(const QList<int> &ids) const {
    QList<DbusMenuItemProps> out;
    const QList<int> target = ids.isEmpty()
        ? QList<int>{RootId, ToggleId, SettingsId, RefreshId, SeparatorId, RestartId, QuitId}
        : ids;
    out.reserve(target.size());
    for (int id : target) {
        const QVariantMap props = itemProperties(id);
        if (!props.isEmpty())
            out.append(DbusMenuItemProps{id, props});
    }
    return out;
}

void TrayIcon::triggerMenuItem(int id) {
    switch (id) {
    case ToggleId:
        emit toggleRequested();
        break;
    case SettingsId:
        emit openSettingsRequested();
        break;
    case RefreshId:
        emit refreshRequested();
        break;
    case RestartId:
        emit restartRequested();
        break;
    case QuitId:
        emit quitRequested();
        break;
    default:
        break;
    }
}

#include "tray_icon.moc"
