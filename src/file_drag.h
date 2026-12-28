#pragma once

#include <QPixmap>
#include <QPropertyAnimation>

class QDrag;
class QQuickWindow;
class Theme;

// Scoped to the drag, including its nested event loop. The native drag
// must keep its source surface even while the destination is underneath it.
class FileDragPresentation final {
public:
    FileDragPresentation(QQuickWindow &window, bool reducedMotion);
    ~FileDragPresentation();

    Qt::DropAction exec(QDrag *drag);
    static QPixmap badge(const QString &name, const Theme &theme, qreal scale);

private:
    QQuickWindow &m_window;
    QPropertyAnimation m_fade;
    const qreal m_opacity;
    const bool m_wasTransparent;
};
