// ---------------------------------------------------------------------------
//
// File   : component.h
// Authors: B. Landis, C. McDonald
//
// Description:
//     Parent class for all components within lower level logic sim
//
// ---------------------------------------------------------------------------
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "utils.h"


class Component
{
public:
    explicit Component(std::vector<Component*> in = {},
                       std::vector<Component*> out = {},
                       std::string label = "",
                       State state = State::U
                       )
        : p_inputs_(std::move(in)), p_outputs_(std::move(out)),
          label_(std::move(label)), state_(state)
    {}
    virtual ~Component() = default;

    // components are held by pointer and referenced by nets
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    // reads its input nets, writes its output nets
    virtual void evaluate() = 0;

    // puts every attached net back to U before a fresh run of circuit.
    virtual void reset()
    {
        for (Component *c : p_inputs_) c->reset();
        for (Component *c : p_outputs_) c->reset();
        state_ = State::U;
    }

    const std::vector<Component *>& inputs() const  { return p_inputs_; }
    const std::vector<Component *>& outputs() const { return p_outputs_; }

    const std::string &label() const { return label_; }
    State state() const              { return state_; }
    State get_state() const          { return state_; }
    void set_state(State s)                { state_ = s; }
protected:
    // -----------------------------------------------------
    // Truth table for Z/U propagation.
    // Makes sure all gates have same behavior
    // -----------------------------------------------------
    static State logical_not(State a)
    {
        if (a == State::ON)  return State::OFF;
        if (a == State::OFF) return State::ON;
        return State::U;
    }

    static State logical_and(State a, State b)
    {
        if (a == State::OFF || b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::ON)  return State::ON;
        return State::U;
    }

    static State logical_or(State a, State b)
    {
        if (a == State::ON  || b == State::ON)  return State::ON;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        return State::U;
    }

    static State logical_xor(State a, State b)
    {
        if (a == State::ON  && b == State::ON)  return State::OFF;
        if (a == State::OFF && b == State::OFF) return State::OFF;
        if (a == State::ON  && b == State::OFF) return State::ON;
        if (a == State::OFF && b == State::ON)  return State::ON;
        return State::U;
    }

    std::vector<Component *> p_inputs_;
    std::vector<Component *> p_outputs_;
    std::string label_;
    State state_;
};
