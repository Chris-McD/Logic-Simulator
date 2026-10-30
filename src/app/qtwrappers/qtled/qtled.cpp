// File: qtled.cpp
#include "qtled.h"


QtLed::QtLed(std::string label)
    : QtComponent(BasicComponents::LED, label)
{
    setToolTip(QStringLiteral("Output"));
}

void QtLed::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QPointF center(40, 20);
    const double r = 18;

    drawSelection(p, QRectF(-4, -20, 68, 64));
    drawLabel(p, QRectF(center.x() - 30, -20, 60, 16));
    drawLead(p, in_pins_[0]->pos(), QPointF(center.x() - r, 20), get_state());

    if (false) {                        // soft glow
        QRadialGradient glow(center, r + 10);
        QColor g = Theme::On;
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
    p->setPen(Theme::Text);
    p->drawText(QRectF(center.x() - r, center.y() - r, 2 * r, 2 * r), Qt::AlignCenter,
                Theme::stateText(get_state()));
}
