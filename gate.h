// ----------------------------------------------------------------------------
//
// File  : gate.h
// Author: C. McDonald
//
// ----------------------------------------------------------------------------

#ifndef GATE_H
#define GATE_H

#include <iostream>
#include <string> 
#include <vector> 

class Net{}; 

enum class Direction
{
    NORTH,
    EAST,
    SOUTH,
    WEST
};

class Gate
{
public:
    virtual Gate() = 0; 
private:
    std::string name_;
    Direction dir_;  
    std::vector<Net *> p_in_;
    std::vector<Net *> p_out_; 
};

class And : public Gate
{
public:
    virtual And(std::vector<Net *> & in, std::vector<Net *> &out)
        : name_(std::string("AND")),
          dir_(Direction::NORTH),
          p_in_(in), p_out_(out)
    {}
                
private:
    
};


#endif
