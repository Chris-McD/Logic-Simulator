/****************************************************************************
 *
 * @file qtpin.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtPin class implementation of the GUI.
 * Creates the pin as a child of its owning component, draws the pin with its
 * state, and handles wire attach/detach and hover/highlight updates.
 *
 ****************************************************************************/
#include "ui/qtwrappers/qtpin/qtpin.h"
#include "ui/qtwrappers/qtwire/qtwire.h"

/*****************************************************************************
 * @brief QtPin constructor, creates the pin as a child of the owner
 * @param[in] dir Direction (input or output) of the pin
 * @param[in] owner Owning component
 * @param[in] pos Position of the pin
 * @param[in] index Position in the owner's in/out pin list
 * @details
 * Sets the pin as a child of the owning component so it moves with it and is
 * deleted along with it, then positions it and accepts hover events.
 *****************************************************************************/
QtPin::QtPin(Direction dir, QtComponent* owner, const QPointF& pos, int index)
    : dir_(dir), owner_(owner), index_(index)
{
    // Child of the component: moves with it, is drawn/hit-tested in its
    // coordinates, and is deleted by Qt along with it.
    setParentItem(owner);
    setPos(pos);
    setAcceptHoverEvents(true);
    setZValue(1);
    setCursor(Qt::CrossCursor);
    setToolTip(dir == INPUT ? QStringLiteral("Input pin")
                            : QStringLiteral("Output pin"));
}

/*****************************************************************************
 * @brief QtPin setLabel sets the label drawn next to the pin
 * @param[in] label The new label; empty hides it
 * @details
 * The owner paints the label, so it repaints. The owner's bounding rect
 * encloses the labels, so callers changing a live pin's label must
 * prepare the owner's geometry change first.
 *****************************************************************************/
void QtPin::setLabel(const QString& label)
{
    if (label_ == label)
        return;
    label_ = label;
    if (owner_)
        owner_->update();
}


/*****************************************************************************
 * @brief QtPin shape returns the pin shape (a filled ellipse)
 *****************************************************************************/
QPainterPath QtPin::shape() const
{
    QPainterPath path;
    path.addEllipse(QPointF(0, 0), 7, 7);
    return path;
}

/*****************************************************************************
 * @brief QtPin paint draws the pin with its state
 * @param[in] p Painter
 * @param[in] opt QStyleOptionGraphicsItem
 * @param[in] parent QWidget
 * @details
 * Draws the pin highlight (if hovering or highlighted) and the pin body
 * coloured by its state; output pins and pins with wires are filled.
 *****************************************************************************/
void QtPin::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QColor c = Theme::stateColor(state_);

    if (hover_ || highlight_)
    {
        p->setPen(QPen(Theme::ACCENT, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(QPointF(0, 0), 6.5, 6.5);
    }

    const bool filled = dir_ == OUTPUT || !wires_.isEmpty();
    p->setPen(QPen(c, 1.5));
    p->setBrush(filled ? c : Theme::BACKGROUND);
    p->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

/*****************************************************************************
 * @brief QtPin net returns the simulator net this pin reads or drives
 * @return The net this pin reads or drives
 * @details
 * Output pins return the net they drive; input pins return the net they
 * read (or the owning component's floating net while unwired).
 *****************************************************************************/
Net* QtPin::net() const
{
    return owner_->netOf(this);
}

/*****************************************************************************
 * @brief QtPin setValue sets the pin's displayed value
 * @param[in] v The new value to set
 * @details
 * Updates the pin's displayed state and repaints the owner so the pin's
 * colour updates.
 *****************************************************************************/
void QtPin::setValue(State v)
{
    if (state_ == v)
        return;
    state_ = v;
    update();
    if (owner_)
        owner_->update(); // leads are drawn by the owner
}

/*****************************************************************************
 * @brief QtPin addWire adds a wire to this pin
 * @param[in] w The wire to add
 * @details
 * Appends the wire if not already present, updates the pin, and for an input
 * pin re-points the component to the wire's net.
 *****************************************************************************/
void QtPin::addWire(QtWire* w)
{
    if (!wires_.contains(w))
        wires_.append(w);
    update();
    if (dir_ == INPUT && owner_)
        owner_->inputWiresChanged(this); // wire added -> read its net
}

/*****************************************************************************
 * @brief QtPin removeWire removes a wire from this pin
 * @param[in] w The wire to remove
 * @details
 * Removes the wire and, for an input pin, re-points the component back to
 * the floating net.
 *****************************************************************************/
void QtPin::removeWire(QtWire* w)
{
    wires_.removeAll(w);
    update();
    if (dir_ == INPUT && owner_)
        owner_->inputWiresChanged(this); // wire removed -> back to floating
}

/*****************************************************************************
 * @brief QtPin refreshWires re-routes every wire attached to this pin
 *****************************************************************************/
void QtPin::refreshWires()
{
    for (QtWire* w : wires_)
        w->updatePath();
}

/*****************************************************************************
 * @brief QtPin canConnectTo checks whether this pin can connect to another pin
 * @param[in] other The other pin
 * @return true if the two pins can be wired together
 * @details
 * Two pins can be wired only if they are different, have opposite directions,
 * and belong to different components.
 *****************************************************************************/
bool QtPin::canConnectTo(const QtPin* other) const
{
    return other && other != this && other->dir_ != dir_ &&
           other->owner_ != owner_;
}

/*****************************************************************************
 * @brief QtPin setHighlighted sets the pin as highlighted
 * @param[in] on True to highlight, false to clear
 *****************************************************************************/
void QtPin::setHighlighted(bool on)
{
    if (highlight_ == on)
        return;
    highlight_ = on;
    update();
}

/*****************************************************************************
 * @brief QtPin hoverEnterEvent marks the pin as hovered
 *****************************************************************************/
void QtPin::hoverEnterEvent(QGraphicsSceneHoverEvent*)
{
    hover_ = true;
    update();
}
/*****************************************************************************
 * @brief QtPin hoverLeaveEvent clears the hover state
 *****************************************************************************/
void QtPin::hoverLeaveEvent(QGraphicsSceneHoverEvent*)
{
    hover_ = false;
    update();
}
