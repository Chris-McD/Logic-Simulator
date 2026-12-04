/****************************************************************************
 *
 * @file qtgate.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtGate class of the GUI.
 * Placeholder for a Qt wrapper that renders a gate as a Qt graphics item;
 * currently only declared and not implemented.
 *
 ****************************************************************************/
#pragma once
#include "ui/qtwrappers/qtcomponent.h"


/*****************************************************************************
 * @brief QtGate Class. Placeholder wrapper for rendering a gate as a Qt
 *        graphics item.
 * @details
 * A Qt wrapper for gates; reserved for future rendering of gate kinds,
 * currently only declared and not implemented.
 *****************************************************************************/
class QtGate : public QtComponent
{
public:
    QtGate(BasicComponents kind, const std::string& label = "");
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;
    [[nodiscard]] QRectF boundingRect() const override;
private:
    [[nodiscard]] QPainterPath bodyPath() const;
    /// x where an input lead at height y meets the back of the gate
    [[nodiscard]] double inputLeadEnd(double y) const;
    /// x of the back of the gate at its top and bottom corners
    [[nodiscard]] double backX() const;
    [[nodiscard]] double outputLeadStart() const;
    /// Topmost / bottommost y of the body and input pins together
    [[nodiscard]] double inputTop() const;
    [[nodiscard]] double inputBottom() const;
};
