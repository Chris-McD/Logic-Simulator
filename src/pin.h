/****************************************************************************
 *
 * @file pin.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Defines the Pin class of the simulator.
 * A Pin is the external connection point of a circuit.
 *
 * A pin with output nets is an INPUT pin. It drives its value (set with
 * set()) onto those nets every pass.
 *
 * A pin with input nets is an OUTPUT pin. It samples the value of the net,
 * which is readable with get_state().
 *
 ****************************************************************************/
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "component.h"
#include "net.h"

/****************************************************************************
 * @brief Pin Class. Inherits from Component class.
 * @details
 * Every input and output of a Circuit is a Pin. The role of the pin comes
 * from which side it is wired to. Nets on its output side make it an input
 * pin for the circuit, and nets on its input side make it an output pin
 * for the circuit. The inputs and outputs of a Pin are expected to be Net
 * objects.
 *
 ****************************************************************************/
class Pin : public Component
{
public:
    /************************************************************************
     * @brief Pin constructor, initialized with...
     * @param[in] in Nets this pin reads from, makes it an OUTPUT pin
     * @param[in] out Nets this pin drives, makes it an INPUT pin
     * @param[in] label Name of this pin
     * @param[in] state State of this pin
     *
     * @details
     * Utilizes std::move for vector in/out ownership. Once a Pin is
     * initialized, every input net has this pin added to its loads and
     * every output net has this pin added to its drivers. Every entry in
     * in and out must be a Net.
     ************************************************************************/
    Pin(std::vector<Component *> in,
        std::vector<Component *> out,
        std::string label,
        State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), state)
    {
        for (Component *c : p_inputs_)  as_net(c)->add_load(this);
        for (Component *c : p_outputs_) as_net(c)->add_driver(this);
    }

    /************************************************************************
     * @brief Sets the value this pin holds
     * @param[in] s New state
     *
     * @details
     * Used on an INPUT pin to choose the value it drives onto its nets.
     * The value is placed on the nets the next time evaluate() runs.
     ************************************************************************/
    void set(State s) { state_ = s; }

    /************************************************************************
     * @brief Evaluates this pin for one simulation pass
     *
     * @details
     * Overrides Component::evaluate(). If the pin has input nets (OUTPUT
     * pin) it samples the state of the first one. It then drives its
     * state onto every output net (INPUT pin).
     ************************************************************************/
    void evaluate() override
    {
        if (!p_inputs_.empty()) state_ = p_inputs_[0]->get_state();
        for (Component *c : p_outputs_) as_net(c)->drive(state_);
    }

    /************************************************************************
     * @brief Resets this pin to its starting state
     *
     * @details
     * Overrides Component::reset(). Resets every attached net. An OUTPUT
     * pin also returns its own state to State::U. An INPUT pin keeps the
     * value that was set() so it can be used again on the next run.
     ************************************************************************/
    void reset() override
    {
        for (Component *c : p_inputs_) as_net(c)->reset_state();
        for (Component *c : p_outputs_) as_net(c)->reset_state();
        if (!p_inputs_.empty()) state_ = State::U;
    }
};
