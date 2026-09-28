// File: circuitscene.cpp
#include "circuitscene.h"


CircuitScene::CircuitScene(QObject *parent) : QGraphicsScene(parent)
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

bool CircuitScene::connectPins(QtPin *a, QtPin *b)
{
    if (!a || !a->canConnectTo(b))
        return false;
    QtPin *out = a->direction() == QtPin::Output ? a : b;
    QtPin *in  = a->direction() == QtPin::Input  ? a : b;

    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire *> old = in->wires();
    qDeleteAll(old);

    addItem(new QtWire(out, in));
    simulate();
    return true;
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
    QList<QtComponent *> comps;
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
                const bool v = !in->wires().isEmpty() && in->wires().first()->from()->value();
                if (in->value() != v) { in->setValue(v); changed = true; }
            }
        }
        for (QtComponent *c : comps) {
            QList<bool> before;
            for (QtPin *o : c->outputs()) before << o->value();
            c->evaluate();
            for (int i = 0; i < c->outputs().size(); ++i)
                if (c->outputs()[i]->value() != before[i]) changed = true;
        }
        if (!changed)
            break;
    }

    for (QtWire *w : wires)
        w->update();
}

void CircuitScene::drawBackground(QPainter *p, const QRectF &rect)
{
    p->fillRect(rect, Theme::Background);

    const double g = Theme::GridSize;
    const double left = std::floor(rect.left() / g) * g;
    const double top  = std::floor(rect.top()  / g) * g;

    QVector<QPointF> minor, major;
    for (double x = left; x < rect.right(); x += g) {
        for (double y = top; y < rect.bottom(); y += g) {
            const bool isMajor = std::fmod(std::abs(x), g * 5) < 0.5
                              && std::fmod(std::abs(y), g * 5) < 0.5;
            (isMajor ? major : minor) << QPointF(x, y);
        }
    }
    p->setPen(QPen(Theme::GridDot, 1.2));
    p->drawPoints(minor.constData(), int(minor.size()));
    p->setPen(QPen(Theme::GridMajor, 2.2, Qt::SolidLine, Qt::RoundCap));
    p->drawPoints(major.constData(), int(major.size()));
}

QtPin *CircuitScene::pinAt(const QPointF &scenePos) const
{
    for (QGraphicsItem *it : items(scenePos))
        if (auto *p = qgraphicsitem_cast<QtPin *>(it))
            return p;
    return nullptr;
}

void CircuitScene::setTarget(QtPin *p)
{
    if (m_target == p)
        return;
    if (m_target) m_target->setHighlighted(false);
    m_target = p;
    if (m_target) m_target->setHighlighted(true);
}

void CircuitScene::updatePreview(const QPointF &scenePos)
{
    QtPin *hit = pinAt(scenePos);
    setTarget(hit && m_dragPin->canConnectTo(hit) ? hit : nullptr);

    const QPointF start = m_dragPin->scenePos();
    const QPointF end = m_target ? m_target->scenePos() : scenePos;
    m_preview->setPath(m_dragPin->direction() == QtPin::Output
                           ? QtWire::route(start, end)
                           : QtWire::route(end, start));
}

void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (QtPin *p = pinAt(e->scenePos())) {
            m_dragPin = p;
            m_dragPin->setHighlighted(true);
            m_preview = new QGraphicsPathItem;
            QPen pen(Theme::Accent, 2, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
            m_preview->setPen(pen);
            m_preview->setZValue(10);
            addItem(m_preview);
            updatePreview(e->scenePos());
            e->accept();
            return;
        }
    }
    QGraphicsScene::mousePressEvent(e);
}

void CircuitScene::mouseMoveEvent(QGraphicsSceneMouseEvent *e)
{
    if (m_dragPin) {
        updatePreview(e->scenePos());
        e->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(e);
}

void CircuitScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
    if (m_dragPin) {
        QtPin *target = m_target;
        setTarget(nullptr);
        m_dragPin->setHighlighted(false);
        delete m_preview;
        m_preview = nullptr;
        if (target)
            connectPins(m_dragPin, target);
        m_dragPin = nullptr;
        e->accept();
        return;
    }
    QGraphicsScene::mouseReleaseEvent(e);
}

