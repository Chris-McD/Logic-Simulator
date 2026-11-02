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
// File: qtled.h
#pragma once
#include "../qtcomponent.h"
#include "../qtpin/qtpin.h"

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
    explicit QtLed(std::string label);


    // TODO bounding rect for subclasses of qtcomponent
    QRectF boundingRect() const override { return {-8, -22, 76, 70}; }

    /*************************************************************************
     * @brief QtLed paint, draws the LED with its input state
     * @param[in] p Painter
     * @param[in] opt QStyleOptionGraphicsItem
     * @param[in] parent QWidget
     *************************************************************************/
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
};

