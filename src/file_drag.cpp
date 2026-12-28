#include "file_drag.h"
#include "theme.h"

#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>

FileDragPresentation::FileDragPresentation(QQuickWindow &window, bool reducedMotion)
    : m_window(window),
      m_fade(window.contentItem(), "opacity"),
      m_opacity(window.contentItem()->opacity()),
      m_wasTransparent(window.flags().testFlag(Qt::WindowTransparentForInput)) {
    // Opacity alone would still intercept drops. Change the input region
    // immediately, independently of the short visual transition.
    window.setFlag(Qt::WindowTransparentForInput, true);
    if (reducedMotion) {
        window.contentItem()->setOpacity(0);
    } else {
        m_fade.setDuration(80);
        m_fade.setEndValue(0.0);
        m_fade.setEasingCurve(QEasingCurve::OutQuad);
        m_fade.start();
    }
}

FileDragPresentation::~FileDragPresentation() {
    m_fade.stop();
    m_window.contentItem()->setOpacity(m_opacity);
    m_window.setFlag(Qt::WindowTransparentForInput, m_wasTransparent);
}

QPixmap FileDragPresentation::badge(const QString &name, const Theme &theme, qreal scale) {
    QFont font(theme.uiFontFamily());
    font.setPixelSize(13);
    font.setWeight(QFont::Medium);
    const QFontMetrics metrics(font);
    const QString label = metrics.elidedText(name.simplified(), Qt::ElideMiddle, 200);
    const QSize size(44 + metrics.horizontalAdvance(label), 34);
    QPixmap pixmap(size * scale);
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor fill = theme.uiPanelFill();
    fill.setAlpha(250);
    painter.setBrush(fill);
    painter.setPen(theme.uiPanelStroke());
    painter.drawRoundedRect(QRectF(QPointF(), size).adjusted(.5, .5, -.5, -.5), 10, 10);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme.uiAccent());
    painter.drawRoundedRect(QRectF(10, 8, 15, 18), 3, 3);
    painter.setPen(QPen(fill, 1.5));
    painter.drawLine(13, 15, 22, 15);
    painter.drawLine(13, 19, 19, 19);
    painter.setFont(font);
    painter.setPen(theme.uiTextPrimary());
    painter.drawText(QRect(32, 0, size.width() - 40, size.height()), Qt::AlignVCenter, label);
    painter.end();
    return pixmap;
}
