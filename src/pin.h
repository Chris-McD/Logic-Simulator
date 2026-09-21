// ------------------------------
//
//  Author : Brysen Landis
//
//  File : pin.h
//
// ------------------------------


#pragma once

#include <string>

#include "utils.h"
#include "component.h"
#include "net.h"


class Pin : public Component
{
public:
    Pin(std::string name, Net* net, Direction facing = Direction::WEST)
        : Component(std::move(name)), p_net_(net), facing_(facing)
    {}

    Net*      get_net() const    { return p_net_; }
    Direction get_facing() const { return facing_; }
    void      set_facing(Direction d) { facing_ = d; }

    void reset() override
    {
        if (p_net_) p_net_->reset_state();
    }

protected:
    Net*      p_net_;
    Direction facing_;
};


class InputPin : public Pin
{
public:
    InputPin(std::string name, Net* net, State initial = State::U,
             Direction facing = Direction::WEST)
        : Pin(std::move(name), net, facing), state_(initial)
    {
        if (p_net_) p_net_->add_driver(this);
    }

    State get_state() const  { return state_; }
    void  set_state(State s) { state_ = s; }

    void evaluate() override
    {
        if (p_net_) p_net_->drive(state_);
    }

    std::string type() const override { return "INPUT_PIN"; }

private:
    State state_ = State::U;
};


class OutputPin : public Pin
{
public:
    OutputPin(std::string name, Net* net, Direction facing = Direction::EAST)
        : Pin(std::move(name), net, facing)
    {
        if (p_net_) p_net_->add_load(this);
    }

    State get_state() const { return p_net_ ? p_net_->get_state() : State::U; }

    void evaluate() override {}

    std::string type() const override { return "OUTPUT_PIN"; }
};
