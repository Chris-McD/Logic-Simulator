// ---------------------------------------------------------------------------
//
// File   : net.h
// Authors: B. Landis, C. McDonald
//
// ---------------------------------------------------------------------------
#pragma once

#include <iostream>
#include <string>
#include <vector>

#include "utils.h"


class Net : Component
{
public:
    Net(std::vector<Component *> in,
        std::vector<Component *> out,
        std::string label,
        State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {}

    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;


    // THEEEE 3 PHASES OF ONE SINGULAR SIM PASS !!!!
    // 1. clear the accumulator. Z means nobody has driven yet
    void begin_pass()
    {
        pending_ = State::Z;
        conflict_ = false;
    }
    // 2. a driver contributes a value. Several drivers may call this in one pass
    //    so, contributions are merged instead of over writing.
    void drive(State s)
    {
        if (pending_ != State::Z && s != State::Z &&
            pending_ != State::U && s != State::U && pending_ != s)
        {
            conflict_ = true;
        }
        pending_ = merge(pending_, s);
    }
  

    // 3. latch the accumulated value. Returns ture if the net changed,
    //    which is how the circuit knows whether it has settled or not.
    bool commit()
    {
        if (pending_ == state_) { return false; }
        state_ = pending_;
        return true;
    }

    void reset_state()
    {
        state_ = State::U;
        pending_ = State::Z;
        conflict_ = false;
    }
    
    // two or more drivers disagreed on the last pass
    bool conflict() const { return conflict_; }
  

    // connectivity
    void add_driver(Component* c) { drivers_.push_back(c); }
    void add_load(Component* c) { loads_.push_back(c); }


protected:
    //---------------------------------------
    //  Resolution table for more than one
    //  driver on a net.
    //    Z: yields to everything else
    //    U: poisons the result
    //    1: against 0 is a short circuit,
    //       reported as U with conflict_
    //       set to true
    //---------------------------------------
    static State merge(State a, State b)
    {
        if (a == State::Z) return b;
        if (b == State::Z) return a;
        if (a == State::U || b == State::U) return State::U;
        if (a == b) return a;
        return State::U;
    }

    State state_ = State::U;
    State pending_ = State::Z;
    bool conflict_ = false;

    std::vector<Component*> drivers_;
    std::vector<Component*> loads_;
};
