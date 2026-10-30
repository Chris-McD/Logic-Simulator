// File: qtwire.cpp
#include "qtwire.h"


QtWire::QtWire(QtPin *from, QtPin *to) : from_(from), to_(to)
{
    setFlag(ItemIsSelectable);
    setZValue(-1);
    // Transparent wide pen only so boundingRect() covers the selection halo.
    setPen(QPen(Qt::transparent, 9));
    from_->addWire(this);
    to_->addWire(this);
    updatePath();
}

QtWire::~QtWire()
{
    from_->removeWire(this);
    to_->removeWire(this);
}

static double snap(double v)
{
    return std::round(v / Theme::GridSize) * Theme::GridSize;
}

/************************************************************************
 * @brief Routes wires between 2 points.
 * @param[in] a Point a
 * @param[in] b Point b
 * @return Path
 ************************************************************************/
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
    setPath(route(from_->scenePos(), to_->scenePos()));
    for (QtWire *sibling : from_->wires())   // junction dots may have moved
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

    const QColor c = Theme::stateColor(from_->state());

    p->setPen(QPen(c, Theme::WireWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path());

    // Junction dots: where wires fanning out from_ the same output share a
    // vertical trunk, mark the branch points so joins read differently
    // from_ plain crossings.
    const QPointF a = from_->scenePos(), b = to_->scenePos();

    if (from_->wires().size() < 2 || b.x() < a.x() + 20)
        return;
    const double midX = snap((a.x() + b.x()) / 2);

    double yMin = a.y(), yMax = a.y();
    for (QtWire *w : from_->wires()) {
        const QPointF wb = w->to_->scenePos();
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
