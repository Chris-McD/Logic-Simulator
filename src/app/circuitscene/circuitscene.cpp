// File: circuitscene.cpp
#include "circuitscene.h"

#include <cmath>


CircuitScene::CircuitScene(std::string label, QObject *parent) 
    : QGraphicsScene(parent), Circuit(label)
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(Theme::Background);
}

CircuitScene::~CircuitScene()
{
    // Delete the items while the scheduler and nets still exist (this
    // destructor runs before the Circuit base is destroyed).
    clearCircuit();
}

QList<QtComponent *> CircuitScene::components() const
{
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : items())
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
    return comps;
}

void CircuitScene::requeueAll()
{
    for (QtComponent *c : components())
        c->queueAll(p_scheduler_);
}

void CircuitScene::addComponent(QtComponent *c, const QPointF &pos)
{
    addItem(c);
    c->setPos(pos); // snapped by QtComponent::itemChange

    // Join the scene's scheduler and queue the first evaluation.
    c->attachScheduler(p_scheduler_);
    c->queueAll(p_scheduler_);
    simulate();
}

bool CircuitScene::connectPins(QtPin *a, QtPin *b)
{
    if (!a || !a->canConnectTo(b))
        return false;

    QtPin *out = a->direction() == QtPin::Output ? a : b;
    QtPin *in  = a->direction() == QtPin::Input  ? a : b;

    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire*> old = in->wires();
    qDeleteAll(old);

    // The QtWire constructor registers itself with both pins, and the input
    // pin then points its component at the output pin's Net.
    addItem(new QtWire(out, in));

    // The net did not change value, so nothing would wake the load up on
    // its own. Queue it by hand.
    p_scheduler_->schedule_eval(in->owner());
    simulate();
    return true;
}

void CircuitScene::deleteSelected()
{
    QList<QtWire *> wires;
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : selectedItems()) {
        if (auto *w = qgraphicsitem_cast<QtWire*>(it))
            wires << w;
        else if (auto *c = qgraphicsitem_cast<QtComponent*>(it))
            comps << c;
    }

    // The scheduler holds raw pointers to queued components and nets. Throw
    // the queues away BEFORE deleting anything they might point at.
    p_scheduler_->clear();

    qDeleteAll(wires); // first, so components don't delete them twice
    qDeleteAll(comps); // deletes any remaining attached wires

    // Loads that lost their driver must see the change: recompute everything.
    requeueAll();
    simulate();
}

void CircuitScene::clearCircuit()
{
    p_scheduler_->clear();
    const QList<QtComponent *> comps = components();
    qDeleteAll(comps);   // each one deletes its own wires
}

// Runs the simulator until the circuit settles (bounded by settle(), so
// oscillating feedback loops can't hang the UI), then pushes the resulting
// net values back onto the pins so leads and wires change colour.
void CircuitScene::simulate()
{
    settle();
    for (QtComponent *c : components())
        c->syncPins();
    update();
}


void CircuitScene::drawBackground(QPainter *p, const QRectF &rect)
{
    p->fillRect(rect, Theme::Background);

    const double gridSize = Theme::GridSize;
    const double left = std::floor(rect.left() / gridSize) * gridSize;
    const double top  = std::floor(rect.top()  / gridSize) * gridSize;

    QVector<QPointF> minorPoints, majorPoints;
    
    // iterate through & add the points
    for (double x = left; x < rect.right(); x += gridSize)
    {
        for (double y = top; y < rect.bottom(); y += gridSize)
        {
            const bool isMajor = std::fmod(std::abs(x), gridSize * 5) < 0.5
                              && std::fmod(std::abs(y), gridSize * 5) < 0.5;
            (isMajor ? majorPoints : minorPoints) << QPointF(x, y);
        }
    }

    p->setPen(QPen(Theme::GridDot, 1.2));
    p->drawPoints(minorPoints.constData(), int(minorPoints.size()));

    p->setPen(QPen(Theme::GridMajor, 2.2, Qt::SolidLine, Qt::RoundCap));
    p->drawPoints(majorPoints.constData(), int(majorPoints.size()));
}


QtPin* CircuitScene::pinAt(const QPointF &scenePos) const
{
    for (QGraphicsItem *it : items(scenePos))
        if (auto *p = qgraphicsitem_cast<QtPin *>(it))
            return p;
    return nullptr;
}


void CircuitScene::setTarget(QtPin *p)
{
    if (target == p)
        return;
    if (target) target->setHighlighted(false);
    target = p;
    if (target) target->setHighlighted(true);
}


void CircuitScene::updatePreview(const QPointF &scenePos)
{
    QtPin* hit = pinAt(scenePos);
    setTarget(hit && dragPin->canConnectTo(hit) ? hit : nullptr);

    const QPointF start = dragPin->scenePos();
    const QPointF end = target ? target->scenePos() : scenePos;
    wirePreview->setPath(dragPin->direction() == QtPin::Output
                           ? QtWire::route(start, end)
                           : QtWire::route(end, start));
}


void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (QtPin *p = pinAt(e->scenePos())) {
            dragPin = p;
            dragPin->setHighlighted(true);
            wirePreview = new QGraphicsPathItem;
            QPen pen(Theme::Accent, 2, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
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


void CircuitScene::mouseMoveEvent(QGraphicsSceneMouseEvent *e)
{
    if (dragPin) {
        updatePreview(e->scenePos());
        e->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(e);
}


void CircuitScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
    if (dragPin) {
        QtPin *from = dragPin;
        QtPin *to = target; // valid pin under the cursor, or nullptr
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

