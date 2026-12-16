/****************************************************************************
 *
 * @file qtpin.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtPin class of the GUI.
 * A Qt graphics item for a pin of a component: input pins read a net and
 * output pins drive a net, and the pin is wired by dragging from it. The
 * pin owns the list of wires attached and reports its direction, owner,
 * index, and the simulator net it reads or drives.
 *
 ****************************************************************************/
#pragma once
#include "ui/qtwrappers/qtcomponent.h"

/*****************************************************************************
 * @brief QtPin Class. A Qt graphics item for a pin of a component.
 * @details
 * A pin is a child of its owning component, so it moves with it and is
 * hit-tested in the component's coordinates. It knows its direction (input
 * or output), owning component, index in the owner's pin list, and the
 * simulator net it reads or drives. Wires attach/detach through addWire/
 * removeWire.
 *****************************************************************************/
class QtPin : public QGraphicsItem
{
public:
    enum Direction { INPUT, OUTPUT };
    // Must be spelled "Type": qgraphicsitem_cast reads T::Type.
    enum { Type = UserType + 1 }; // NOLINT(readability-identifier-naming)

    /*************************************************************************
     * @brief QtPin constructor, creates the pin as a child of the owner
     * @param[in] dir Direction (input or output) of the pin
     * @param[in] owner Owning component
     * @param[in] pos Position of the pin
     * @param[in] index Position in the owner's in/out pin list
     * @details
     * Sets the pin as a child of the owning component so it moves with it
     * and is deleted along with it, then positions it.
     *************************************************************************/
    QtPin(Direction dir, QtComponent* owner, const QPointF& pos, int index);

    [[nodiscard]] int type() const override { return Type; }
    [[nodiscard]] QRectF boundingRect() const override
    {
        return {-8, -8, 16, 16};
    }

    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;

    [[nodiscard]] Direction direction() const { return dir_; }
    [[nodiscard]] QtComponent* owner() const { return owner_; }
    [[nodiscard]] int index() const
    {
        return index_;
    } // position in owner's in/out pin list

    /*************************************************************************
     * @brief The label drawn next to this pin
     * @return The pin's label; empty when the pin is unnamed
     *************************************************************************/
    [[nodiscard]] QString label() const { return label_; }

    /*************************************************************************
     * @brief Sets the label drawn next to this pin
     * @param[in] label The new label; empty hides it
     * @details
     * The owner paints the label, so the owner repaints. Callers that
     * change a live pin's label prepare the owner's geometry change
     * first (QtCircuit::applyPinLabels() does).
     *************************************************************************/
    void setLabel(const QString& label);

    /*************************************************************************
     * @brief The simulator net on this pin
     * @return The net this pin reads or drives
     * @details
     * Output pins return the net they drive; input pins return the net they
     * read (or the component's floating net while unwired).
     *************************************************************************/
    [[nodiscard]] Net* net() const;

    [[nodiscard]] State state() const { return state_; }
    /*************************************************************************
     * @brief Sets the pin's displayed value
     * @param[in] v The new value to set
     * @details
     * Updates the pin's displayed state and repaints the owner so the pin's
     * colour updates.
     *************************************************************************/
    void setValue(State v);

    /*************************************************************************
     * @brief Adds a wire to this pin
     * @param[in] w The wire to add
     * @details
     * Appends the wire if not already present, updates the pin, and for an
     * input pin re-points the component to the wire's net.
     *************************************************************************/
    void addWire(QtWire* w);
    /*************************************************************************
     * @brief Removes a wire from this pin
     * @param[in] w The wire to remove
     * @details
     * Removes the wire and, for an input pin, re-points the component back
     * to the floating net.
     *************************************************************************/
    void removeWire(QtWire* w);
    /*************************************************************************
     * @brief The wires attached to this pin
     * @return List of wires attached to this pin
     *************************************************************************/
    [[nodiscard]] const QList<QtWire*>& wires() const { return wires_; }

    /*************************************************************************
     * @brief Refreshes every wire attached to this pin
     * @details Calls the wires' path-update routine so their routes follow this
     *          pin after it moves. Wires read scenePos(); in-item leads still
     *          use the pin's local pos().
     *************************************************************************/
    void refreshWires();

    /*************************************************************************
     * @brief Checks whether this pin can connect to another pin
     * @param[in] other The other pin
     * @return true if the two pins can be wired together
     * @details
     * Two pins can be wired only if they are different, have opposite
     * directions, and belong to different components.
     *************************************************************************/
    bool canConnectTo(const QtPin* other) const;
    /*************************************************************************
     * @brief Sets the pin as highlighted
     * @param[in] on True to highlight, false to clear
     *************************************************************************/
    void setHighlighted(bool on);
protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent*) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent*) override;
private:
    Direction dir_;
    QtComponent* owner_;
    int index_;
    QString label_; ///< Label drawn next to the pin, empty when unnamed
    QList<QtWire*> wires_;
    State state_ = State::OFF;
    bool hover_ = false;
    bool highlight_ = false;
};
