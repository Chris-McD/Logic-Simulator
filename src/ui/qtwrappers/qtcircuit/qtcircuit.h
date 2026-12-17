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
#pragma once

#include <cstddef>
#include <memory>
#include <vector>
#include "core/subcircuit.h"
#include "ui/qtwrappers/qtcomponent.h"
#include "ui/qtwrappers/qtpin/qtpin.h"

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
    // Must be spelled "Type": qgraphicsitem_cast reads T::Type.
    enum { Type = UserType + 4 }; // NOLINT(readability-identifier-naming)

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
     * @brief Definition this instance was built from
     * @return Const reference to the instance-local definition
     *************************************************************************/
    [[nodiscard]] const SubcircuitDef& definition() const { return p_def_; }

    /*************************************************************************
     * @brief Whether this instance's definition was edited independently of
     *        the library
     * @details
     * Definition fan-outs rebuild every non-diverged instance of a name; a
     * diverged instance keeps its own definition.
     *************************************************************************/
    [[nodiscard]] bool diverged() const { return diverged_; }

    /*************************************************************************
     * @brief Sets the diverged flag
     * @param[in] diverged true once the instance carries an edited def
     *************************************************************************/
    void setDiverged(bool diverged) { diverged_ = diverged; }

    /*************************************************************************
     * @brief Rebuilds the inner gates from a new definition in place
     * @param[in] def Replacement definition (copied, never shared)
     * @return false when the input/output pin counts do not match, in which
     *         case this instance is left untouched
     * @details Keeps this item, its port nets and its external wires. Old
     *          gates are disconnected and neutralised, then retained inert
     *          inside the inner circuit because Net cannot unregister a
     *          driver from a port net.
     *************************************************************************/
    bool rebuild(const SubcircuitDef& def);

    /*************************************************************************
     * @brief Draws the rounded body, label and selection outline
     *************************************************************************/
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override;

    /*************************************************************************
     * @brief Bounding rectangle enclosing all pins, their labels and the
     *        name label
     *************************************************************************/
    [[nodiscard]] QRectF boundingRect() const override;

    [[nodiscard]] QPointF rotationCenter() const override
    {
        return pinBounds().center();
    }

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
    /*************************************************************************
     * @brief Canonical local position of a port, ignoring its stored source x/y
     * @param[in] dir Input or output direction (selects the left/right edge)
     * @param[in] index Position in that port series
     * @param[in] inputCount Number of input pins
     * @param[in] outputCount Number of output pins
     * @return Inputs (0, 10+20*i); outputs (80, 10+20*(j+offset))
     *************************************************************************/
    static QPointF canonicalPinPos(QtPin::Direction dir, std::size_t index,
                                   std::size_t input_count,
                                   std::size_t output_count);
    /*************************************************************************
     * @brief The body rectangle derived from the pin positions
     * @details Spans the pin columns so input pins sit on the left edge and
     *          output pins on the right edge of the box, with a margin past
     *          the outermost pins so their dots stay inside the outline.
     *          Wires attach at the edge pins; labels paint outside.
     *************************************************************************/
    [[nodiscard]] QRectF bodyRect() const;
    void applyCanonicalLayout();
    void applyPinLabels();
    void drawPinLabels(QPainter* p) const;
    void buildInner(Scheduler* s);
    void cacheInnerParts();
    void unregisterInnerGates();

    /*************************************************************************
     * @brief Rect enclosing every pin and its outside label, padded
     * @details
     * The pin dots and the issue #32 pin labels are united and padded into
     * the hit rect that boundingRect() grows with the name label. The body
     * itself is bodyRect(), derived from the pin positions alone.
     *************************************************************************/
    [[nodiscard]] QRectF pinBounds() const;

    SubcircuitDef p_def_;                         ///< Cloned definition
    std::unique_ptr<Circuit> p_inner_;            ///< Instance-local circuit
    std::vector<std::unique_ptr<Net>> p_in_nets_; ///< Input port nets
    std::vector<std::size_t> p_in_slots_;         ///< Our driver slots on them
    std::vector<BasicComponent*> p_gates_; ///< Active inner gates, cached
    std::vector<BasicComponent*> p_retired_gates_; ///< Replaced gates, inert
    std::vector<Net*> p_inner_nets_;               ///< Every inner net, cached
    bool p_built_ = false;                         ///< Inner built only once
    bool diverged_ = false;                        ///< Def edited independently
};
