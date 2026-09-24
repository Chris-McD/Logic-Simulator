// ---------------------------------------------------------------------------
//
// File   : pin.h
// Authors: B. Landis, C. McDonald
//
// ---------------------------------------------------------------------------
#pragma once

#include <string>
#include <vector>

#include "component.h"

class Pin : public Component
{
public:
    InputPin(std::vector<Component *> in,
             std::vector<Component *> out,
             std::string label,
             State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {}

    void reset() override
    {
        for (Net *n : p_inputs_) n->reset_state();
        for (Net *n : p_outputs_) n->reset_state();
        state_ = State::OFF;
    }
};

