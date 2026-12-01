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
// File: qtgate.h
#pragma once
#include "../qtcomponent.h"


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
    QtGate(BasicComponents kind, std::string label = "");
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;
    [[nodiscard]] QRectF boundingRect() const override;
private:
    [[nodiscard]] QPainterPath bodyPath() const;
    [[nodiscard]] double inputLeadEnd() const;
    [[nodiscard]] double outputLeadStart() const;
};
