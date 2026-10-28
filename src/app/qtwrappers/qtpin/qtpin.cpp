// File: qtpin.cpp
#include "qtpin.h"


QtPin::QtPin(Direction dir, QtComponent *owner, const QPointF &pos, int index)
    : dir_(dir), owner_(owner), index_(index)
{
    // Child of the component: moves with it, is drawn/hit-tested in its
    // coordinates, and is deleted by Qt along with it.
    setParentItem(owner);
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
    const QColor c = Theme::stateColor(state_);

    if (hover_ || highlight_) {
        p->setPen(QPen(Theme::Accent, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(QPointF(0, 0), 6.5, 6.5);
    }

    const bool filled = dir_ == Output || !wires_.isEmpty();
    p->setPen(QPen(c, 1.5));
    p->setBrush(filled ? c : Theme::Background);
    p->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

Net *QtPin::net() const
{
    return owner_->netOf(this);
}

void QtPin::setValue(State v)
{
    if (state_ == v)
        return;
    state_ = v;
    update();
    if (owner_)
        owner_->update(); // leads are drawn by the owner
    // TODO: check if this can be removed or not
    //for (QtWire *w : wires_)
    //    w->update(); // wires take their colour from the source pin
}

void QtPin::addWire(QtWire *w)
{
    if (!wires_.contains(w))
        wires_.append(w);
    update();
    if (dir_ == Input && owner_)
        owner_->inputWiresChanged(this);   // wire added -> read its net
}

void QtPin::removeWire(QtWire *w)
{
    wires_.removeAll(w);
    update();
    if (dir_ == Input && owner_)
        owner_->inputWiresChanged(this);   // wire removed -> back to floating
}

bool QtPin::canConnectTo(const QtPin *other) const
{
    return other && other != this
        && other->dir_ != dir_
        && other->owner_ != owner_;
}

void QtPin::setHighlighted(bool on)
{
    if (highlight_ == on)
        return;
    highlight_ = on;
    update();
}

void QtPin::hoverEnterEvent(QGraphicsSceneHoverEvent *) { hover_ = true;  update(); }
void QtPin::hoverLeaveEvent(QGraphicsSceneHoverEvent *) { hover_ = false; update(); }


