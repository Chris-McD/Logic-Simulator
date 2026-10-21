// File: circuitscene.cpp
#include "circuitscene.h"


CircuitScene::CircuitScene(std::string label, QObject *parent) 
    : QGraphicsScene(parent), Circuit(label)
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(Theme::Background);
}

void CircuitScene::addComponent(QtComponent *c, const QPointF &pos)
{
    addItem(c);
    c->setPos(pos);          // snapped by QtComponent::itemChange
    simulate();
}

bool CircuitScene::connectComponents(QtComponent *a, QtComponent *b)
{
    return true;
    // TODO: UNIMPLEMENTED
    /*if (!a || !a->canConnectTo(b))
        return false;
    QtPin *out = a->direction() == QtPin::Output ? a : b;
    QtPin *in  = a->direction() == QtPin::Input  ? a : b;

    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire *> old = in->wires();
    qDeleteAll(old);

    addItem(new QtWire(out, in));
    simulate();
    return true;*/
}

void CircuitScene::deleteSelected()
{
    QList<QtWire *> wires;
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : selectedItems()) {
        if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            wires << w;
        else if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
    }
    qDeleteAll(wires);   // first, so components don't delete them twice
    qDeleteAll(comps);   // deletes any remaining attached wires
    simulate();
}

void CircuitScene::clearCircuit()
{
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : items())
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
    qDeleteAll(comps);
}

// Iterative propagation until the circuit settles (bounded, so
// oscillating feedback loops can't hang the UI).
void CircuitScene::simulate()
{
    settle();
    /*QList<QtComponent *> comps;
    QList<QtWire *> wires;
    for (QGraphicsItem *it : items()) {
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
        else if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            wires << w;
    }

    for (int iter = 0; iter < 100; ++iter) {
        bool changed = false;
        for (QtComponent *c : comps) {
            for (QtPin *in : c->inputs()) {
                const bool v = !in->wires().isEmpty() && in->wires().first()->from()->state();
                if (in->state() != v) { in->setValue(v); changed = true; }
            }
        }
        for (QtComponent *c : comps) {
            QList<bool> before;
            for (QtPin *o : c->outputs()) before << o->state();
            c->evaluate();
            for (int i = 0; i < c->outputs().size(); ++i)
                if (c->outputs()[i]->value() != before[i]) changed = true;
        }
        if (!changed)
            break;
    }

    for (QtWire *w : wires)
        w->update();*/
}

/************************************************************************
 * @brief Draws the background for the CircuitScene
 * @param[in] p Painter
 * @param[in] rect Rect
 ************************************************************************/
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

/************************************************************************
 * @brief Fetches pin.
 * @param[in] scenePos Clicked position
 * @return The pin at the position scenePos or nullptr.
 ************************************************************************/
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
    preview->setPath(dragPin->direction() == QtPin::Output
                           ? QtWire::route(start, end)
                           : QtWire::route(end, start));
}

void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (QtPin *p = pinAt(e->scenePos())) {
            dragPin = p;
            dragPin->setHighlighted(true);
            preview = new QGraphicsPathItem;
            QPen pen(Theme::Accent, 2, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
            preview->setPen(pen);
            preview->setZValue(10);
            addItem(preview);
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
        QtPin *target = target;
        setTarget(nullptr);
        dragPin->setHighlighted(false);
        delete preview;
        preview = nullptr;
        //if (target)
            //connectComponents(dragPin, target);
        dragPin = nullptr;
        e->accept();
        return;
    }
    QGraphicsScene::mouseReleaseEvent(e);
}

