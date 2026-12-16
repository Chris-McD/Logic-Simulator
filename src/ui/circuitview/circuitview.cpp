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

#include "ui/circuitview/circuitview.h"
#include <QAction>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QScrollBar>
#include <QWheelEvent>
#include <QtMath>
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtwrappers.h"
#include "ui/subcircuit/subcircuiteditor.h"
#include "ui/subcircuit/subcircuitlibrary.h"

/*****************************************************************************
 * @brief Applies an accepted editor result to one subcircuit instance
 * @param[in] circuit Instance to rebuild
 * @param[in] def Definition accepted by the editor
 * @return true when the definition was accepted and rebuilt
 * @details Goes through CircuitScene::doSetDefinition(), which re-runs the
 *          simulation so pin states and wire colours follow, and tells
 *          collaborators about the edit.
 *****************************************************************************/
bool applySubcircuitEdit(QtCircuit* circuit, const SubcircuitDef& def)
{
    if (!circuit)
        return false;
    // Through the scene, so collaborators get the edit too
    if (auto* scene = qobject_cast<CircuitScene*>(circuit->scene()))
        return scene->doSetDefinition(circuit, def);
    return circuit->rebuild(def);
}

/*****************************************************************************
 * @brief Opens the per-instance editor and applies an accepted result
 * @param[in] circuit Instance to edit; null does nothing
 * @details The dialog edits a private copy, so Cancel leaves the instance and
 *          the library untouched. Only this instance is rebuilt.
 *****************************************************************************/
static void editSubcircuitInstance(QtCircuit* circuit)
{
    if (!circuit)
        return;
    SubcircuitEditor dialog(circuit->definition());
    if (dialog.exec() == QDialog::Accepted)
        applySubcircuitEdit(circuit, dialog.definition());
}

/*****************************************************************************
 * @brief CircuitView constructor, initializes the view with scene and parent
 * @param[in] scene The scene to display, passed as a QGraphicsView
 * @param[in] parent Parent widget for this view
 *****************************************************************************/
CircuitView::CircuitView(CircuitScene* scene, QWidget* parent)
    : QGraphicsView(scene, parent),
      circuitscene_(scene),
      p_library_(std::make_unique<SubcircuitLibrary>())
{
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing |
                   QPainter::SmoothPixmapTransform);
    setDragMode(RubberBandDrag);
    setTransformationAnchor(AnchorUnderMouse);
    setViewportUpdateMode(BoundingRectViewportUpdate);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAcceptDrops(true); // components dragged from dockable window

    viewport()->setMouseTracking(
        true); // moves with no button held, for cursors
    cursor_anim_.setInterval(16);
    connect(&cursor_anim_, &QTimer::timeout, this,
            &CircuitView::animateCursors);
}

// ===========================================================================
// Remote cursors
// ===========================================================================

void CircuitView::setRemoteCursor(quint16 user, const QPointF& scene_pos,
                                  const QColor& color)
{
    auto it = cursors_.find(user);
    if (it == cursors_.end())
    {
        // Appear where it is instead of flying in from somewhere
        cursors_.insert(user, {scene_pos, scene_pos, color});
        viewport()->update(cursorRect(scene_pos));
        return;
    }
    it->target = scene_pos;
    it->color = color;
    if (!cursor_anim_.isActive())
        cursor_anim_.start();
}

void CircuitView::removeRemoteCursor(quint16 user)
{
    const auto it = cursors_.constFind(user);
    if (it == cursors_.cend())
        return;
    viewport()->update(cursorRect(it->shown));
    cursors_.erase(it);
}

void CircuitView::clearRemoteCursors()
{
    cursors_.clear();
    cursor_anim_.stop();
    viewport()->update();
}

void CircuitView::animateCursors()
{
    bool moving = false;
    for (RemoteCursor& c : cursors_)
    {
        if (c.shown == c.target)
            continue;
        const QRect before = cursorRect(c.shown);
        const QPointF d = c.target - c.shown;
        // Close a fixed share of the gap each frame: fast, then easing in
        c.shown =
            QPointF::dotProduct(d, d) < 0.25 ? c.target : c.shown + d * 0.4;
        viewport()->update(before.united(cursorRect(c.shown)));
        moving |= c.shown != c.target;
    }
    if (!moving)
        cursor_anim_.stop();
}

QRect CircuitView::cursorRect(const QPointF& scene_pos) const
{
    // Arrow plus name tag, drawn at a fixed size whatever the zoom
    return {mapFromScene(scene_pos) - QPoint(2, 2), QSize(110, 44)};
}

void CircuitView::drawForeground(QPainter* p, const QRectF& rect)
{
    QGraphicsView::drawForeground(p, rect);
    if (cursors_.isEmpty())
        return;

    p->save();
    p->resetTransform(); // viewport pixels: same size at every zoom
    p->setRenderHint(QPainter::Antialiasing);

    QFont f = p->font();
    f.setPointSizeF(9);
    f.setBold(true);
    p->setFont(f);
    const QFontMetrics fm(f);

    static const QPointF ARROW[] = {{0, 0},   {0, 16},   {4.5, 12.5}, {7.5, 19},
                                    {10, 18}, {7, 11.5}, {12, 11.5}};

    for (auto it = cursors_.cbegin(); it != cursors_.cend(); ++it)
    {
        const QPoint at = mapFromScene(it->shown);
        p->translate(at);

        p->setPen(QPen(Qt::white, 1.2));
        p->setBrush(it->color);
        p->drawPolygon(ARROW, std::size(ARROW));

        const QString name = tr("User %1").arg(it.key());
        const QRectF tag(10, 18, fm.horizontalAdvance(name) + 10,
                         fm.height() + 4);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(tag, 4, 4);
        p->setPen(it->color.lightnessF() > 0.6 ? Qt::black : Qt::white);
        p->drawText(tag, Qt::AlignCenter, name);

        p->translate(-at);
    }
    p->restore();
}

bool CircuitView::viewportEvent(QEvent* e)
{
    if (e->type() == QEvent::Leave)
        emit cursorLeft();
    return QGraphicsView::viewportEvent(e);
}

CircuitView::~CircuitView() = default;

SubcircuitLibrary& CircuitView::library() const
{
    return *p_library_;
}

/*****************************************************************************
 * @brief Collapses the selection and registers the extracted definition
 * @param[in] name Name for the new definition
 *****************************************************************************/
void CircuitView::createSubcircuitFromSelection(const QString& name)
{
    if (name.isEmpty())
        return;
    auto def = circuitscene_->createSubcircuit(name.toStdString());
    if (def && p_library_->add(*def))
        emit subcircuitAdded(name);
}

/*****************************************************************************
 * @brief Renames a component through the scene's undoable edit
 * @param[in] comp Component to rename
 * @param[in] text New label
 *****************************************************************************/
void CircuitView::renameComponent(QtComponent* comp, const QString& text)
{
    if (comp && !text.isEmpty())
        circuitscene_->renameLabel(comp, text);
}

/*****************************************************************************
 * @brief Prompts for a name, then collapses the selection
 *****************************************************************************/
void CircuitView::createFromContext()
{
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, tr("Create Subcircuit"), tr("Name:"),
                              QLineEdit::Normal, QString(), &ok);
    if (ok)
        createSubcircuitFromSelection(name);
}

/*****************************************************************************
 * @brief Prompts for a label, then renames the context component
 *****************************************************************************/
void CircuitView::renameFromContext()
{
    if (!p_context_component_)
        return;
    bool ok = false;
    const QString text = QInputDialog::getText(
        this, tr("Rename component"), tr("New label:"), QLineEdit::Normal,
        QString::fromStdString(p_context_component_->label()), &ok);
    if (ok)
        renameComponent(p_context_component_, text);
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
    if (transform().m11() > 2.0)
    {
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
void CircuitView::wheelEvent(QWheelEvent* e)
{
    zoomBy(qPow(1.0015, e->angleDelta().y()));
    e->accept();
}

/*****************************************************************************
 * @brief Builds the menu for an item under the cursor
 * @param[in] item Item found at the cursor position
 * @return Menu with Rename and Properties for a component, Create Subcircuit
 *         for a component selection
 *****************************************************************************/
std::unique_ptr<QMenu> CircuitView::buildContextMenu(QGraphicsItem* item)
{
    auto menu = std::make_unique<QMenu>(this);

    // dynamic_cast, not qgraphicsitem_cast: the latter misses QtCircuit.
    auto* comp = dynamic_cast<QtComponent*>(item);

    bool has_component_selection = false;
    for (QGraphicsItem* selected : circuitscene_->selectedItems())
        if (dynamic_cast<QtComponent*>(selected))
        {
            has_component_selection = true;
            break;
        }

    p_context_component_ = comp;
    if (comp)
    {
        connect(menu->addAction(tr("Rename")), &QAction::triggered, this,
                &CircuitView::renameFromContext);
        connect(menu->addAction(tr("Properties...")), &QAction::triggered, this,
                [this, comp] { emit propertiesRequested(comp); });
    }
    if (has_component_selection || (comp && comp->isSelected()))
        connect(menu->addAction(tr("Create Subcircuit")), &QAction::triggered,
                this, &CircuitView::createFromContext);
    return menu;
}

/*****************************************************************************
 * @brief Context menu handler: offers the actions built for the item
 * @param[in] event The context menu event
 * @details
 * Blank space under the cursor gets no options. Rename and Properties act on
 * the component under the cursor. Create Subcircuit collapses the selection
 * and registers the extracted definition; Edit Subcircuit opens the instance
 * editor.
 *****************************************************************************/
void CircuitView::contextMenuEvent(QContextMenuEvent* event)
{
    QGraphicsItem* item = itemAt(event->pos());
    if (!item)
        return;

    std::unique_ptr<QMenu> menu = buildContextMenu(item);
    // A pin sits on top of its parent item; offer the editor for both.
    auto* circuit = dynamic_cast<QtCircuit*>(item);
    if (!circuit)
        circuit = dynamic_cast<QtCircuit*>(item->parentItem());

    QAction* edit_action = nullptr;
    if (circuit)
        edit_action = menu->addAction(tr("Edit Subcircuit"));

    QAction* chosen = menu->exec(event->globalPos());
    if (edit_action && chosen == edit_action)
        editSubcircuitInstance(circuit);
}

/*****************************************************************************
 * @brief Mouse press event handler: start panning with middle button, else
 *         fall back to the view's own press handling
 * @param[in] e The mouse press event
 *****************************************************************************/
void CircuitView::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::MiddleButton)
    {
        panning_ = true;
        last_pan_ = e->position().toPoint();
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
void CircuitView::mouseMoveEvent(QMouseEvent* e)
{
    emit cursorMoved(mapToScene(e->position().toPoint()));

    if (panning_)
    {
        const QPoint d = e->position().toPoint() - last_pan_;
        last_pan_ = e->position().toPoint();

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
void CircuitView::mouseReleaseEvent(QMouseEvent* e)
{
    if (panning_ && e->button() == Qt::MiddleButton)
    {
        panning_ = false;
        unsetCursor();
        e->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
}

/*****************************************************************************
 * @brief Drag enter handler: accepts a component or subcircuit dragged from
 *        the library
 * @param[in] e The drag enter event
 *****************************************************************************/
void CircuitView::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat(ComponentLibrary::MIME_TYPE) ||
        e->mimeData()->hasFormat(ComponentLibrary::SUBCIRCUIT_MIME_TYPE))
        e->acceptProposedAction();
    else
        QGraphicsView::dragEnterEvent(e);
}

/*****************************************************************************
 * @brief Drag move handler: keeps accepting a library drag anywhere
 * @param[in] e The drag move event
 * @details
 * Handled here rather than passed to the scene, which has no drop targets
 * and would refuse the drag.
 *****************************************************************************/
void CircuitView::dragMoveEvent(QDragMoveEvent* e)
{
    emit cursorMoved(mapToScene(e->position().toPoint()));
    if (e->mimeData()->hasFormat(ComponentLibrary::MIME_TYPE) ||
        e->mimeData()->hasFormat(ComponentLibrary::SUBCIRCUIT_MIME_TYPE))
        e->acceptProposedAction();
    else
        QGraphicsView::dragMoveEvent(e);
}

/*****************************************************************************
 * @brief Drop handler: announces where a library component or subcircuit
 *        was dropped
 * @param[in] e The drop event
 *****************************************************************************/
void CircuitView::dropEvent(QDropEvent* e)
{
    BasicComponents kind;
    if (ComponentLibrary::decodeKind(
            e->mimeData()->data(ComponentLibrary::MIME_TYPE), &kind))
    {
        e->acceptProposedAction();
        emit componentDropped(kind, mapToScene(e->position().toPoint()));
        return;
    }
    if (e->mimeData()->hasFormat(ComponentLibrary::SUBCIRCUIT_MIME_TYPE))
    {
        e->acceptProposedAction();
        emit subcircuitDropped(
            ComponentLibrary::decodeSubcircuitName(
                e->mimeData()->data(ComponentLibrary::SUBCIRCUIT_MIME_TYPE)),
            mapToScene(e->position().toPoint()));
        return;
    }
    QGraphicsView::dropEvent(e);
}
