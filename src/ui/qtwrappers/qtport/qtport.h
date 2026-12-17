/****************************************************************************
 *
 * @file qtport.h
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Defines the QtPort class of the GUI.
 * A boundary port of a drill-down level: one input or output item that
 * wires attach to, with fan-out through its own Net like any other
 * component pin. Ports move and rename with the user, but the level
 * definition fixes their count, so a port refuses selection and no
 * deletion path can reach it.
 *
 ****************************************************************************/
#pragma once

#include <memory>
#include <string>
#include "core/net.h"
#include "ui/qtwrappers/qtcomponent.h"
#include "ui/qtwrappers/qtpin/qtpin.h"

class QPainter;
class QStyleOptionGraphicsItem;
class QWidget;

class QtPort : public QtComponent
{
public:
    enum { Type = UserType + 5 }; // NOLINT(readability-identifier-naming)

    /*************************************************************************
     * @brief Constructs a boundary port
     * @param[in] dir Direction of the port: INPUT drives the level, OUTPUT
     *        receives from it
     * @param[in] label Name drawn above the port
     *************************************************************************/
    explicit QtPort(QtPin::Direction dir, const std::string& label = "");

    [[nodiscard]] int type() const override { return Type; }

    /*************************************************************************
     * @brief Direction of this port
     *************************************************************************/
    [[nodiscard]] QtPin::Direction direction() const { return direction_; }

    /*************************************************************************
     * @brief The port's pin count is fixed by its direction
     * @details
     * An input port drives the level through its output pin and has no
     * input pin (0..0); an output port has exactly its one sink pin
     * (1..1). Every setInputCount path clamps to that, so it can never
     * grow or shrink a port's pins.
     *************************************************************************/
    [[nodiscard]] int minInputs() const override;
    [[nodiscard]] int maxInputs() const override;

    void paint(QPainter* p, const QStyleOptionGraphicsItem* option,
               QWidget* widget) override;
    [[nodiscard]] QRectF boundingRect() const override;

    /*************************************************************************
     * @brief Passive in simulation: never queues and never dirties
     * @details
     * An undriven input port must leave its net at U for the level's gates
     * to settle, and an output port computes nothing. Only set() puts a
     * value onto an input port's net.
     *************************************************************************/
    void queueAll(Scheduler* s) override;
    void evaluate() override;
private:
    QtPin::Direction direction_ = QtPin::INPUT; ///< which side of the boundary
    std::unique_ptr<Net> in_net_; ///< sink net of an output port's pin
};