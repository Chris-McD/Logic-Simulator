// File: qtswitch.cpp
#include "qtswitch.h"


QtSwitch::QtSwitch(std::string label)
    : QtComponent(BasicComponents::SWITCH, label)
{
    setToolTip(QStringLiteral("Input — click to toggle"));
    setCursor(Qt::PointingHandCursor);
}

void QtSwitch::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    QRectF r = bodyRect();
    r = r.translated(10, 0);
    QColor fillColor = get_state() == State::ON ? Theme::On : Theme::Background;
    QColor indicatorColor = Theme::stateColor(get_state());

    drawSelection(p, QRectF(-4, -20, 72, 64));
    drawLabel(p, QRectF(r.left(), -20, r.width(), 16));
    drawLead(p, QPointF(r.right(), 20), out_pins_[0]->pos(), get_state());
    //drawLead(p, QPointF(r.left(), 20), in_pins_[0]->pos(), get_state());

    // Square body
    p->setPen(QPen(indicatorColor, Theme::BodyPen));
    p->setBrush(Theme::Body);
    p->drawRoundedRect(r, 5, 5);

    // Inner indicator
    const QRectF inner = r.adjusted(7, 7, -7, -7);
    p->setPen(Qt::NoPen);
    p->setBrush(fillColor);
    p->drawRoundedRect(inner, 3, 3);

    // Text
    QFont f = p->font();
    f.setPointSizeF(12);
    f.setBold(true);
    p->setFont(f);
    p->setPen(Theme::Text);
    p->drawText(inner, Qt::AlignCenter, Theme::stateText(get_state()));
}

void QtSwitch::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    pressPos_ = scenePos();
    QtComponent::mousePressEvent(e);
}

void QtSwitch::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
    QtComponent::mouseReleaseEvent(e);
    // A click (not a drag) on the body toggles the switch.
    if (e->button() == Qt::LeftButton && scenePos() == pressPos_
        && bodyRect().contains(e->pos()))
    {
        // set() (not set_state) so the new value is driven onto the net
        set(get_state() == State::ON ? State::OFF : State::ON);
        requestSimulate();
    }
}
