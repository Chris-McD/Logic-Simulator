/****************************************************************************
 *
 * @file qtled.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtLed class of the GUI.
 * A Qt component that draws an LED output, showing the current state of its
 * input net and turning on/off with the signal.
 *
 ****************************************************************************/
#pragma once
#include "ui/qtwrappers/qtcomponent.h"
#include "ui/qtwrappers/qtpin/qtpin.h"

/*****************************************************************************
 * @brief QtLed Class. A Qt component that renders an LED output.
 * @details
 * Subclasses QtComponent with the LED kind, so it is a component in the
 * simulation and a drawable Qt item. The paint() draws the input lead and
 * the LED body coloured by the input state, plus a label.
 *****************************************************************************/
class QtLed : public QtComponent
{
public:
    /*************************************************************************
     * @brief QtLed constructor, initializes the component with the label
     * @param[in] label Label for the LED
     *************************************************************************/
    explicit QtLed(const std::string& label);

    [[nodiscard]] QRectF boundingRect() const override
    {
        // The hit rect plus the label band above the LED, which grows
        // with the label (the old fixed rect clipped long labels).
        const QRectF label = labelRect(QPointF(40, -12));
        return label.isEmpty() ? hitRect() : hitRect().united(label);
    }

    [[nodiscard]] QPointF rotationCenter() const override
    {
        return hitRect().center();
    }

    /*************************************************************************
     * @brief QtLed paint, draws the LED with its input state
     * @param[in] p Painter
     * @param[in] opt QStyleOptionGraphicsItem
     * @param[in] parent QWidget
     *************************************************************************/
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;
private:
    // Body, selection and label band: the area paint() draws inside.
    static QRectF hitRect() { return {-8, -22, 76, 70}; }
};
