// ------------------------------
//
//  Author : Brysen Landis
//
//  File : pin.h
//
// ------------------------------


#pragma once

#include <iostream>
#include <string>

enum class State
{
    ON,       // 1
    OFF,      // 0 
    Z,        // Hi Impedance 
    U         // UNKNOWN (initialize everything with this value!)
};


class Pin
{
public:
    Pin(std::string name, State state, Direction dir)
        : name_(std::move(name)), state_(state), dir_(dir) 
    {}

    const std::string& name() const { return name_; }
    void  name(std::string n)       { name_ = n;}
    State state() const  { return state_; }
    void  state(State s) { state_ = s; }

private:
    std::string name_;
    State state_ = State::U;
};

