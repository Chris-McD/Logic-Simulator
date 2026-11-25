/****************************************************************************
 *
 * @file qtcircuit.h
 * @date 2026-11-25
 *
 * @details
 * Defines the QtCircuit GUI item: a subcircuit instance with a variable number
 * of input/output pins. The item owns a private, instance-local Circuit that
 * holds the cloned gates and nets, so several items built from one definition
 * never share simulation state.
 *
 ****************************************************************************/
// File: qtcircuit.h
#pragma once

// subcircuit.h declares a local variable named `slots`, so include it before
// any Qt header (Qt defines `slots` as a macro).
#include "../../../subcircuit.h"
#include "../qtcomponent.h"

#include <cstddef>
#include <memory>
#include <vector>

class Net;
class Scheduler;

/*****************************************************************************
 * @brief QtCircuit Class. A graphical instance of a SubcircuitDef.
 * @details
 * Owns one copy of the definition, the instance port nets behind its pins, and
 * an instance-owned Circuit holding the internal gates/nets. The internal
 * gates are the only drivers of the output port nets: this wrapper never
 * computes a value (QTCIRCUIT has no logic of its own).
 *****************************************************************************/
class QtCircuit : public QtComponent
{
public:
    enum
    {
        Type = UserType + 4
    };

    /*************************************************************************
     * @brief Builds a subcircuit item with one pin per declared port
     * @param[in] def Definition to clone into this instance
     * @param[in] parent Optional parent graphics item
     *************************************************************************/
    explicit QtCircuit(const SubcircuitDef& def,
                       QGraphicsItem* parent = nullptr);

    /*************************************************************************
     * @brief Unregisters inner gates from the port nets before they die
     *************************************************************************/
    ~QtCircuit() override;

    [[nodiscard]] int type() const override { return Type; }

    /*************************************************************************
     * @brief Draws the rounded body, label and selection outline
     *************************************************************************/
    void paint(QPainter* p, const QStyleOptionGraphicsItem*,
               QWidget*) override;

    /*************************************************************************
     * @brief Bounding rectangle enclosing all pins and the label
     *************************************************************************/
    [[nodiscard]] QRectF boundingRect() const override;

    /*************************************************************************
     * @brief Joins the scene scheduler and builds the inner circuit once
     * @param[in] s Scheduler shared by the enclosing circuit hierarchy
     *************************************************************************/
    void attachScheduler(Scheduler* s) override;

    /*************************************************************************
     * @brief Requeues this item, its inner gates and their nets
     * @param[in] s Scheduler to queue with
     *************************************************************************/
    void queueAll(Scheduler* s) override;

    /*************************************************************************
     * @brief Bridges pin nets to port nets without driving the output nets
     * @details The internal gates remain the only drivers of output ports.
     *************************************************************************/
    void evaluate() override;

private:
    void buildInner(Scheduler* s);
    void cacheInnerParts();

    SubcircuitDef p_def_;                          ///< Cloned definition
    std::unique_ptr<Circuit> p_inner_;             ///< Instance-local circuit
    std::vector<std::unique_ptr<Net>> p_in_nets_;  ///< Input port nets
    std::vector<std::size_t> p_in_slots_;          ///< Our driver slots on them
    std::vector<BasicComponent*> p_gates_;         ///< Inner gates, cached
    std::vector<Net*> p_inner_nets_;               ///< Every inner net, cached
    bool p_built_ = false;                         ///< Inner built only once
};
