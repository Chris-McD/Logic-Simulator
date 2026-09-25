// ---------------------------------------------------------------------------
//
// File   : pin.h
// Authors: B. Landis, C. McDonald
//
// Description:
//     External connection point of a circuit.
//       - A pin with output nets is an INPUT pin: it drives its value
//         (set with set()) onto those nets every pass.
//       - A pin with input nets is an OUTPUT pin: it samples the net's
//         value, readable with get_state().
//
// ---------------------------------------------------------------------------
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "component.h"
#include "net.h"

class Pin : public Component
{
public:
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

    void set(State s) { state_ = s; }

    void evaluate() override
    {
        if (!p_inputs_.empty()) state_ = p_inputs_[0]->get_state();
        for (Component *c : p_outputs_) as_net(c)->drive(state_);
    }

    void reset() override
    {
        for (Component *c : p_inputs_) as_net(c)->reset_state();
        for (Component *c : p_outputs_) as_net(c)->reset_state();
        if (!p_inputs_.empty()) state_ = State::U;
    }
};
