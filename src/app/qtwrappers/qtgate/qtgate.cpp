/****************************************************************************
 *
 * @file qtgate.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtGate class implementation of the GUI.
 * Draws a gate with any number of inputs, its negated-input bubbles, and
 * a bounding box that grows with the inputs.
 *
 ****************************************************************************/
// File: qtgate.cpp
#include "qtgate.h"
#include "../qtpin/qtpin.h"

QtGate::QtGate(BasicComponents kind, std::string label)
    : QtComponent(kind, label)
{
    setToolTip(QStringLiteral("Gate"));

    // ensure kind is a gate
    Q_ASSERT(kind > BasicComponents::SWITCH);
}


void QtGate::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);

    drawSelection(p, boundingRect().adjusted(4, 2, -4, -2));

        // Input leads. A negated input stops short to leave room for its bubble.
    for (int i = 0; i < in_pins_.size(); ++i)
    {
        QtPin *in = in_pins_[i];
        const double y = in->pos().y();
        const double end = inputLeadEnd(y) - (isInputNegated(i) ? 8.0 : 0.0);
        drawLead(p, in->pos(), QPointF(end, y), in->state());
    }

    QtPin *out = out_pins_.first();
    drawLead(p, QPointF(outputLeadStart(), 20), out->pos(), out->state());

    QPen body(Theme::Outline, Theme::BodyPen);
    body.setJoinStyle(Qt::RoundJoin);
    body.setCapStyle(Qt::RoundCap);
    p->setPen(body);
    p->setBrush(Theme::stateColor(get_state()));
    p->drawPath(bodyPath());

    // More than two inputs: extend the back of the gate so the outer leads
    // have something to meet.
    const double top = inputTop(), bottom = inputBottom();
    if (top < 0)
        p->drawLine(QPointF(backX(), top), QPointF(backX(), 0));
    if (bottom > 40)
        p->drawLine(QPointF(backX(), 40), QPointF(backX(), bottom));

    
    if (kind() == BasicComponents::XOR
        || kind() == BasicComponents::XNOR)
    { // extra input curve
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
        case BasicComponents::XNOR:
            p->drawEllipse(QPointF(68, 20), 4, 4);
            break;
        case BasicComponents::NOT:
            p->drawEllipse(QPointF(59, 20), 4, 4);
            break;
        default:
            break;
    }
    // Parity: a box marked 2k (even) or 2k+1 (odd), as in Logisim.
    if (kind() == BasicComponents::EVEN_PARITY
        || kind() == BasicComponents::ODD_PARITY)
    {
        QFont f = p->font();
        f.setPointSizeF(9);
        f.setBold(true);
        p->setFont(f);
        p->setPen(Theme::Text);
        drawUprightText(p, QRectF(15, 0, 50, 40), Qt::AlignCenter,
                        kind() == BasicComponents::EVEN_PARITY
                            ? QStringLiteral("2k") : QStringLiteral("2k+1"));
        p->setPen(body);
        p->setBrush(Theme::Body);
    }

    // Negation bubbles on the inputs, touching the back of the gate.
    for (int i = 0; i < in_pins_.size(); ++i)
        if (isInputNegated(i))
        {
            const double y = in_pins_[i]->pos().y();
            p->drawEllipse(QPointF(inputLeadEnd(y) - 4, y), 4, 4);
        }
}


QPainterPath QtGate::bodyPath() const
{
    QPainterPath path;
    // TOOD: other kinds

    switch (kind()) {
        case BasicComponents::NOT:
        case BasicComponents::BUFFER:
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
        case BasicComponents::XNOR:
            path.moveTo(20, 0);
            path.quadTo(47, 0, 65, 20);
            path.quadTo(47, 40, 20, 40);
            path.quadTo(32, 20, 20, 0);
            break;
        case BasicComponents::EVEN_PARITY:
        case BasicComponents::ODD_PARITY:
            // Box spanning the body and every input pin
            path.addRoundedRect(QRectF(15, inputTop(), 50,
                                       inputBottom() - inputTop()), 3, 3);
        default:   // TODO: other kinds
            break;
    }
    return path;
}


// Where an input lead at height y meets the back of the gate. The curved
// backs are quadratics from (x0, 0) through control (x0 + 12, 20) to
// (x0, 40), so x = x0 + 24 t (1 - t) with t = y / 40. Leads above or below
// the body meet the straight extension at x0.
double QtGate::inputLeadEnd(double y) const
{
    const bool curved = kind() == BasicComponents::OR
        || kind() == BasicComponents::NOR
        || kind() == BasicComponents::XOR
        || kind() == BasicComponents::XNOR;
    const double x0 = backX();
    if (!curved || y <= 0 || y >= 40)
        return x0;
    const double t = y / 40.0;
    return x0 + 24.0 * t * (1.0 - t);
}

double QtGate::backX() const
{
    return (kind() == BasicComponents::XOR || kind() == BasicComponents::XNOR)
        ? 13.0 : 15.0;
}

double QtGate::inputTop() const
{
    double top = 0;
    for (QtPin *in : in_pins_)
        top = qMin(top, in->pos().y());
    return top;
}

double QtGate::inputBottom() const
{
    double bottom = 40;
    for (QtPin *in : in_pins_)
        bottom = qMax(bottom, in->pos().y());
    return bottom;
}

double QtGate::outputLeadStart() const
{
    switch (kind()) {
        case BasicComponents::NAND: return 63.0;
        case BasicComponents::NOT: return 63.0;   // after the inversion bubble
        case BasicComponents::BUFFER: return 55.0;
        case BasicComponents::AND: return 60.0;
        default:  return 65.0;
    }
}

QRectF QtGate::boundingRect() const
{
    const double top = inputTop(), bottom = inputBottom();
    return {-8, top - 8, 96, bottom - top + 16};
}
