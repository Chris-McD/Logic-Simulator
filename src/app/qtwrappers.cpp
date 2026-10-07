// File: qtwrappers.cpp
#include "qtwrappers.h"
#include "theme.h"

#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>

// ===========================================================================
// QtPin
// ===========================================================================
QtPin::QtPin(Direction dir, QtComponent *owner, const QPointF &pos)
    : QGraphicsItem(owner), m_dir(dir), m_owner(owner)
{
    setPos(pos);
    setAcceptHoverEvents(true);
    setZValue(1);
    setCursor(Qt::CrossCursor);
    setToolTip(dir == Input ? QStringLiteral("Input pin") : QStringLiteral("Output pin"));
}

QRectF QtPin::boundingRect() const { return {-8, -8, 16, 16}; }

QPainterPath QtPin::shape() const
{
    QPainterPath path;
    path.addEllipse(QPointF(0, 0), 7, 7);
    return path;
}

void QtPin::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QColor c = Theme::signal(m_state);

    if (m_hover || m_highlight) {
        p->setPen(QPen(Theme::Accent, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(QPointF(0, 0), 6.5, 6.5);
    }

    const bool filled = m_dir == Output || !m_wires.isEmpty();
    p->setPen(QPen(c, 1.5));
    p->setBrush(filled ? c : Theme::Background);
    p->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

void QtPin::setValue(State v)
{
    if (m_state == v)
        return;
    m_state = v;
    update();
    if (m_owner)
        m_owner->update();          // leads are drawn by the owner
}

void QtPin::addWire(QtWire *w)
{
    if (!m_wires.contains(w))
        m_wires.append(w);
    update();
}

void QtPin::removeWire(QtWire *w)
{
    m_wires.removeAll(w);
    update();
}

bool QtPin::canConnectTo(const QtPin *other) const
{
    return other && other != this
        && other->m_dir != m_dir
        && other->m_owner != m_owner;
}

void QtPin::setHighlighted(bool on)
{
    if (m_highlight == on)
        return;
    m_highlight = on;
    update();
}

void QtPin::hoverEnterEvent(QGraphicsSceneHoverEvent *) { m_hover = true;  update(); }
void QtPin::hoverLeaveEvent(QGraphicsSceneHoverEvent *) { m_hover = false; update(); }


// ===========================================================================
// QtWire
// ===========================================================================
QtWire::QtWire(QtPin *from, QtPin *to) : m_from(from), m_to(to)
{
    setFlag(ItemIsSelectable);
    setZValue(-1);
    // Transparent wide pen only so boundingRect() covers the selection halo.
    setPen(QPen(Qt::transparent, 9));
    m_from->addWire(this);
    m_to->addWire(this);
    updatePath();
}

QtWire::~QtWire()
{
    m_from->removeWire(this);
    m_to->removeWire(this);
}

static double snap(double v)
{
    return std::round(v / Theme::GridSize) * Theme::GridSize;
}

QPainterPath QtWire::route(const QPointF &a, const QPointF &b)
{
    QPainterPath path(a);
    const double stub = 20;

    if (b.x() >= a.x() + stub) {
        // Normal left-to-right: out, across at the midpoint, in.
        const double midX = snap((a.x() + b.x()) / 2);
        path.lineTo(midX, a.y());
        path.lineTo(midX, b.y());
    } else {
        // Target is behind the source: loop around.
        const double midY = snap((a.y() + b.y()) / 2);
        path.lineTo(a.x() + stub, a.y());
        path.lineTo(a.x() + stub, midY);
        path.lineTo(b.x() - stub, midY);
        path.lineTo(b.x() - stub, b.y());
    }
    path.lineTo(b);
    return path;
}

void QtWire::updatePath()
{
    setPath(route(m_from->scenePos(), m_to->scenePos()));
    for (QtWire *sibling : m_from->wires())   // junction dots may have moved
        sibling->update();
}

QPainterPath QtWire::shape() const
{
    QPainterPathStroker s;
    s.setWidth(10);
    return s.createStroke(path());
}

void QtWire::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    p->setBrush(Qt::NoBrush);

    if (isSelected()) {
        QColor halo = Theme::Accent;
        halo.setAlpha(120);
        p->setPen(QPen(halo, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path());
    }

    const QColor c = Theme::signal(m_from->state());
    p->setPen(QPen(c, Theme::WireWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path());

    // Junction dots: where wires fanning out from the same output share a
    // vertical trunk, mark the branch points so joins read differently
    // from plain crossings.
    const QPointF a = m_from->scenePos(), b = m_to->scenePos();
    if (m_from->wires().size() < 2 || b.x() < a.x() + 20)
        return;
    const double midX = snap((a.x() + b.x()) / 2);
    double yMin = a.y(), yMax = a.y();
    for (QtWire *w : m_from->wires()) {
        const QPointF wb = w->m_to->scenePos();
        if (wb.x() < a.x() + 20 || !qFuzzyCompare(snap((a.x() + wb.x()) / 2) + 1, midX + 1))
            continue;
        yMin = qMin(yMin, wb.y());
        yMax = qMax(yMax, wb.y());
    }
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    if (b.y() > yMin && b.y() < yMax) p->drawEllipse(QPointF(midX, b.y()), 4, 4);
    if (a.y() > yMin && a.y() < yMax) p->drawEllipse(QPointF(midX, a.y()), 4, 4);
}

