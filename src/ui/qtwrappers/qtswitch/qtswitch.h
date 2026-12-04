/****************************************************************************
 *
 * @file qtswitch.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtSwitch class of the GUI.
 * A Qt component that renders an input switch, clickable to toggle its
 * state onto the driven net.
 *
 ****************************************************************************/
#pragma once
#include "ui/qtwrappers/qtpin/qtpin.h"

/*****************************************************************************
 * @brief QtSwitch Class. A Qt component that renders an input switch.
 * @details
 * Subclasses QtComponent with the SWITCH kind, so it is a component in the
 * simulation and a draggable Qt item. The paint() draws the switch body and
 * label; click handling toggles the switch's state.
 *****************************************************************************/
class QtSwitch : public QtComponent
{
public:
    /*************************************************************************
     * @brief QtSwitch constructor, initializes the component with the label
     * @param[in] label Label for the switch
     *************************************************************************/
    explicit QtSwitch(const std::string& label);

    /*************************************************************************
     * @brief QtSwitch paint, draws the switch body, label, and indicator
     * @param[in] p Painter
     * @param[in] opt QStyleOptionGraphicsItem
     * @param[in] parent QWidget
     *************************************************************************/
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;

    [[nodiscard]] QRectF boundingRect() const override
    {
        return {-8, -22, 76, 70};
    }
protected:
    /*************************************************************************
     * @brief QtSwitch mouse press, records the press position
     * @param[in] e The mouse press event
     *************************************************************************/
    void mousePressEvent(QGraphicsSceneMouseEvent* e) override;

    /*************************************************************************
     * @brief QtSwitch mouse release, toggles the switch if it was a click
     * @param[in] e The mouse release event
     *************************************************************************/
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* e) override;
private:
    static QRectF bodyRect() { return {0, 0, 40, 40}; }
    QPointF press_pos_;
};
