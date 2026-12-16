/****************************************************************************
 *
 * @file qtport.cpp
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Defines the QtPort class implementation of the GUI.
 * Builds the port's single pin and its net, refuses selection so no
 * deletion path can reach the port, and paints the body-to-pin lead, the
 * port body, its direction mark and its label.
 *
 ****************************************************************************/
#include "ui/qtwrappers/qtport/qtport.h"
#include <QPainter>
#include <utility>
#include "ui/theme.h"

namespace
{
// Body radius of the port circle.
constexpr double BODY_RADIUS = 12.0;
// Vertical offset of the label band above the body.
constexpr double LABEL_OFFSET = 26.0;
// Horizontal offset of the wiring pin from the body centre, on the side
// the wires run: RIGHT for an input port, LEFT for an output port. A lead
// (drawLead, as on the basic components) connects the body edge to the pin.
constexpr double PIN_OFFSET = 20.0;
} // namespace

/*****************************************************************************
 * @brief QtPort constructor, builds the port pin and its net
 * @param[in] dir Direction of the port
 * @param[in] label Name drawn above the port
 *****************************************************************************/
QtPort::QtPort(QtPin::Direction dir, const std::string& label)
    : QtComponent(BasicComponents::QTCIRCUIT, dir == QtPin::INPUT ? 1 : 0,
                  label),
      direction_(dir)
{
    // The level definition fixes the port count: a port is never
    // selectable, so select-all, rubber-bands and deleteSelected() can
    // never reach it. Dragging still works.
    setFlags(ItemIsMovable | ItemSendsGeometryChanges);

    if (dir == QtPin::INPUT)
    {
        // The base constructor built one output net (and registered this
        // port as its driver); one pin sits on it, offset right of the
        // body towards the level's interior.
        addOutput({PIN_OFFSET, 0});
    }
    else
    {
        // An output port owns a sink net for its unwired pin; wiring the
        // pin repoints it at the driver's net (QtComponent::
        // inputWiresChanged). The port never reads it, so it is not
        // registered as a load. The pin sits left of the body, towards
        // the level's interior.
        in_net_ = std::make_unique<Net>(label + ".sink");
        p_inputs_.push_back(in_net_.get());
        addInput({-PIN_OFFSET, 0});
    }
}

/*****************************************************************************
 * @brief QtPort minInputs, the fixed input-pin count by direction
 * @return 0 for an input port, 1 for an output port
 *****************************************************************************/
int QtPort::minInputs() const
{
    return direction_ == QtPin::INPUT ? 0 : 1;
}

/*****************************************************************************
 * @brief QtPort maxInputs, the same fixed count as minInputs()
 * @return 0 for an input port, 1 for an output port
 *****************************************************************************/
int QtPort::maxInputs() const
{
    return minInputs();
}

/*****************************************************************************
 * @brief QtPort paint, draws the body-to-pin lead, the port circle, its
 *        direction mark and label
 * @param[in] p Painter
 * @param[in] option QStyleOptionGraphicsItem
 * @param[in] widget QWidget
 *****************************************************************************/
void QtPort::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);

    // Label band above the body, sized by the label font metrics.
    drawLabel(p, labelRect(QPointF(0, -LABEL_OFFSET)));

    // Lead from the body edge to the pin, like the basic components'
    // (qtled.cpp / qtswitch.cpp). Drawn before the body so the circle caps
    // its inner end.
    const QtPin* pin = pins().first();
    const double side = direction_ == QtPin::INPUT ? 1.0 : -1.0;
    drawLead(p, QPointF(side * BODY_RADIUS, 0), pin->pos(), pin->state());

    QPen outline(Theme::OUTLINE, Theme::BODY_PEN);
    p->setPen(outline);
    p->setBrush(Theme::stateColor(pins().first()->state()));
    p->drawEllipse(QPointF(0, 0), BODY_RADIUS, BODY_RADIUS);

    QFont f = p->font();
    f.setPointSizeF(8);
    f.setBold(true);
    p->setFont(f);
    p->setPen(Theme::TEXT);
    p->drawText(
        QRectF(-BODY_RADIUS, -BODY_RADIUS, 2 * BODY_RADIUS, 2 * BODY_RADIUS),
        Qt::AlignCenter,
        direction_ == QtPin::INPUT ? QStringLiteral("IN")
                                   : QStringLiteral("OUT"));
}

/*****************************************************************************
 * @brief QtPort boundingRect, body circle, label band and the offset pin
 *****************************************************************************/
QRectF QtPort::boundingRect() const
{
    QRectF r = labelRect(QPointF(0, -LABEL_OFFSET))
                   .united(QRectF(-BODY_RADIUS - 2, -BODY_RADIUS - 2,
                                  2 * BODY_RADIUS + 4, 2 * BODY_RADIUS + 4));
    // The wiring pin is a child item offset from the body; its rect must
    // stay covered so it is never clipped.
    for (QtPin* pin : pins())
        r = r.united(pin->boundingRect().translated(pin->pos()));
    return r;
}

/*****************************************************************************
 * @brief QtPort queueAll, deliberately passive
 * @param[in] s Scheduler (unused)
 * @details
 * Never queues the port for evaluation and never marks its nets dirty:
 * an undriven input port's net keeps its initial U so the level's gates
 * settle around it.
 *****************************************************************************/
void QtPort::queueAll(Scheduler*) {}

/*****************************************************************************
 * @brief QtPort evaluate, deliberately passive
 * @details
 * The port drives nothing by itself; only set() puts a value onto an
 * input port's net.
 *****************************************************************************/
void QtPort::evaluate() {}