/****************************************************************************
 *
 * @file qtgate.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtGate class implementation of the GUI.
 * Currently empty: the QtGate wrapper is only declared and not implemented,
 * so there is no implementation to add.
 *
 ****************************************************************************/
// File: qtgate.cpp
#include "qtgate.h"
#include "../qtpin/qtpin.h"

QtGate::QtGate(BasicComponents kind, std::string label)
    : QtComponent(kind, label)
{
    // ensure kind is a gate
    Q_ASSERT(kind > BasicComponents::SWITCH);

    switch(kind)
    {
        case BasicComponents::NOT:
        case BasicComponents::BUFFER:
            addInput({0, 20});
            break;
        case BasicComponents::CONTROLLED_BUFFER:
        case BasicComponents::AND:
        case BasicComponents::NAND:
        case BasicComponents::OR:
        case BasicComponents::XOR:
        case BasicComponents::NOR:
        case BasicComponents::XNOR:
        case BasicComponents::CONTROLLED_INVERTER:
            addInput({0, 10});
            addInput({0, 30});
            break;
        case BasicComponents::EVEN_PARITY:
        case BasicComponents::ODD_PARITY:
            //TODO: parity gates
            break;
        default:
            throw std::runtime_error("QtGate created with kind that is not a gate!");
    }

    addOutput({80, 20});
}

void QtGate::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);

    drawSelection(p, QRectF(-4, -6, 88, 52));

    for (QtPin *in : in_pins_)
    drawLead(p, in->pos(), QPointF(inputLeadEnd(), in->pos().y()), in->state());

    QtPin *out = out_pins_.first();
    drawLead(p, QPointF(outputLeadStart(), 20), out->pos(), out->state());

    QPen body(Theme::Outline, Theme::BodyPen);
    body.setJoinStyle(Qt::RoundJoin);
    p->setPen(body);
    p->setBrush(Theme::stateColor(get_state()));
    p->drawPath(bodyPath());

    if (kind() == BasicComponents::XOR) { // extra input curve
        QPainterPath extra;
        extra.moveTo(13, 0);
        extra.quadTo(25, 20, 13, 40);
        p->setBrush(Qt::NoBrush);
        p->drawPath(extra);
    }
    p->setBrush(Theme::Body);
    switch(kind())
    {
        case BasicComponents::NAND:
            p->drawEllipse(QPointF(65, 20), 4, 4);
            break;
        case BasicComponents::NOR:
            p->drawEllipse(QPointF(68, 20), 4, 4);
            break;
        case BasicComponents::NOT:
            p->drawEllipse(QPointF(59, 20), 4, 4);
            break;
        default:
            break;
    }
    // TODO draw rest of gates
}


QPainterPath QtGate::bodyPath() const
{
    QPainterPath path;
    // TOOD: other kinds

    switch (kind()) {
        case BasicComponents::NOT:
            path.moveTo(15, 0);
            path.lineTo(55, 20);
            path.lineTo(15, 40);
            path.closeSubpath();
            break;
        case BasicComponents::NAND:
        case BasicComponents::AND:
            path.moveTo(15, 0);
            path.lineTo(40, 0);
            path.arcTo(QRectF(20, 0, 40, 40), 90, -180);
            path.lineTo(15, 40);
            path.closeSubpath();
            break;
        case BasicComponents::NOR:
        case BasicComponents::OR:
            path.moveTo(15, 0);
            path.quadTo(45, 0, 65, 20);
            path.quadTo(45, 40, 15, 40);
            path.quadTo(27, 20, 15, 0);
            break;
        case BasicComponents::XOR:
            path.moveTo(20, 0);
            path.quadTo(47, 0, 65, 20);
            path.quadTo(47, 40, 20, 40);
            path.quadTo(32, 20, 20, 0);
            break;
        default:   // TODO: other kinds
            break;
    }
    return path;
}

// Where input leads meet the curved back of the gate (at y = 10 / 30)
double QtGate::inputLeadEnd() const
{
    switch (kind()) {
        case BasicComponents::NOR:  return 19.5;
        case BasicComponents::OR:  return 19.5;
        case BasicComponents::XOR: return 17.5;
        default:  return 15.0;
    }
}

double QtGate::outputLeadStart() const
{
    switch (kind()) {
        case BasicComponents::NAND: return 63.0;
        case BasicComponents::NOT: return 63.0;   // after the inversion bubble
        case BasicComponents::AND: return 60.0;
        default:  return 65.0;
    }
}

QRectF QtGate::boundingRect() const
{
    return {-8, -8, 96, 56};
    // TODO: Add bounding boxes for each kind
    switch(kind())
    {
        default:
        case BasicComponents::LED:
        case BasicComponents::SWITCH:
            return {-8, -22, 76, 70};
    }
}
