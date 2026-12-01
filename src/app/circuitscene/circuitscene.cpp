/****************************************************************************
 *
 * @file circuitscene.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitScene class implementation of the GUI.
 * Draws the grid background, handles drag-to-wire and pin connections,
 * deletion, and propagates the simulation through the gates. Every edit
 * of the circuit goes through an undo stack.
 *
 ****************************************************************************/
// File: circuitscene.cpp
#include "circuitscene.h"
#include <cmath>
#include "undocommands.h"

// subcircuit.h uses `slots` as a local variable name, but the Qt headers
// above define it as a macro. Undefine it here, before QtCircuit pulls that
// header in; nothing in this translation unit needs the keyword.
#undef slots
#include "../qtwrappers/qtcircuit/qtcircuit.h"


/*****************************************************************************
 * @brief CircuitScene constructor, creates the scene with a label
 * @param[in] label Label for the scene/circuit
 * @param[in] parent Parent object for the scene
 *****************************************************************************/
CircuitScene::CircuitScene(std::string label, QObject* parent)
    : QGraphicsScene(parent), Circuit(label)
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(Theme::Background);
}

/*****************************************************************************
 * @brief CircuitScene destructor, clears the circuit before cleanup
 * @details
 * Runs resetCircuit() so the scheduler and nets are gone before the base
 * Circuit is destroyed (this destructor runs before the Circuit base is
 * destroyed).
 *****************************************************************************/
CircuitScene::~CircuitScene()
{
    // Delete the items while the scheduler and nets still exist (this
    // destructor runs before the Circuit base is destroyed).
    resetCircuit();
}

/*****************************************************************************
 * @brief CircuitScene components() returns every QtComponent in the scene
 * @return List of QtComponent in the scene, excluding pins and wires
 *****************************************************************************/
QList<QtComponent*> CircuitScene::components() const
{
    QList<QtComponent*> comps;
    for (QGraphicsItem* it : items())
        // qgraphicsitem_cast matches only the exact QtComponent::Type, so it
        // misses QtCircuit (UserType+4). dynamic_cast keeps every subclass in
        // simulate(), requeueAll(), delete/clear and boundary-wire lookup.
        if (auto* c = dynamic_cast<QtComponent*>(it))
            comps << c;
    return comps;
}

/*****************************************************************************
 * @brief CircuitScene selectAllItems selects every selectable scene item
 * @details
 * Components (including QtCircuit) and wires carry ItemIsSelectable, while
 * pins and the wire preview do not. Selection is a plain Qt state change, so
 * it does not push a command on the undo stack.
 *****************************************************************************/
void CircuitScene::selectAllItems()
{
    for (QGraphicsItem* it : items())
        if (it->flags() & QGraphicsItem::ItemIsSelectable)
            it->setSelected(true);
}

/*****************************************************************************
 * @brief CircuitScene requeueAll queues every component and net so the
 *        whole circuit is recomputed
 *****************************************************************************/
void CircuitScene::requeueAll()
{
    for (QtComponent* c : components())
        c->queueAll(p_scheduler_);
}


// ===========================================================================
// Undoable edits (UI level)
// ===========================================================================

/*****************************************************************************
 * @brief CircuitScene addComponent places a component in the scene and in
 *        the simulation (undoable)
 * @param[in] c Component, the scene takes ownership
 * @param[in] pos Where to put it (snapped to the grid)
 *****************************************************************************/
void CircuitScene::addComponent(QtComponent* c, const QPointF& pos)
{
    if (!c)
        return;
    undoStk.push(new AddComponentCommand(this, c, pos));
}

/*****************************************************************************
 * @brief CircuitScene connectPins wires an output pin to an input pin (either
 *        order), undoable
 * @param[in] a First pin
 * @param[in] b Second pin
 * @return false if the pins can't be connected (same direction, same
 *         component, null). An input already wired is re-wired.
 *****************************************************************************/
bool CircuitScene::connectPins(QtPin* a, QtPin* b)
{
    if (!a || !a->canConnectTo(b))
        return false;

    QtPin* out = a->direction() == QtPin::Output ? a : b;
    QtPin* in = a->direction() == QtPin::Input ? a : b;

    // An input can only be driven by one wire. Remember who drove it so
    // undo can put that wire back.
    QtPin* replacedOut = nullptr;
    const QList<QtWire*> old = in->wires();
    if (!old.isEmpty())
        replacedOut = old.first()->from();

    if (replacedOut == out)
        return true; // already wired exactly like this, nothing to undo

    undoStk.push(new ConnectCommand(this, out, in, replacedOut));
    return true;
}

/*****************************************************************************
 * @brief CircuitScene deleteSelected deletes the selected wires and
 *        components as a single undo step
 *****************************************************************************/
void CircuitScene::deleteSelected()
{
    // Collect first: the commands delete the items we are looking at.
    // Wires are remembered by their pins, never by pointer.
    QList<WireEnds> wires;
    QList<QtComponent*> comps;

    for (QGraphicsItem* it : selectedItems())
    {
        if (auto* w = qgraphicsitem_cast<QtWire*>(it))
            wires << WireEnds {w->from(), w->to()};
        else if (auto* c = qgraphicsitem_cast<QtComponent*>(it))
            comps << c;
    }

    if (wires.isEmpty() && comps.isEmpty())
        return;

    undoStk.beginMacro(tr("Delete selection"));

    // Components first: each one takes its own wires with it.
    for (QtComponent* c : comps)
        undoStk.push(new RemoveComponentCommand(this, c));

    // Then the selected wires that are still there (the ones attached to a
    // removed component are already gone).
    for (const WireEnds& e : wires)
        if (findWire(e.out, e.in))
            undoStk.push(new DisconnectCommand(this, e.out, e.in));

    undoStk.endMacro();
}

/*****************************************************************************
 * @brief CircuitScene createSubcircuit collapses the selection into one item
 * @param[in] name Name of the extracted definition
 * @return The definition used, or nullopt if nothing was selected
 *****************************************************************************/
std::optional<SubcircuitDef> CircuitScene::createSubcircuit(
    const std::string& name)
{
    QList<QtComponent*> comps;
    QList<WireEnds> selectedWires;
    for (QGraphicsItem* it : selectedItems())
    {
        if (auto* w = qgraphicsitem_cast<QtWire*>(it))
            selectedWires << WireEnds {w->from(), w->to()};
        else if (auto* c = qgraphicsitem_cast<QtComponent*>(it))
            comps << c;
    }
    if (comps.isEmpty())
        return std::nullopt;

    std::vector<SelectedComponent> selected;
    QPointF centre;
    for (QtComponent* c : comps)
    {
        selected.push_back(SelectedComponent {static_cast<Component*>(c),
                                              c->pos().x(), c->pos().y()});
        centre += c->pos();
    }
    centre /= comps.size();

    // Read the net graph while the selection is still intact.
    Extraction ex = extract_definition(std::move(selected), name);

    undoStk.beginMacro(tr("Create subcircuit"));

    // Internal wires are disconnected first, so undo only recreates them
    // after the components on both ends have been put back. Wires on the
    // boundary are deleted with their selected component and come back via
    // the ConnectCommands below.
    for (const WireEnds& e : selectedWires)
        if (e.out && e.in && e.out->owner() && e.in->owner() &&
            comps.contains(e.out->owner()) && comps.contains(e.in->owner()) &&
            findWire(e.out, e.in))
            undoStk.push(new DisconnectCommand(this, e.out, e.in));

    for (QtComponent* c : comps)
        undoStk.push(new RemoveComponentCommand(this, c));

    auto* circuit = new QtCircuit(ex.def);
    undoStk.push(new AddComponentCommand(this, circuit, centre));

    for (const BoundaryWire& bw : ex.boundary)
    {
        QtComponent* outside = nullptr;
        for (QtComponent* c : components())
            if (static_cast<Component*>(c) == bw.outside)
            {
                outside = c;
                break;
            }
        if (!outside)
            continue;

        // An input port is a load on the boundary net (the outside driver
        // feeds it); an output port is the driver (the outside load reads it).
        QtPin* subPin = bw.isOutput ? circuit->outputPin(bw.subPinIndex)
                                    : circuit->inputPin(bw.subPinIndex);
        QtPin* out = bw.isOutput ? subPin : outside->outputPin(bw.outsidePin);
        QtPin* in = bw.isOutput ? outside->inputPin(bw.outsidePin) : subPin;
        if (out && in)
            undoStk.push(new ConnectCommand(this, out, in, nullptr));
    }

    undoStk.endMacro();
    return ex.def;
}

/*****************************************************************************
 * @brief CircuitScene clearCircuit deletes everything as a single undo step
 *****************************************************************************/
void CircuitScene::clearCircuit()
{
    const QList<QtComponent*> comps = components();
    if (comps.isEmpty())
        return;

    undoStk.beginMacro(tr("Clear circuit"));
    for (QtComponent* c : comps)
        undoStk.push(new RemoveComponentCommand(this, c));
    undoStk.endMacro();
}

/*****************************************************************************
 * @brief CircuitScene toggleSwitch flips a switch, undoable
 * @param[in] sw The switch component
 *****************************************************************************/
void CircuitScene::toggleSwitch(QtSwitch* sw)
{
    if (!sw)
        return;
    const State before = sw->get_state();
    undoStk.push(new ToggleSwitchCommand(this, sw, before));
}

/*****************************************************************************
 * @brief CircuitScene renameLabel renames a component label, undoable
 * @param[in] c Component
 * @param[in] text New label
 *****************************************************************************/
void CircuitScene::renameLabel(QtComponent* c, const QString& text)
{
    if (!c)
        return;
    const QString before = QString::fromStdString(c->label());
    if (before == text)
        return;
    undoStk.push(new RenameLabelCommand(this, c, before, text));
}

void CircuitScene::dragComponent(QtComponent* c, QPointF before)
{
    if (!c)
        return;
    if (before == c->pos())
        return;
    undoStk.push(new DragCommand(this, c, before, c->pos()));
}

/*****************************************************************************
 * @brief CircuitScene resetCircuit deletes everything with no undo and
 *        wipes the undo history
 * @details
 * For "new circuit", "load file" and the destructor. The history has to go
 * too: its commands point at objects that are about to disappear.
 *****************************************************************************/
void CircuitScene::resetCircuit()
{
    p_scheduler_->clear();
    undoStk.clear(); // deletes components held by commands
    const QList<QtComponent*> comps = components();
    qDeleteAll(comps); // each one deletes its own wires
}


// ===========================================================================
// Raw operations (called by the undo commands)
// ===========================================================================

/*****************************************************************************
 * @brief CircuitScene doAddComponent places a component in the scene and in
 *        the simulation
 * @param[in] c Component, the scene takes ownership
 * @param[in] pos Where to put it (snapped to the grid)
 *****************************************************************************/
void CircuitScene::doAddComponent(QtComponent* c, const QPointF& pos)
{
    addItem(c);
    c->setPos(pos); // snapped by QtComponent::itemChange

    // Join the scene's scheduler and queue the first evaluation.
    c->attachScheduler(p_scheduler_);
    c->queueAll(p_scheduler_);
    simulate();
}

/*****************************************************************************
 * @brief CircuitScene doRemoveComponent takes a component out of the scene
 *        without deleting it
 * @param[in] c Component. Ownership passes to the caller (the undo command).
 * @return The wires that were attached to it, so they can be recreated
 *****************************************************************************/
QList<WireEnds> CircuitScene::doRemoveComponent(QtComponent* c)
{
    // Record and collect the wires on all of the component's pins. A wire
    // joins two different components, so it shows up only once here.
    QList<WireEnds> ends;
    QList<QtWire*> wires;

    for (QtPin* p : c->pins())
    {
        for (QtWire* w : p->wires())
        {
            wires << w;
            ends << WireEnds {w->from(), w->to()};
        }
    }

    // The scheduler holds raw pointers to queued components and nets. Throw
    // the queues away BEFORE deleting anything they might point at.
    p_scheduler_->clear();

    qDeleteAll(wires); // unlinks the nets of the loads
    removeItem(c);     // the pins go with it; the component stays alive

    // Loads that lost their driver must see the change: recompute everything.
    requeueAll();
    simulate();
    return ends;
}

/*****************************************************************************
 * @brief CircuitScene doConnect creates a wire out -> in
 * @param[in] from Output pin
 * @param[in] to Input pin; any wire already on it is replaced
 *****************************************************************************/
void CircuitScene::doConnect(QtPin* from, QtPin* to)
{
    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire*> old = to->wires();
    qDeleteAll(old);

    // The QtWire constructor registers itself with both pins, and the input
    // pin then points its component at the output pin's Net.
    addItem(new QtWire(from, to));

    // The net did not change value, so nothing would wake the load up on
    // its own. Queue it by hand.
    p_scheduler_->schedule_eval(to->owner());
    simulate();
}

/*****************************************************************************
 * @brief CircuitScene doDisconnect deletes the wire out -> in if it exists
 * @param[in] from Output pin
 * @param[in] to Input pin
 *****************************************************************************/
void CircuitScene::doDisconnect(QtPin* from, QtPin* to)
{
    QtWire* w = findWire(from, to);
    if (!w)
        return;

    p_scheduler_->clear();
    delete w;

    // The load lost its driver: recompute everything.
    requeueAll();
    simulate();
}

/*****************************************************************************
 * @brief Sets a switch state and re-runs the
 *        simulation
 * @param[in] sw The switch component
 * @param[in] on New state
 *****************************************************************************/
void CircuitScene::doToggleSwitch(QtSwitch* sw, State on)
{
    sw->set(on);
    sw->queueAll(p_scheduler_);
    simulate();
}

/*****************************************************************************
 * @brief CircuitScene doSetLabel sets a component label
 * @param[in] c Component
 * @param[in] text New label
 *****************************************************************************/
void CircuitScene::doSetLabel(QtComponent* c, const QString& text)
{
    c->setLabel(text);
}

void CircuitScene::doDragComponent(QtComponent* c, const QPointF& point)
{
    c->setPos(point);
    c->update();
}

/*****************************************************************************
 * @brief CircuitScene findWire finds the wire joining two pins
 * @param[in] from Output pin
 * @param[in] to Input pin
 * @return The wire or nullptr
 *****************************************************************************/
QtWire* CircuitScene::findWire(QtPin* from, QtPin* to) const
{
    for (QtWire* w : from->wires())
        if (w->to() == to)
            return w;
    return nullptr;
}

/*****************************************************************************
 * @brief CircuitScene simulate runs the simulator until the circuit settles,
 *        then syncs pins so leads and wires change colour
 * @details
 * Calls settle() on the circuit (bounded by settle(), so oscillating
 * feedback loops can't hang the UI), then copies the committed net values
 * back onto the pins so leads and wires change colour, then repaints.
 *****************************************************************************/
void CircuitScene::simulate()
{
    settle();
    for (QtComponent* c : components())
        c->syncPins();
    update();
}


/*****************************************************************************
 * @brief CircuitScene drawBackground draws the background for the scene
 * @param[in] p Painter
 * @param[in] rect Rect
 *****************************************************************************/
void CircuitScene::drawBackground(QPainter* p, const QRectF& rect)
{
    p->fillRect(rect, Theme::Background);

    const double gridSize = Theme::GridSize;
    const double left = std::floor(rect.left() / gridSize) * gridSize;
    const double top = std::floor(rect.top() / gridSize) * gridSize;

    QVector<QPointF> minorPoints, majorPoints;

    // iterate through & add the points
    for (double x = left; x < rect.right(); x += gridSize)
    {
        for (double y = top; y < rect.bottom(); y += gridSize)
        {
            const bool isMajor = std::fmod(std::abs(x), gridSize * 5) < 0.5 &&
                                 std::fmod(std::abs(y), gridSize * 5) < 0.5;
            (isMajor ? majorPoints : minorPoints) << QPointF(x, y);
        }
    }

    p->setPen(QPen(Theme::GridDot, 1.2));
    p->drawPoints(minorPoints.constData(), int(minorPoints.size()));

    p->setPen(QPen(Theme::GridMajor, 2.2, Qt::SolidLine, Qt::RoundCap));
    p->drawPoints(majorPoints.constData(), int(majorPoints.size()));
}


/*****************************************************************************
 * @brief CircuitScene pinAt fetches the pin at the given scene position
 * @param[in] scenePos Clicked position
 * @return The pin at the position scenePos or nullptr.
 *****************************************************************************/
QtPin* CircuitScene::pinAt(const QPointF& scenePos) const
{
    for (QGraphicsItem* it : items(scenePos))
        if (auto* p = qgraphicsitem_cast<QtPin*>(it))
            return p;
    return nullptr;
}


/*****************************************************************************
 * @brief CircuitScene setTarget sets the currently highlighted pin
 * @param[in] p Target pin
 *****************************************************************************/
void CircuitScene::setTarget(QtPin* p)
{
    if (target == p)
        return;
    if (target)
        target->setHighlighted(false);
    target = p;
    if (target)
        target->setHighlighted(true);
}


/*****************************************************************************
 * @brief CircuitScene updatePreview updates the preview of where a wire will
 *        go
 * @param[in] scenePos Mouse position
 *****************************************************************************/
void CircuitScene::updatePreview(const QPointF& scenePos)
{
    QtPin* hit = pinAt(scenePos);
    setTarget(hit && dragPin->canConnectTo(hit) ? hit : nullptr);

    const QPointF start = dragPin->scenePos();
    const QPointF end = target ? target->scenePos() : scenePos;

    wirePreview->setPath(dragPin->direction() == QtPin::Output
                             ? QtWire::route(start, end)
                             : QtWire::route(end, start));
}


/*****************************************************************************
 * @brief CircuitScene mousePressEvent handles a left-button press on a pin
 *         to start wire dragging, otherwise falls back to scene handling
 * @param[in] e The mouse press event
 *****************************************************************************/
void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
    {
        if (QtPin* p = pinAt(e->scenePos()))
        {
            dragPin = p;
            dragPin->setHighlighted(true);
            wirePreview = new QGraphicsPathItem;
            QPen pen(Theme::Accent, 2, Qt::DashLine, Qt::RoundCap,
                     Qt::RoundJoin);

            wirePreview->setPen(pen);
            wirePreview->setZValue(10);

            addItem(wirePreview);
            updatePreview(e->scenePos());

            e->accept();
            return;
        }
    }
    QGraphicsScene::mousePressEvent(e);
}


/*****************************************************************************
 * @brief CircuitScene mouseMoveEvent updates the wire preview while dragging,
 *         otherwise falls back to scene move handling
 * @param[in] e The mouse move event
 *****************************************************************************/
void CircuitScene::mouseMoveEvent(QGraphicsSceneMouseEvent* e)
{
    if (dragPin)
    {
        updatePreview(e->scenePos());
        e->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(e);
}


/*****************************************************************************
 * @brief CircuitScene mouseReleaseEvent releases a wire drag and connects the
 *         pins, otherwise falls back to scene release handling
 * @param[in] e The mouse release event
 *****************************************************************************/
void CircuitScene::mouseReleaseEvent(QGraphicsSceneMouseEvent* e)
{
    if (dragPin)
    {
        QtPin* from = dragPin;
        QtPin* to = target; // valid pin under the cursor, or nullptr

        setTarget(nullptr);
        from->setHighlighted(false);
        delete wirePreview;
        wirePreview = nullptr;
        dragPin = nullptr;
        if (to)
            connectPins(from, to);
        e->accept();
        return;
    }
    QGraphicsScene::mouseReleaseEvent(e);
}
