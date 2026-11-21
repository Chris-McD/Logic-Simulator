/****************************************************************************
 *
 * @file circuitview.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitView class implementation of the GUI.
 * Renders the circuit scene's items, handles zoom/pan/wheel events, and
 * builds the context-menu rename action.
 *
 ****************************************************************************/
// File: circuitview.cpp
#include "circuitview.h"

#include <QMenu>
#include <QInputDialog>
#include <QLineEdit>
#include <QWheelEvent>
#include <QScrollBar>
#include <QtMath>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>

#include "../qtwrappers/qtwrappers.h"
#include "../componentlibrary/componentlibrary.h"

/*****************************************************************************
 * @brief CircuitView constructor, initializes the view with scene and parent
 * @param[in] scene The scene to display, passed as a QGraphicsView
 * @param[in] parent Parent widget for this view
 *****************************************************************************/
CircuitView::CircuitView(CircuitScene *scene, QWidget *parent)
    : QGraphicsView(scene, parent), circuitscene(scene)
{
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                   | QPainter::SmoothPixmapTransform);
    setDragMode(RubberBandDrag);
    setTransformationAnchor(AnchorUnderMouse);
    setViewportUpdateMode(BoundingRectViewportUpdate);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAcceptDrops(true); // components dragged from dockable window

    viewport()->setMouseTracking(true);   // moves with no button held, for cursors
    cursorAnim.setInterval(16);
    connect(&cursorAnim, &QTimer::timeout, this, &CircuitView::animateCursors);
}

// ===========================================================================
// Remote cursors
// ===========================================================================

void CircuitView::setRemoteCursor(quint16 user, const QPointF &scenePos, const QColor &color)
{
    auto it = cursors.find(user);
    if (it == cursors.end())
    {
        // Appear where it is instead of flying in from somewhere
        cursors.insert(user, {scenePos, scenePos, color});
        viewport()->update(cursorRect(scenePos));
        return;
    }
    it->target = scenePos;
    it->color = color;
    if (!cursorAnim.isActive())
        cursorAnim.start();
}

void CircuitView::removeRemoteCursor(quint16 user)
{
    const auto it = cursors.constFind(user);
    if (it == cursors.cend())
        return;
    viewport()->update(cursorRect(it->shown));
    cursors.erase(it);
}

void CircuitView::clearRemoteCursors()
{
    cursors.clear();
    cursorAnim.stop();
    viewport()->update();
}

void CircuitView::animateCursors()
{
    bool moving = false;
    for (RemoteCursor &c : cursors)
    {
        if (c.shown == c.target)
            continue;
        const QRect before = cursorRect(c.shown);
        const QPointF d = c.target - c.shown;
        // Close a fixed share of the gap each frame: fast, then easing in
        c.shown = QPointF::dotProduct(d, d) < 0.25 ? c.target : c.shown + d * 0.4;
        viewport()->update(before.united(cursorRect(c.shown)));
        moving |= c.shown != c.target;
    }
    if (!moving)
        cursorAnim.stop();
}

QRect CircuitView::cursorRect(const QPointF &scenePos) const
{
    // Arrow plus name tag, drawn at a fixed size whatever the zoom
    return QRect(mapFromScene(scenePos) - QPoint(2, 2), QSize(110, 44));
}

void CircuitView::drawForeground(QPainter *p, const QRectF &rect)
{
    QGraphicsView::drawForeground(p, rect);
    if (cursors.isEmpty())
        return;

    p->save();
    p->resetTransform();   // viewport pixels: same size at every zoom
    p->setRenderHint(QPainter::Antialiasing);

    QFont f = p->font();
    f.setPointSizeF(9);
    f.setBold(true);
    p->setFont(f);
    const QFontMetrics fm(f);

    static const QPointF arrow[] = {
        {0, 0}, {0, 16}, {4.5, 12.5}, {7.5, 19}, {10, 18}, {7, 11.5}, {12, 11.5}};

    for (auto it = cursors.cbegin(); it != cursors.cend(); ++it)
    {
        const QPoint at = mapFromScene(it->shown);
        p->translate(at);

        p->setPen(QPen(Qt::white, 1.2));
        p->setBrush(it->color);
        p->drawPolygon(arrow, std::size(arrow));

        const QString name = tr("User %1").arg(it.key());
        const QRectF tag(10, 18, fm.horizontalAdvance(name) + 10, fm.height() + 4);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(tag, 4, 4);
        p->setPen(it->color.lightnessF() > 0.6 ? Qt::black : Qt::white);
        p->drawText(tag, Qt::AlignCenter, name);

        p->translate(-at);
    }
    p->restore();
}

bool CircuitView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Leave)
        emit cursorLeft();
    return QGraphicsView::viewportEvent(e);
}


/*****************************************************************************
 * @brief Scales the view transform by a fixed factor, clamped to a range
 * @param[in] factor Factor to multiply the current transform by
 * @details
 * The current m11 of the transform is scaled by factor, then re-scaled so
 * the new scale fits within [0.25, 4.0].
 *****************************************************************************/
void CircuitView::zoomBy(double factor)
{
    const double current = transform().m11();
    const double next = qBound(0.25, current * factor, 4.0);
    scale(next / current, next / current);
}

/*****************************************************************************
 * @brief Zooms the view in about the cursor by a fixed factor
 *****************************************************************************/
void CircuitView::zoomIn()
{
    zoomBy(1.2);
}

/*****************************************************************************
 * @brief Zooms the view out about the cursor by a fixed factor
 *****************************************************************************/
void CircuitView::zoomOut()
{
    zoomBy(1 / 1.2);
}

/*****************************************************************************
 * @brief Restores the view to its previous zoom/transform state
 *****************************************************************************/
void CircuitView::resetZoom()
{
    resetTransform();
}

/*****************************************************************************
 * @brief Fits the whole scene into the view, keeping aspect ratio
 * @details
 * Pans the view so the scene's bounding rect is centered, then shrinks the
 * transform if it is larger than 2x so it fits more tightly.
 *****************************************************************************/
void CircuitView::fitCircuit()
{
    QRectF r = scene()->itemsBoundingRect();
    if (r.isEmpty())
        return;
    fitInView(r.adjusted(-60, -60, 60, 60), Qt::KeepAspectRatio);
    if (transform().m11() > 2.0) {
        const double f = 2.0 / transform().m11();
        scale(f, f);
    }
}

/*****************************************************************************
 * @brief Wheel event handler: zoom by a factor derived from angleDelta
 * @param[in] e The wheel event
 * @details
 * Accepts the event and applies zoomBy based on the vertical angle delta.
 *****************************************************************************/
void CircuitView::wheelEvent(QWheelEvent *e)
{
    zoomBy(qPow(1.0015, e->angleDelta().y()));
    e->accept();
}

/*****************************************************************************
 * @brief Context menu handler: rename the component under the cursor, if any
 * @param[in] event The context menu event
 * @details
 * Only the component under the cursor can be renamed. If there is no item
 * under the cursor, the event is ignored. A Rename action opens an input
 * dialog to get a new label, which updates the component.
 *****************************************************************************/
void CircuitView::contextMenuEvent(QContextMenuEvent *event)
{
    // Only components can be renamed (a component owns the label), and
    // blank space under the cursor gets no options.
    QGraphicsItem *item = itemAt(event->pos());
    if (!item)
        return;

    QtComponent *comp = nullptr;
    if (auto *c = qgraphicsitem_cast<QtComponent *>(item))
        comp = c;

    QString labelValue, newLabel;
    if (comp) {
        labelValue = QString::fromStdString(comp->label());
    }

    QMenu menu(this);
    if (comp) 
    {
        auto *rename = menu.addAction(tr("Rename"));
        connect(rename, &QAction::triggered, this, [this, comp, labelValue, &newLabel] {
            bool ok = false;
            newLabel = QInputDialog::getText(this, tr("Rename component"),
                                             tr("New label:"),
                                             QLineEdit::Normal, labelValue, &ok);
            if (!ok || newLabel.isEmpty())
                return;

            circuitscene->renameLabel(comp, newLabel);
        });
        auto *props = menu.addAction(tr("Properties..."));
        connect(props, &QAction::triggered, this,
                [this, comp] { emit propertiesRequested(comp); });
    }
    menu.exec(event->globalPos());
}

/*****************************************************************************
 * @brief Mouse press event handler: start panning with middle button, else
 *         fall back to the view's own press handling
 * @param[in] e The mouse press event
 *****************************************************************************/
void CircuitView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::MiddleButton) {
        panning = true;
        lastPan = e->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    QGraphicsView::mousePressEvent(e);
}

/*****************************************************************************
 * @brief Mouse move event handler: pan with middle button held, else fall
 *         back to the view's own move handling
 * @param[in] e The mouse move event
 *****************************************************************************/
void CircuitView::mouseMoveEvent(QMouseEvent *e)
{
    emit cursorMoved(mapToScene(e->position().toPoint()));

    if (panning) 
    {
        const QPoint d = e->position().toPoint() - lastPan;
        lastPan = e->position().toPoint();

        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - d.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - d.y());

        e->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(e);
}

/*****************************************************************************
 * @brief Mouse release event handler: stop panning if middle button pressed,
 *         else fall back to the view's own release handling
 * @param[in] e The mouse release event
 *****************************************************************************/
void CircuitView::mouseReleaseEvent(QMouseEvent *e)
{
    if (panning && e->button() == Qt::MiddleButton) {
        panning = false;
        unsetCursor();
        e->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
}

/*****************************************************************************
 * @brief Drag enter handler: accepts a component dragged from the library
 * @param[in] e The drag enter event
 *****************************************************************************/
void CircuitView::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasFormat(ComponentLibrary::MimeType))
        e->acceptProposedAction();
    else
        QGraphicsView::dragEnterEvent(e);
}

/*****************************************************************************
 * @brief Drag move handler: keeps accepting a library component anywhere
 * @param[in] e The drag move event
 * @details
 * Handled here rather than passed to the scene, which has no drop targets
 * and would refuse the drag.
 *****************************************************************************/
void CircuitView::dragMoveEvent(QDragMoveEvent *e)
{
    emit cursorMoved(mapToScene(e->position().toPoint()));
    if (e->mimeData()->hasFormat(ComponentLibrary::MimeType))
        e->acceptProposedAction();
    else
        QGraphicsView::dragMoveEvent(e);
}

/*****************************************************************************
 * @brief Drop handler: announces where a library component was dropped
 * @param[in] e The drop event
 *****************************************************************************/
void CircuitView::dropEvent(QDropEvent *e)
{
    BasicComponents kind;
    if (!ComponentLibrary::decodeKind(
            e->mimeData()->data(ComponentLibrary::MimeType), &kind))
    {
        QGraphicsView::dropEvent(e);
        return;
    }
    e->acceptProposedAction();
    emit componentDropped(kind, mapToScene(e->position().toPoint()));
}
