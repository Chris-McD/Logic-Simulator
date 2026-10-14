/****************************************************************************
 *
 * @file component.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Defines the Component class of the simulator.
 * Component is the parent class for all components within the lower level
 * logic sim. Gates, pins, and circuits all inherit from it. A component
 * reads its input nets and writes its output nets each simulation pass.
 *
 ****************************************************************************/
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "utils.h"

/****************************************************************************
 * @brief Component Class. Abstract parent of every simulated element.
 * @details
 * Holds the inputs, outputs, label, and state shared by every component.
 * Derived classes must implement evaluate() and reset(). The protected
 * logical_* functions give every derived component the same behavior for
 * ON, OFF, and U (unknown) states.
 *
 ****************************************************************************/
class Component
{
public:
    /************************************************************************
     * @brief Component constructor, initialized with...
     * @param[in] in Inputs which this component has, defaults to empty
     * @param[in] out Outputs which this component has, defaults to empty
     * @param[in] label Name of this component, defaults to empty
     * @param[in] state State of this component, defaults to State::U
     *
     * @details
     * Utilizes std::move for vector in/out ownership.
     ************************************************************************/
    explicit Component(std::vector<Component*> in = {},
                       std::vector<Component*> out = {},
                       std::string label = "",
                       State state = State::U
                       )
        : p_inputs_(std::move(in)), p_outputs_(std::move(out)),
          label_(std::move(label)), state_(state)
    {}

    /************************************************************************
     * @brief Virtual destructor so derived classes are cleaned up correctly
     ************************************************************************/
    virtual ~Component() = default;

    /************************************************************************
     * @brief Copying is disabled
     *
     * @details
     * Components are held by pointer and referenced by nets, so a copy
     * would leave those references pointing at the wrong object.
     ************************************************************************/
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    /************************************************************************
     * @brief Evaluates this component for one simulation pass
     *
     * @details
     * Pure virtual. Reads its input nets and writes its output nets.
     ************************************************************************/
    virtual void evaluate() = 0;

<<<<<<< HEAD
    // puts every attached net back to U before a fresh run of circuit.
    virtual void reset()
    {
        for (Component *c : p_inputs_) c->reset();
        for (Component *c : p_outputs_) c->reset();
        state_ = State::U;
    }
=======
    /************************************************************************
     * @brief Resets this component to its starting state
     *
     * @details
     * Pure virtual. Puts every attached net back to State::U before a
     * fresh run of the circuit.
     ************************************************************************/
    virtual void reset() = 0;
>>>>>>> ebb33775c689f668a20f0fde4396b6f52fabf925

    /************************************************************************
     * @brief Gets the inputs of this component
     * @return Const reference to the input vector
     ************************************************************************/
    const std::vector<Component *>& inputs() const  { return p_inputs_; }

    /************************************************************************
     * @brief Gets the outputs of this component
     * @return Const reference to the output vector
     ************************************************************************/
    const std::vector<Component *>& outputs() const { return p_outputs_; }

    /************************************************************************
     * @brief Gets the name of this component
     * @return Const reference to the label
     ************************************************************************/
    const std::string &label() const { return label_; }

    /************************************************************************
     * @brief Gets the current state of this component
     * @return The state
     ************************************************************************/
    State state() const              { return state_; }

    /************************************************************************
     * @brief Gets the current state of this component
     * @return The state
     *
     * @details
     * Same as state(), kept as an alternate name.
     ************************************************************************/
    State get_state() const          { return state_; }
<<<<<<< HEAD
    void set_state(State s)                { state_ = s; }
=======

>>>>>>> ebb33775c689f668a20f0fde4396b6f52fabf925
protected:
    /************************************************************************
     * @brief Logical NOT with U propagation
     * @param[in] a Input state
     * @return OFF if a is ON, ON if a is OFF, otherwise U
     *
     * @details
     * Part of the shared truth tables that make sure all gates have the
     * same behavior.
     ************************************************************************/
    static State logical_not(State a)
    {
        if (a == State::ON)  return State::OFF;
        if (a == State::OFF) return State::ON;
        return State::U;
    }

    /************************************************************************
     * @brief Logical AND with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return OFF if either input is OFF, ON if both are ON, otherwise U
     *
     * @details
     * An OFF input decides the result even when the other input is U.
     ************************************************************************/
    static State logical_and(State a, State b)
    {
        if (a == State::OFF || b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::ON)  return State::ON;
        return State::U;
    }

    /************************************************************************
     * @brief Logical OR with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return ON if either input is ON, OFF if both are OFF, otherwise U
     *
     * @details
     * An ON input decides the result even when the other input is U.
     ************************************************************************/
    static State logical_or(State a, State b)
    {
        if (a == State::ON  || b == State::ON)  return State::ON;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        return State::U;
    }

    /************************************************************************
     * @brief Logical XOR with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return ON if exactly one input is ON, OFF if both inputs match,
     *         otherwise U
     *
     * @details
     * Unlike AND and OR, a U on either input always gives U, since the
     * other input cannot decide the result.
     ************************************************************************/
    static State logical_xor(State a, State b)
    {
        if (a == State::ON  && b == State::ON)  return State::OFF;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::OFF) return State::ON;
        if (a == State::OFF && b == State::ON)  return State::ON;
        return State::U;
    }

    std::vector<Component *> p_inputs_;  ///< inputs of this component
    std::vector<Component *> p_outputs_; ///< outputs of this component
    std::string label_;                  ///< name of this component
    State state_;                        ///< current state of this component
};/****************************************************************************
 *
 * @file component.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Defines the Component class of the simulator.
 * Component is the parent class for all components within the lower level
 * logic sim. Gates, pins, and circuits all inherit from it. A component
 * reads its input nets and writes its output nets each simulation pass.
 *
 ****************************************************************************/
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "utils.h"

/****************************************************************************
 * @brief Component Class. Abstract parent of every simulated element.
 * @details
 * Holds the inputs, outputs, label, and state shared by every component.
 * Derived classes must implement evaluate() and reset(). The protected
 * logical_* functions give every derived component the same behavior for
 * ON, OFF, and U (unknown) states.
 *
 ****************************************************************************/
class Component
{
public:
    /************************************************************************
     * @brief Component constructor, initialized with...
     * @param[in] in Inputs which this component has, defaults to empty
     * @param[in] out Outputs which this component has, defaults to empty
     * @param[in] label Name of this component, defaults to empty
     * @param[in] state State of this component, defaults to State::U
     *
     * @details
     * Utilizes std::move for vector in/out ownership.
     ************************************************************************/
    explicit Component(std::vector<Component*> in = {},
                       std::vector<Component*> out = {},
                       std::string label = "",
                       State state = State::U
                       )
        : p_inputs_(std::move(in)), p_outputs_(std::move(out)),
          label_(std::move(label)), state_(state)
    {}

    /************************************************************************
     * @brief Virtual destructor so derived classes are cleaned up correctly
     ************************************************************************/
    virtual ~Component() = default;

    /************************************************************************
     * @brief Copying is disabled
     *
     * @details
     * Components are held by pointer and referenced by nets, so a copy
     * would leave those references pointing at the wrong object.
     ************************************************************************/
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    /************************************************************************
     * @brief Evaluates this component for one simulation pass
     *
     * @details
     * Pure virtual. Reads its input nets and writes its output nets.
     ************************************************************************/
    virtual void evaluate() = 0;

    /************************************************************************
     * @brief Resets this component to its starting state
     *
     * @details
     * Pure virtual. Puts every attached net back to State::U before a
     * fresh run of the circuit.
     ************************************************************************/
    virtual void reset() = 0;

    /************************************************************************
     * @brief Gets the inputs of this component
     * @return Const reference to the input vector
     ************************************************************************/
    const std::vector<Component *>& inputs() const  { return p_inputs_; }

    /************************************************************************
     * @brief Gets the outputs of this component
     * @return Const reference to the output vector
     ************************************************************************/
    const std::vector<Component *>& outputs() const { return p_outputs_; }

    /************************************************************************
     * @brief Gets the name of this component
     * @return Const reference to the label
     ************************************************************************/
    const std::string &label() const { return label_; }

    /************************************************************************
     * @brief Gets the current state of this component
     * @return The state
     ************************************************************************/
    State state() const              { return state_; }

    /************************************************************************
     * @brief Gets the current state of this component
     * @return The state
     *
     * @details
     * Same as state(), kept as an alternate name.
     ************************************************************************/
    State get_state() const          { return state_; }

protected:
    /************************************************************************
     * @brief Logical NOT with U propagation
     * @param[in] a Input state
     * @return OFF if a is ON, ON if a is OFF, otherwise U
     *
     * @details
     * Part of the shared truth tables that make sure all gates have the
     * same behavior.
     ************************************************************************/
    static State logical_not(State a)
    {
        if (a == State::ON)  return State::OFF;
        if (a == State::OFF) return State::ON;
        return State::U;
    }

    /************************************************************************
     * @brief Logical AND with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return OFF if either input is OFF, ON if both are ON, otherwise U
     *
     * @details
     * An OFF input decides the result even when the other input is U.
     ************************************************************************/
    static State logical_and(State a, State b)
    {
        if (a == State::OFF || b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::ON)  return State::ON;
        return State::U;
    }

    /************************************************************************
     * @brief Logical OR with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return ON if either input is ON, OFF if both are OFF, otherwise U
     *
     * @details
     * An ON input decides the result even when the other input is U.
     ************************************************************************/
    static State logical_or(State a, State b)
    {
        if (a == State::ON  || b == State::ON)  return State::ON;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        return State::U;
    }

    /************************************************************************
     * @brief Logical XOR with U propagation
     * @param[in] a First input state
     * @param[in] b Second input state
     * @return ON if exactly one input is ON, OFF if both inputs match,
     *         otherwise U
     *
     * @details
     * Unlike AND and OR, a U on either input always gives U, since the
     * other input cannot decide the result.
     ************************************************************************/
    static State logical_xor(State a, State b)
    {
        if (a == State::ON  && b == State::ON)  return State::OFF;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::OFF) return State::ON;
        if (a == State::OFF && b == State::ON)  return State::ON;
        return State::U;
    }

    std::vector<Component *> p_inputs_;  ///< inputs of this component
    std::vector<Component *> p_outputs_; ///< outputs of this component
    std::string label_;                  ///< name of this component
    State state_;                        ///< current state of this component
};
