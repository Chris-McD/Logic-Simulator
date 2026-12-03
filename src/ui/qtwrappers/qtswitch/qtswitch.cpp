/****************************************************************************
 *
 * @file qtswitch.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtSwitch class implementation of the GUI.
 * Renders the input switch body and label, and handles click-to-toggle
 * handling that drives the new state onto the net and refreshes the scene.
 *
 ****************************************************************************/
// File: qtswitch.cpp
#include "qtswitch.h"

#include <utility>
#include "../../circuitscene/circuitscene.h"

/*****************************************************************************
 * @brief QtSwitch constructor, initializes the component with the label
 * @param[in] label Label for the switch
 *****************************************************************************/
QtSwitch::QtSwitch(std::string label)
    : QtComponent(BasicComponents::SWITCH, std::move(label))
{
    setToolTip(QStringLiteral("Switch — click to toggle"));
    setCursor(Qt::PointingHandCursor);
}

/*****************************************************************************
 * @brief QtSwitch paint, draws the switch body, label, and indicator
 * @param[in] p Painter
 * @param[in] opt QStyleOptionGraphicsItem
 * @param[in] parent QWidget
 *****************************************************************************/
void QtSwitch::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    QRectF r = bodyRect();
    r = r.translated(10, 0);
    QColor fillColor = get_state() == State::ON ? Theme::On : Theme::Background;
    QColor indicatorColor = Theme::stateColor(get_state());

    drawSelection(p, QRectF(-4, -20, 72, 64));
    drawLabel(p, QRectF(r.left(), -20, r.width(), 16));
    drawLead(p, QPointF(r.right(), 20), out_pins_[0]->pos(), get_state());
    // drawLead(p, QPointF(r.left(), 20), in_pins_[0]->pos(), get_state());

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
    drawUprightText(p, inner,Qt::AlignCenter, Theme::stateText(get_state()));
}

/*****************************************************************************
 * @brief QtSwitch mouse press, records the press position
 * @param[in] e The mouse press event
 *****************************************************************************/
void QtSwitch::mousePressEvent(QGraphicsSceneMouseEvent* e)
{
    press_pos_ = scenePos();
    QtComponent::mousePressEvent(e);
}

/*****************************************************************************
 * @brief QtSwitch mouse release, toggles the switch if it was a click
 * @param[in] e The mouse release event
 * @details
 * A click (not a drag) on the body toggles the switch. set() (not
 * set_state) is called so the new value is driven onto the net.
 *****************************************************************************/
void QtSwitch::mouseReleaseEvent(QGraphicsSceneMouseEvent* e)
{
    QtComponent::mouseReleaseEvent(e);
    // A click (not a drag) on the body toggles the switch.
    if (e->button() == Qt::LeftButton && scenePos() == press_pos_ &&
        bodyRect().translated(10, 0).contains(e->pos()))
    {
        if (auto* cs = qobject_cast<CircuitScene*>(scene()))
            cs->toggleSwitch(this);
    }
}
