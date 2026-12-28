#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>

class QQmlEngine;

// Renders TinySpot's vector path icons and rounded gradient tiles with
// QPainter's antialiasing into cached QImages. Qt Quick's software renderer
// rasterizes Shapes and rounded Rectangles without antialiasing (and rounds
// rounded-gradient corners through its pixmap path), which made icons jagged,
// especially at fractional display scales. Pre-rendering them through the
// image provider gives consistent seams-free edges on both software and GPU
// backends and at every device pixel ratio.
class IconImageProvider : public QQuickImageProvider {
public:
    IconImageProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

void installIconImageProvider(QQmlEngine &engine);
