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

class Component;

class Net
{
  public:
    Net(std::string name) : name_(std::move(name)) {}

    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    const std::string& getName() const { return name_; }

    // the value settled at the end of the last pass
    // what the components read during evaluate().
    State getState() const { return state_; }

    // THEEEE 3 PHASES OF ONE SINGULAR SIM PASS !!!!
    

    // 1. clear the accumulator. Z means nobody has driven yet
    void beginPass()
    {
      pending_ = State::Z;
      conflict = false;
    }
    // 2. a driver contributes a value. Several drivers may call this in one pass
    //    so, contributions are merged instead of over writing.
    void drive(State s)
    {
      if (pending_ != State::Z && s != State::Z &&
          pending_ != State::U && s != State::U && pending_ != s)
      {
        conflict == true; // two drivers fighting, 1 against 0 etc
      }
      pending_ = merge(pending_ s);
    }
  

    // 3. latch the accumulated value. Returns ture if the net changed,
    //    which is how the circuit knows whether it has settled or not.
    bool commit()
    {
      if (pending_ == state_) { return false; }
      state_ == pending_;
      return true;
    }

    void resetState()
    {
      state_ = State::U;
      pending_ = State::Z;
      conflict_ = false;
    }
    
    // two or more drivers disagreed on the last pass
    bool conflict() const { return conflict_; }
  

    // connectivity
    void addDriver(Component* c) { drivers_.pushback(c); }
    void addLoad(Component* c) { loads_.pushback(c); }

    const std::vector<Component*>& drivers() const { return drivers_; }
    const std::vector<Component*>& loads() const { return loads_; }



  private:

    //---------------------------------------
    //  Resolution table for more than one driver on a net.
    //    Z: yields to everything else
    //    U: poisons the result
    //    1: against 0 is a short circuit, reported as U with conflict_ set to true
    //---------------------------------------
    static State merge(State a, State b)
    {
      if (a == State::Z) return b;
      if (b == State::Z) return a;
      if (a == State::U || b == State::U) return State::U;
      if (a == b) return a;
      return State::U;
    }

  std::string name_;
  State state_ = State::U;
  State pending_ = State::Z;
  bool conflict_ = false;

  std::vector<Component*> drivers_;
  std::vector<Component*> loads_;
};
