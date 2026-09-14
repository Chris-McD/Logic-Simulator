// ----------------------------
//
//  Author : Brysen Landis
//
//  File : net.h
//
// ----------------------------

#pragma once

#include <iostream>
#include <vector>
#include <string>
#include "gate.h"

class Net
{
  public:
    Net(std::string name) : name_(std::move(name)) {}

    State getState() const { return state_; }
    bool drive(State s);                                        // return true if value changed
    void resetState() { state_ = State::U; }
    void addDriver(Component* c) { drivers_.push_back(c); }
    void addLoad(Component* c) { loads_.push_back(c); }

  private:  
  std::string name_;
  State state_ = State::U;
  std::vector<Component*> drivers_;
  std::vector<Component*> loads_;
};
