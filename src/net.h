/****************************************************************************
 *
 * @file net.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Defines the Net class of the simulator.
 * A Net is the wire that connects components together. Drivers write a
 * value onto it and loads read the value back. Several drivers may share
 * one net, so values written during a pass are merged before they are
 * latched.
 *
 * One simulation pass uses three phases:
 *   1. begin_pass() clears the accumulator
 *   2. drive() is called by each driver to contribute a value
 *   3. commit() latches the merged value and reports if the net changed
 *
 ****************************************************************************/
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "component.h"
#include "utils.h"

/****************************************************************************
 * @brief Net Class. Inherits from Component class.
 * @details
 * Stores the latched state of the wire plus a pending value that collects
 * contributions during a pass. The inputs of a net are its drivers and the
 * outputs of a net are its loads. A net does no work in evaluate(), the
 * circuit calls begin_pass() and commit() on it directly.
 *
 ****************************************************************************/
class Net : public Component
{
public:
    /************************************************************************
     * @brief Net constructor, initialized with...
     * @param[in] in Drivers which this net has
     * @param[in] out Loads which this net has
     * @param[in] label Name of this net
     * @param[in] state State of this net
     *
     * @details
     * Utilizes std::move for vector in/out ownership.
     ************************************************************************/
    Net(std::vector<Component *> in,
        std::vector<Component *> out,
        std::string label,
        State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), state)
    {}

    /************************************************************************
     * @brief Net constructor for an unconnected net
     * @param[in] label Name of this net
     * @param[in] state State of this net, defaults to State::U
     ************************************************************************/
    explicit Net(std::string label, State state = State::U)
        : Net({}, {}, std::move(label), state)
    {}

    /************************************************************************
     * @brief Copying is disabled
     *
     * @details
     * Nets are held by pointer and referenced by components, so a copy
     * would leave those references pointing at the wrong object.
     ************************************************************************/
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    /************************************************************************
     * @brief Evaluates this net
     *
     * @details
     * Overrides Component::evaluate(). Does nothing, since a net only
     * holds a value. The circuit drives the three pass phases itself.
     ************************************************************************/
    void evaluate() override {}

    /************************************************************************
     * @brief Resets this net to its starting state
     *
     * @details
     * Overrides Component::reset(). Calls reset_state().
     ************************************************************************/
    void reset() override { reset_state(); }

    /************************************************************************
     * @brief Phase 1 of a simulation pass, clears the accumulator
     *
     * @details
     * Sets the pending value to State::Z, meaning nobody has driven the
     * net yet, and clears the conflict flag.
     ************************************************************************/
    void begin_pass()
    {
        pending_ = State::Z;
        conflict_ = false;
    }

    /************************************************************************
     * @brief Phase 2 of a simulation pass, a driver contributes a value
     * @param[in] s State the driver is putting on the net
     *
     * @details
     * Several drivers may call this in one pass, so contributions are
     * merged with the pending value instead of overwriting it. If two
     * drivers put different known values (ON against OFF) on the net,
     * the conflict flag is set.
     ************************************************************************/
    void drive(State s)
    {
        if (pending_ != State::Z && s != State::Z &&
            pending_ != State::U && s != State::U && pending_ != s)
        {
            conflict_ = true;
        }
        pending_ = merge(pending_, s);
    }

    /************************************************************************
     * @brief Phase 3 of a simulation pass, latches the merged value
     * @return true if the state of the net changed
     *
     * @details
     * The return value is how the circuit knows whether it has settled
     * or not.
     ************************************************************************/
    bool commit()
    {
        if (pending_ == state_) { return false; }
        state_ = pending_;
        return true;
    }

    /************************************************************************
     * @brief Puts the net back to its starting state
     *
     * @details
     * Sets the state to State::U, the pending value to State::Z, and
     * clears the conflict flag.
     ************************************************************************/
    void reset_state()
    {
        state_ = State::U;
        pending_ = State::Z;
        conflict_ = false;
    }

    /************************************************************************
     * @brief Checks for a driver conflict
     * @return true if two or more drivers disagreed on the last pass
     ************************************************************************/
    bool conflict() const { return conflict_; }

    /************************************************************************
     * @brief Adds a driver to this net
     * @param[in] c Component that drives this net
     *
     * @details
     * Adds to the input vector of the net.
     ************************************************************************/
    void add_driver(Component* c) { p_inputs_.push_back(c); }

    /************************************************************************
     * @brief Adds a load to this net
     * @param[in] c Component that reads this net
     *
     * @details
     * Adds to the output vector of the net.
     ************************************************************************/
    void add_load(Component* c) { p_outputs_.push_back(c); }

protected:
    /************************************************************************
     * @brief Resolves two driver values into one
     * @param[in] a First state
     * @param[in] b Second state
     * @return The merged state
     *
     * @details
     * Resolution table for more than one driver on a net.
     *   Z yields to everything else.
     *   U poisons the result.
     *   ON against OFF is a short circuit, reported as U with the
     *   conflict flag set by drive().
     ************************************************************************/
    static State merge(State a, State b)
    {
        if (a == State::Z) return b;
        if (b == State::Z) return a;
        if (a == State::U || b == State::U) return State::U;
        if (a == b) return a;
        return State::U;
    }

    State pending_ = State::Z;  ///< value collected during the current pass
    bool conflict_ = false;     ///< true if drivers disagreed this pass
};

/****************************************************************************
 * @brief Casts a Component pointer to a Net pointer
 * @param[in] c Component that is known to be a Net
 * @return The same pointer as a Net pointer
 *
 * @details
 * Uses static_cast with no runtime check, so c must really be a Net.
 ****************************************************************************/
inline Net *as_net(Component *c) { return static_cast<Net *>(c); }
