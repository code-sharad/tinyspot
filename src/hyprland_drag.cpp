#include "file_drag.h"

#include <QDrag>
#include <QQuickWindow>
#include <optional>

#ifdef TINYSPOT_WAYLAND_DRAG
#include <QEventLoop>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QtWaylandClient/private/qwaylanddatadevice_p.h>
#include <QtWaylandClient/private/qwaylanddatadevicemanager_p.h>
#include <QtWaylandClient/private/qwaylanddatasource_p.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandinputdevice_p.h>
#include <QtWaylandClient/private/qwaylandshmbackingstore_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>

namespace {
class DragLoop final : public QEventLoop {
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() != QEvent::KeyPress)
            return false;
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape)
            quit();
        return true;
    }
};

std::optional<Qt::DropAction> tryHyprlandDrag(QQuickWindow &window, QDrag &drag) {
    // Hyprland can send dnd_finished without an action event. QDrag::exec()
    // then returns IgnoreAction for both a completed copy and a cancellation.
    // Keep Qt's MIME / portal handling and listen for the two outcomes directly.
    using namespace QtWaylandClient;
    if (qstrcmp(qVersion(), QT_VERSION_STR) != 0 || qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return {};
    auto *origin = dynamic_cast<QWaylandWindow *>(window.handle());
    if (!origin || !origin->wlSurface())
        return {};
    auto *display = origin->display();
    QPointer<QWaylandInputDevice> seat = display->currentInputDevice();
    auto *manager = display->dndSelectionHandler();
    if (!manager || manager->version() < 3 || !seat || !seat->dataDevice())
        return {};

    const QPixmap badge = drag.pixmap();
    const int scale = qCeil(badge.devicePixelRatio());
    QWaylandShmBuffer buffer(display, badge.deviceIndependentSize().toSize() * scale,
                             QImage::Format_ARGB32_Premultiplied, scale);
    if (!buffer.buffer() || buffer.image()->isNull())
        return {};
    buffer.image()->fill(Qt::transparent);
    QPainter painter(buffer.image());
    painter.drawPixmap(0, 0, badge);
    painter.end();
    auto *icon = wl_compositor_create_surface(display->compositor()->object());
    if (!icon)
        return {};

    DragLoop loop;
    QWaylandDataSource source(manager, drag.mimeData());
    QObject::connect(&source, &QWaylandDataSource::cancelled, &loop, &QEventLoop::quit);
    QObject::connect(&source, &QWaylandDataSource::finished, &loop, [&loop] { loop.exit(1); });
    QObject::connect(&window, &QWindow::visibleChanged, &loop, &QEventLoop::quit);
    QObject::connect(seat, &QObject::destroyed, &loop, &QEventLoop::quit);
    // Recover if the compositor rejects a stale button serial without an event.
    QTimer::singleShot(std::chrono::minutes(2), &loop, &QEventLoop::quit);
    seat->handleStartDrag();
    wl_data_source_set_actions(source.object(), WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
    wl_data_device_start_drag(seat->dataDevice()->object(), source.object(),
                              origin->wlSurface(), icon, display->lastInputSerial());
    wl_surface_set_buffer_scale(icon, scale);
    const QPoint offset = -drag.hotSpot();
    if (wl_surface_get_version(icon) >= WL_SURFACE_OFFSET_SINCE_VERSION) {
        wl_surface_offset(icon, offset.x(), offset.y());
        wl_surface_attach(icon, buffer.buffer(), 0, 0);
    } else {
        wl_surface_attach(icon, buffer.buffer(), offset.x(), offset.y());
    }
    wl_surface_damage(icon, 0, 0, buffer.size().width(), buffer.size().height());
    wl_surface_commit(icon);
    window.installEventFilter(&loop);
    const int result = loop.exec();
    window.removeEventFilter(&loop);
    wl_surface_destroy(icon);
    if (seat)
        seat->handleEndDrag();
    return result == 1 ? Qt::CopyAction : Qt::IgnoreAction;
}
} // namespace
#endif

Qt::DropAction FileDragPresentation::exec(QDrag *drag) {
#ifdef TINYSPOT_WAYLAND_DRAG
    if (const auto action = tryHyprlandDrag(m_window, *drag)) {
        drag->deleteLater();
        return *action;
    }
#endif
    const auto cancel = QObject::connect(&m_window, &QWindow::visibleChanged, drag, [](bool visible) {
        if (!visible)
            QDrag::cancel();
    });
    const auto action = drag->exec(Qt::CopyAction);
    QObject::disconnect(cancel);
    return action;
}
