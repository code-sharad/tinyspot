#include <QCoreApplication>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QtQml/qqml.h>

namespace {
// Run after the delegates, inside the isolated viewport layer. DestinationIn
// multiplies the content alpha without painting over the translucent panel.
class MaskNode final : public QSGRenderNode {
public:
    QQuickWindow *window = nullptr;
    QRectF bounds;
    bool fromBottom = false;

    QRectF rect() const override { return bounds; }
    RenderingFlags flags() const override { return BoundedRectRendering; }

    void render(const RenderState *) override {
        auto *p = static_cast<QPainter *>(window->rendererInterface()->getResource(
            window, QSGRendererInterface::PainterResource));
        if (!p)
            return;
        p->save();
        p->setTransform(matrix()->toTransform(), true);
        QLinearGradient gradient(fromBottom ? bounds.bottomLeft() : bounds.topLeft(),
                                 fromBottom ? bounds.topLeft() : bounds.bottomLeft());
        gradient.setColorAt(0, Qt::transparent);
        gradient.setColorAt(1, Qt::black);
        p->setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p->fillRect(bounds, gradient);
        p->restore();
    }
};

class EdgeMask : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool fromBottom MEMBER fromBottom NOTIFY fromBottomChanged)
public:
    EdgeMask() {
        setFlag(ItemHasContents);
        connect(this, &EdgeMask::fromBottomChanged, this, &EdgeMask::update);
    }
    bool fromBottom = false;
signals:
    void fromBottomChanged();
private:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override {
        auto *node = old ? static_cast<MaskNode *>(old) : new MaskNode;
        node->window = window();
        node->bounds = boundingRect();
        node->fromBottom = fromBottom;
        node->markDirty(QSGNode::DirtyMaterial);
        return node;
    }
};
} // namespace

static void registerEdgeMask() {
    qmlRegisterType<EdgeMask>("TinySpot", 1, 0, "EdgeMask");
}

Q_COREAPP_STARTUP_FUNCTION(registerEdgeMask)

#include "edge_mask.moc"
