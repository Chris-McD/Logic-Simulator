/****************************************************************************
 *
 * @file qtled.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtLed class implementation of the GUI.
 * Renders the LED output: draws the input lead and the LED body coloured by
 * the input net's state, plus a label, and the LED text.
 *
 ****************************************************************************/
#include "ui/qtwrappers/qtled/qtled.h"
#include <utility>

/*****************************************************************************
 * @brief QtLed constructor, initializes the component with the label
 * @param[in] label Label for the LED
 *****************************************************************************/
QtLed::QtLed(const std::string& label)
    : QtComponent(BasicComponents::LED, label)
{
    setToolTip(QStringLiteral("LED"));
}

/*****************************************************************************
 * @brief QtLed paint, draws the LED with its input state
 * @param[in] p Painter
 * @param[in] opt QStyleOptionGraphicsItem
 * @param[in] parent QWidget
 *****************************************************************************/
void QtLed::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QPointF center(40, 20);
    const double r = 18;

    drawSelection(p, QRectF(-4, -20, 68, 64));
    // Label band above the LED, sized by the label font metrics.
    drawLabel(p, labelRect(QPointF(40, -12)));
    drawLead(p, in_pins_[0]->pos(), QPointF(center.x() - r, 20), get_state());

    if (false)
    { // soft glow
        QRadialGradient glow(center, r + 10);
        QColor g = Theme::ON;
        g.setAlpha(110);
        glow.setColorAt(0.55, g);
        g.setAlpha(0);
        glow.setColorAt(1.0, g);
        p->setPen(Qt::NoPen);
        p->setBrush(glow);
        p->drawEllipse(center, r + 10, r + 10);
    }

    // draw led
    p->setPen(Theme::stateColor(get_state()));
    p->drawEllipse(center, r, r);

    // draw text
    QFont f = p->font();
    f.setPointSizeF(12);
    f.setBold(true);
    p->setFont(f);
    p->setPen(Theme::TEXT);
    p->drawText(QRectF(center.x() - r, center.y() - r, 2 * r, 2 * r),
                Qt::AlignCenter, Theme::stateText(get_state()));
}
