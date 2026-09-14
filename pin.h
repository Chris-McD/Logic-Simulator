// ------------------------------
//
//  Author : Brysen Landis
//
//  File : pin.h
//
// ------------------------------


#ifndef PIN_H
#define PIN_H

#include <iostream>
#include <string>
#include <system_error>

enum class Direction
{
  NORTH,
  EAST,
  SOUTH, 
  WEST
};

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

    // get & set
    const std::string& getName() const { return name_; }
    State getState() const { return state_; }
    Direction getDir() const { return dir_; }
    void  setName(std::string n) { name_ = n;}
    void  setState(State s) { state_ = s; }
    void  setDir(Direction d) { dir_ = d; }

  private:
    std::string name_;
    State state_ = State::U;
    Direction dir_;
};

#endif
