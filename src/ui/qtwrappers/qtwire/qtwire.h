/****************************************************************************
 *
 * @file qtwire.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtWire class of the GUI.
 * A wire always runs from an output pin to an input pin and is drawn with
 * orthogonal (Manhattan) routing. Its colour follows the signal. The wire
 * is a QGraphicsPathItem that attaches to both pins and is deleted when the
 * pins are cleaned up.
 *
 ****************************************************************************/
#pragma once
#include "ui/qtwrappers/qtpin/qtpin.h"

/*****************************************************************************
 * @brief QtWire Class. A draggable wire between two pins.
 * @details
 * Subclasses QGraphicsPathItem and connects itself to both pins' wire lists
 * so the pins know about the wire. The route is orthogonal Manhattan
 * routing, and the paint colours the wire by the state of the source pin.
 *****************************************************************************/
class QtWire : public QGraphicsPathItem
{
public:
    // Must be spelled "Type": qgraphicsitem_cast reads T::Type.
    enum { Type = UserType + 3 }; // NOLINT(readability-identifier-naming)

    /*************************************************************************
     * @brief QtWire constructor, wires the wire to both pins
     * @param[in] from Output pin the wire starts from
     * @param[in] to Input pin the wire ends at
     * @details
     * Sets the wire's route, attaches it to both pins, and updates its path.
     *************************************************************************/
    QtWire(QtPin* from, QtPin* to);
    /*************************************************************************
     * @brief QtWire destructor, detaches the wire from both pins
     * @details
     * Removes the wire from both pins so the pins are left unconnected.
     *************************************************************************/
    ~QtWire() override;

    [[nodiscard]] int type() const override { return Type; }

    /*************************************************************************
     * @brief The pin the wire starts from
     * @return The from pin
     *************************************************************************/
    [[nodiscard]] QtPin* from() const { return from_; }
    /*************************************************************************
     * @brief The pin the wire ends at
     * @return The to pin
     *************************************************************************/
    [[nodiscard]] QtPin* to() const { return to_; }

    /*************************************************************************
     * @brief Updates the wire's path from its pins' positions
     *************************************************************************/
    void updatePath();
    /*************************************************************************
     * @brief The wire's shape (the routed path, thickened for the selection)
     * @return The wire's shape
     *************************************************************************/
    [[nodiscard]] QPainterPath shape() const override;
    /*************************************************************************
     * @brief QtWire paint draws the wire with the source pin's state
     * @param[in] p Painter
     * @param[in] opt QStyleOptionGraphicsItem
     * @param[in] parent QWidget
     *************************************************************************/
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;

    // Orthogonal route from an output point a to an input point b.
    /*************************************************************************
     * @brief Orthogonal route from an output point a to an input point b
     * @param[in] a Point a
     * @param[in] b Point b
     * @return The routed path
     *************************************************************************/
    static QPainterPath route(const QPointF& a, const QPointF& b);

    /*************************************************************************
     * @brief Marks the wire as selected by another collaborator
     * @param[in] color Their color, or an invalid QColor to unlock
     *************************************************************************/
    void setRemoteLock(const QColor& color);
private:
    QColor lock_color_;
    QtPin* from_;
    QtPin* to_;
};
