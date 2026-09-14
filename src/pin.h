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
#include "utils.h"

class Pin
{
public:
    Pin(std::string name, State state)
        : name_(std::move(name)), state_(state) 
    {}

    const std::string& name() const { return name_; }
    void  name(std::string n)       { name_ = n;}
    State state() const  { return state_; }
    void  state(State s) { state_ = s; }

private:
    std::string name_;
    State state_ = State::U;
};

