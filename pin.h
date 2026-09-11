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
  Z,        // BLOCKER idk
  U         // UNKNOWN (initialize everything with this value!)
};


class Pin
{
  public:

  private:
    std::string name_;
    State state;
};


#endif
