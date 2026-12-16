/****************************************************************************
 *
 * @file qtwire.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtWire class implementation of the GUI.
 * Creates the wire attached to both pins, routes it with Manhattan routing,
 * and paints it coloured by the source pin's state, plus junction dots for
 * multiple wires sharing a trunk.
 *
 ****************************************************************************/
#include "ui/qtwrappers/qtwire/qtwire.h"

/*****************************************************************************
 * @brief QtWire constructor, wires the wire to both pins
 * @param[in] from Output pin the wire starts from
 * @param[in] to Input pin the wire ends at
 * @details
 * Sets the wire's transparent transparent pen, attaches it to both pins,
 * and updates its path.
 *****************************************************************************/
// from/to are semantic pin roles
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QtWire::QtWire(QtPin* from, QtPin* to)
    : from_(from), to_(to)
{
    setFlag(ItemIsSelectable);
    setZValue(-1); // so its drawn behind pins/components
    // Transparent wide pen only so boundingRect() covers the selection halo.
    setPen(QPen(Qt::transparent, 9));
    from_->addWire(this);
    to_->addWire(this);
    updatePath();
}

/*****************************************************************************
 * @brief QtWire destructor, detaches the wire from both pins
 * @details
 * Removes the wire from both pins so the pins are left unconnected.
 *****************************************************************************/
QtWire::~QtWire()
{
    from_->removeWire(this);
    to_->removeWire(this);
}

static double snap(double v)
{
    return std::round(v / Theme::GRID_SIZE) * Theme::GRID_SIZE;
}

/*****************************************************************************
 * @brief QtWire route routes the wire between two points with Manhattan routing
 * @param[in] a Point a
 * @param[in] b Point b
 * @return The routed path
 *****************************************************************************/
QPainterPath QtWire::route(const QPointF& a, const QPointF& b)
{
    QPainterPath path(a);
    const double stub = 20;

    if (b.x() >= a.x() + stub)
    {
        // Normal left-to-right: out, across at the midpoint, in.
        const double mid_x = snap((a.x() + b.x()) / 2);
        path.lineTo(mid_x, a.y());
        path.lineTo(mid_x, b.y());
    }
    else
    {
        // Target is behind the source: loop around.
        const double mid_y = snap((a.y() + b.y()) / 2);
        path.lineTo(a.x() + stub, a.y());
        path.lineTo(a.x() + stub, mid_y);
        path.lineTo(b.x() - stub, mid_y);
        path.lineTo(b.x() - stub, b.y());
    }
    path.lineTo(b);
    return path;
}

/*****************************************************************************
 * @brief QtWire updatePath updates the wire's path from its pins' positions
 *****************************************************************************/
void QtWire::updatePath()
{
    setPath(route(from_->scenePos(), to_->scenePos()));
    for (QtWire* sibling : from_->wires()) // junction dots may have moved
        sibling->update();
}

void QtWire::setRemoteLock(const QColor& color)
{
    if (color == lock_color_)
        return;
    lock_color_ = color;
    if (color.isValid())
        setSelected(false);
    setFlag(ItemIsSelectable, !color.isValid());
    update();
}

/*****************************************************************************
 * @brief QtWire shape returns the wire's shape (routed path, thickened)
 * @return The wire's shape
 *****************************************************************************/
QPainterPath QtWire::shape() const
{
    QPainterPathStroker s;
    s.setWidth(10);
    return s.createStroke(path());
}

/*****************************************************************************
 * @brief QtWire paint draws the wire with the source pin's state
 * @param[in] p Painter
 * @param[in] opt QStyleOptionGraphicsItem
 * @param[in] parent QWidget
 * @details
 * Draws the selected wire's halo, then the wire body coloured by the source
 * pin's state. Also draws junction dots for multiple wires sharing a trunk.
 *****************************************************************************/
void QtWire::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    p->setBrush(Qt::NoBrush);

    if (isSelected())
    {
        QColor halo = Theme::ACCENT;
        halo.setAlpha(120);
        p->setPen(QPen(halo, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path());
    }
    else if (lock_color_.isValid())
    {
        QColor halo = lock_color_;
        halo.setAlpha(150);
        p->setPen(QPen(halo, 7, Qt::DashLine, Qt::FlatCap, Qt::RoundJoin));
        p->drawPath(path());
    }

    const QColor c = Theme::stateColor(from_->state());

    p->setPen(
        QPen(c, Theme::WIRE_WIDTH, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path());

    // Junction dots: where wires fanning out from_ the same output share a
    // vertical trunk, mark the branch points so joins read differently
    // from_ plain crossings.
    const QPointF a = from_->scenePos(), b = to_->scenePos();

    if (from_->wires().size() < 2 || b.x() < a.x() + 20)
        return;
    const double mid_x = snap((a.x() + b.x()) / 2);

    double y_min = a.y(), y_max = a.y();
    for (QtWire* w : from_->wires())
    {
        const QPointF wb = w->to_->scenePos();
        if (wb.x() < a.x() + 20 ||
            !qFuzzyCompare(snap((a.x() + wb.x()) / 2) + 1, mid_x + 1))
            continue;
        y_min = qMin(y_min, wb.y());
        y_max = qMax(y_max, wb.y());
    }

    p->setPen(Qt::NoPen);
    p->setBrush(c);

    if (b.y() > y_min && b.y() < y_max)
        p->drawEllipse(QPointF(mid_x, b.y()), 4, 4);
    if (a.y() > y_min && a.y() < y_max)
        p->drawEllipse(QPointF(mid_x, a.y()), 4, 4);
}
