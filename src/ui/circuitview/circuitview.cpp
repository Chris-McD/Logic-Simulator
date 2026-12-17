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
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <cstddef>
#include <vector>
#include "ui/circuitview/navbreadcrumbs.h"
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtport/qtport.h"
#include "ui/qtwrappers/qtwrappers.h"
#include "ui/subcircuit/levelscene.h"
#include "ui/subcircuit/subcircuitlibrary.h"

namespace
{
/*****************************************************************************
 * @brief Seeds a freshly built level's input ports from the drilled instance
 * @param[in] scene The level scene, built from the instance's definition
 * @param[in] source The drilled instance carrying the parent-side values
 * @details
 * On entry the level shows the parent's CURRENT input state: each input
 * port pairs with the instance's input pin of the same definition index
 * (ascending net id, the order buildLevelScene added them) and is set() to
 * that pin's net state -- QtPort is otherwise passive, set() is the only
 * way onto its net. One settle then propagates the seeds through the
 * level's interior. The instance's own scheduler is never touched, so
 * pending parent edits stay pending.
 *****************************************************************************/
void seedLevelInputs(CircuitScene& scene, const QtCircuit& source)
{
    std::vector<QtPort*> inputs;
    for (QGraphicsItem* item : scene.items())
        if (auto* port = dynamic_cast<QtPort*>(item);
            port != nullptr && port->direction() == QtPin::INPUT)
            inputs.push_back(port);
    std::sort(inputs.begin(), inputs.end(),
              [](const QtPort* a, const QtPort* b) {
                  return a->netId() < b->netId();
              });

    const std::size_t n =
        std::min(inputs.size(), source.definition().inputs.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const State value =
            source.inputPin(static_cast<int>(i))->net()->get_state();
        inputs[i]->set(value);
    }

    scene.simulate(); // propagate the seeds through the level's interior
}
} // namespace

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

    // Breadcrumb trail, pinned to the viewport's top-left corner; hidden
    // while the root scene shows.
    p_crumbs_ = new NavBreadcrumbs(viewport());
    p_crumbs_->move(0, 0);
    p_crumbs_->hide();
    connect(p_crumbs_, &NavBreadcrumbs::crumbClicked, this,
            &CircuitView::onCrumbClicked);
}

// ===========================================================================
// Drill-down navigation
// ===========================================================================

CircuitScene* CircuitView::currentScene() const
{
    return nav_stack_.empty() ? circuitscene_ : nav_stack_.top()->scene.get();
}

int CircuitView::navDepth() const
{
    return nav_stack_.depth();
}

/*****************************************************************************
 * @brief Opens one instance's definition as a new drill-down level
 * @param[in] instance The instance to drill into
 *****************************************************************************/
void CircuitView::pushInstance(QtCircuit* instance)
{
    if (!instance)
        return;
    pushLevel(instance->definition(), NavMode::INSTANCE, instance, {});
}

/*****************************************************************************
 * @brief Opens a library definition as a new drill-down level
 * @param[in] name Name of the definition to drill into
 *****************************************************************************/
void CircuitView::pushDefinition(const std::string& name)
{
    const SubcircuitDef* def = p_library_->get(name);
    if (!def)
        return;
    pushLevel(*def, NavMode::DEFINITION, nullptr, name);
}

/*****************************************************************************
 * @brief Builds a level from a definition and pushes it onto the stack
 * @param[in] def Definition the level shows
 * @param[in] mode Which side of the definition the level was opened from
 * @param[in] source Drilled instance (Instance mode), null otherwise
 * @param[in] lib_name Library definition name (Definition mode)
 * @details
 * The level scene inherits the outgoing scene's AutoRun state; an instance
 * level is seeded with the source's current input values and settled on
 * them. The view swaps to it and the breadcrumb trail and listeners follow.
 *****************************************************************************/
void CircuitView::pushLevel(const SubcircuitDef& def, NavMode mode,
                            QtCircuit* source, const std::string& lib_name)
{
    auto level = std::make_unique<NavLevel>();
    level->scene = buildLevelScene(def);
    // Building the level records its items as undo commands; the build is
    // not a user edit, so the level starts with a clean undo history.
    level->scene->undoStack()->clear();
    level->def = def;
    level->mode = mode;
    level->source = source;
    level->lib_name = lib_name;
    level->parent = nav_stack_.top();
    level->scene->setAutoRun(currentScene()->autoRun());
    // Instance entry: carry the parent's current input values into the
    // level and settle it once on them; a definition entry has no source.
    if (source)
        seedLevelInputs(*level->scene, *source);
    nav_stack_.push(std::move(level));

    setScene(nav_stack_.top()->scene.get());
    updateBreadcrumbs();
    emit sceneChanged(currentScene());
}

/*****************************************************************************
 * @brief Closes the top level, applying its edits (the Esc key)
 *****************************************************************************/
void CircuitView::popOneLevel()
{
    popTo(nav_stack_.depth() - 2);
}

/*****************************************************************************
 * @brief Closes every level above keep, applying their edits as it goes
 * @param[in] keep Index of the deepest level to keep; -1 for the root
 * @details
 * The exiting levels commit deepest first, so a level's edit lands on the
 * source item of the level below before that level extracts. A nested exit
 * commits straight into the parent scene's source item; the root-level exit
 * records its task 03 command as ONE undo macro on the root stack.
 *****************************************************************************/
void CircuitView::popTo(int keep)
{
    const int depth = nav_stack_.depth();
    if (keep >= depth - 1)
        return; // nothing above the kept level

    bool macro_open = false;
    for (int i = depth - 1; i > keep; --i)
    {
        NavLevel* level = nav_stack_.at(i);
        const SubcircuitDef extracted = extractLevelScene(*level->scene);
        if (i == 0)
        {
            // Root-level exit: the task 03 command, as ONE undo macro.
            if (!macro_open)
            {
                circuitscene_->undoStack()->beginMacro(tr("Exit subcircuit"));
                macro_open = true;
            }
            if (level->mode == NavMode::INSTANCE)
                circuitscene_->applyInstanceEdit(level->source, extracted);
            else
                circuitscene_->applyDefinitionEdit(level->lib_name, extracted,
                                                   *p_library_);
        }
        else if (level->source)
        {
            // Nested exit: commit into the parent scene's source item.
            level->source->rebuild(extracted);
        }
    }
    if (macro_open)
        circuitscene_->undoStack()->endMacro();

    nav_stack_.truncate(keep);
    setScene(keep >= 0 ? nav_stack_.at(keep)->scene.get() : circuitscene_);
    updateBreadcrumbs();
    emit sceneChanged(currentScene());
}

/*****************************************************************************
 * @brief Rebuilds the breadcrumb trail and its visibility from the stack
 * @details
 * The root segment is "Project"; every level adds "Name (Inst.)" or
 * "Name (Defn.)". The trail hides while the root scene shows.
 *****************************************************************************/
void CircuitView::updateBreadcrumbs()
{
    QStringList segments {tr("Project")};
    for (int i = 0; i < nav_stack_.depth(); ++i)
    {
        const NavLevel* level = nav_stack_.at(i);
        const bool defn = level->mode == NavMode::DEFINITION;
        const std::string name =
            defn
                ? level->lib_name
                : (level->source ? std::string(level->source->definition().name)
                                 : std::string());
        segments << QStringLiteral("%1 (%2)").arg(
            QString::fromStdString(name), defn ? tr("Defn.") : tr("Inst."));
    }
    p_crumbs_->setSegments(segments);
    // The view's first show re-centers the viewport's children, overriding
    // the ctor's move(); re-pin the strip to the corner and keep it on top
    // on every rebuild so it stays visible at the top-left at any depth.
    p_crumbs_->move(0, 0);
    p_crumbs_->raise();
    p_crumbs_->setVisible(!nav_stack_.empty());
}

/*****************************************************************************
 * @brief Closes every level above the clicked breadcrumb segment
 * @param[in] index Index of the clicked segment (0 = root)
 * @details
 * Segment 0 is the root; segment k keeps the levels 0..k-1 open.
 *****************************************************************************/
void CircuitView::onCrumbClicked(int index)
{
    popTo(index - 1);
}

/*****************************************************************************
 * @brief Key press: Esc closes one level while any level is open
 * @param[in] e The key event
 * @details
 * At root level the key falls through to the view's own handling.
 *****************************************************************************/
void CircuitView::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape && !nav_stack_.empty())
    {
        popOneLevel();
        e->accept();
        return;
    }
    QGraphicsView::keyPressEvent(e);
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

/*****************************************************************************
 * @brief Show event: re-pin the breadcrumb strip to the viewport corner
 * @param[in] e The show event
 * @details
 * The view's first show re-centers the viewport's children, overriding the
 * ctor's pin, so the strip is re-pinned on every show.
 *****************************************************************************/
void CircuitView::showEvent(QShowEvent* e)
{
    QGraphicsView::showEvent(e);
    p_crumbs_->move(0, 0);
}

/*****************************************************************************
 * @brief Resize event: re-pin the breadcrumb strip to the viewport corner
 * @param[in] e The resize event
 *****************************************************************************/
void CircuitView::resizeEvent(QResizeEvent* e)
{
    QGraphicsView::resizeEvent(e);
    p_crumbs_->move(0, 0);
}

/*****************************************************************************
 * @brief Viewport scroll: re-pin the breadcrumb strip after the scroll
 * @param[in] dx Horizontal scroll delta
 * @param[in] dy Vertical scroll delta
 * @details
 * Scrolling the viewport (Fit, middle-drag pan, scrollbar moves) carries
 * its child widgets along, stranding the strip mid-canvas; the re-pin keeps
 * it at the corner at any navigation depth.
 *****************************************************************************/
void CircuitView::scrollContentsBy(int dx, int dy)
{
    QGraphicsView::scrollContentsBy(dx, dy);
    p_crumbs_->move(0, 0);
}

CircuitView::~CircuitView()
{
    // Detach the view before the drill-down levels — and the scenes they
    // own — die with it, so the view never points at a destroyed scene.
    setScene(nullptr);
    nav_stack_.truncate(-1);
}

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
    // Collapse the ACTIVE scene's selection, matching the menu entry's
    // visibility check: inside a level that is the level, with its own
    // undo stack.
    auto def = currentScene()->createSubcircuit(name.toStdString());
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
 *         for a component selection, and the drill-down entries for a
 *         subcircuit instance or a pin sitting on one
 *****************************************************************************/
std::unique_ptr<QMenu> CircuitView::buildContextMenu(QGraphicsItem* item)
{
    auto menu = std::make_unique<QMenu>(this);

    // dynamic_cast, not qgraphicsitem_cast: the latter misses QtCircuit.
    auto* comp = dynamic_cast<QtComponent*>(item);

    bool has_component_selection = false;
    // The selection that matters is the ACTIVE scene's: the item under the
    // cursor lives there, and a level's selection is invisible at the root.
    for (QGraphicsItem* selected : currentScene()->selectedItems())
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

    // A pin sits on top of its parent item; the edit entries serve both.
    auto* circuit = dynamic_cast<QtCircuit*>(item);
    if (!circuit)
        circuit = dynamic_cast<QtCircuit*>(item->parentItem());
    if (circuit)
    {
        connect(menu->addAction(tr("Edit instance")), &QAction::triggered, this,
                [this, circuit] { pushInstance(circuit); });
        // The definition entry needs the name to resolve in the library,
        // and only at the root: inside a level the item is embedded, and a
        // Definition push there would drop the level's edits on exit.
        const std::string def_name = circuit->definition().name;
        if (navDepth() == 0 && p_library_->contains(def_name))
            connect(menu->addAction(tr("Edit definition")), &QAction::triggered,
                    this, [this, def_name] { pushDefinition(def_name); });
    }
    return menu;
}

/*****************************************************************************
 * @brief Context menu handler: offers the actions built for the item
 * @param[in] event The context menu event
 * @details
 * Blank space under the cursor gets no options. Rename and Properties act on
 * the component under the cursor; Create Subcircuit collapses the selection
 * and registers the extracted definition; Edit instance and Edit definition
 * open the drill-down levels.
 *****************************************************************************/
void CircuitView::contextMenuEvent(QContextMenuEvent* event)
{
    QGraphicsItem* item = itemAt(event->pos());
    if (!item)
        return;

    buildContextMenu(item)->exec(event->globalPos());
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
