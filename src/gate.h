// ----------------------------------------------------------------------------
//
// File  : gate.h
// Author: C. McDonald
//
// ----------------------------------------------------------------------------
#pragma once
#include <iostream>
#include <string> 
#include <vector> 

#include "utils.h"

// net stuff so this will actually compile
enum class State
{
    ON,
    OFF,
    Z,
    U
};


class Net
{
public: 
    State state()        { return state_; }
    State state(State s) { state_ = s; return state_; }
    
    void set_state(State s) { state_ = s; }
private:
    State state_ = State::U; 
}; 

// ---------------------------------------------------------
// Error handling if too many inputs / outputs are given
// to a gate
// ---------------------------------------------------------
class InvalidArgumentError {}; 

// ---------------------------------------------------------
// Base class for all gates
//
// Vectors hold net inputs and outputs
// ---------------------------------------------------------
class Gate
{
public:
    Gate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : name_(std::move(name)),
          p_inputs_(std::move(in)),
          p_outputs_(std::move(out))
    {}

    virtual ~Gate() = default; 

    virtual void evaluate() = 0; 

    const std::string &name() const           { return name_; }
    const std::vector<Net *> &inputs() const  { return p_inputs_; }
    const std::vector<Net *> &outputs() const { return p_outputs_; }
    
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
    
    std::string name_;
    std::vector<Net *> p_inputs_;
    std::vector<Net *> p_outputs_; 
};


class NotGate : public Gate
{
public:
    NotGate(std::vector<Net *> in, std::vector<Net *> out)
        : Gate("NOT", std::move(in), std::move(out))
    {
        if (p_inputs_.size() != 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        p_outputs_[0]->set_state(logical_not(p_inputs_[0]->state()));
    }
};


class AndGate : public Gate
{
public:
    AndGate(std::vector<Net *> in, std::vector<Net *> out)
        : Gate("AND", std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_and(result, p_inputs_[i]->state());
        p_outputs_[0]->set_state(result);
    }
};


class OrGate : public Gate
{
public:
    OrGate(std::vector<Net *> in, std::vector<Net *> out)
        : Gate("Or", std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_or(result, p_inputs_[i]->state());
        p_outputs_[0]->set_state(result);
    }
};


class XorGate : public Gate
{
public:
    XorGate(std::vector<Net *> in, std::vector<Net *> out)
        : Gate("Xor", std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_xor(result, p_inputs_[i]->state());
        p_outputs_[0]->set_state(result);
    }
};
