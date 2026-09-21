// ----------------------------------------------------------------------------
//
// File  : gate.h
// Author: C. McDonald
//
// ----------------------------------------------------------------------------
#pragma once
#include <string> 
#include <vector> 

#include "utils.h"
#include "component.h"
#include "net.h"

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
class Gate : public Component
{
public:
    Gate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Component(std::move(name)),
          p_inputs_(std::move(in)),
          p_outputs_(std::move(out))
    {
      for (Net *n : p_inputs_)
      {
        if (!n) throw InvalidArgumentError();
        n->add_load(this);
      }
      for (Net *n : p_outputs_)
      {
        if (!n) throw InvalidArgumentError();
        n->add_driver(this);
      }
    }

    void reset() override
    {
      for (Net *n : p_inputs_) n->reset_state();
      for (Net *n : p_outputs_) n->reset_state();
    }

    virtual ~Gate() = default; 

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
    
    std::vector<Net *> p_inputs_;
    std::vector<Net *> p_outputs_; 
};


class NotGate : public Gate
{
public:
    NotGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() != 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        p_outputs_[0]->drive(logical_not(p_inputs_[0]->get_state()));
    }

    std::string type() const override { return "NOT"; }
};


class AndGate : public Gate
{
public:
    AndGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_and(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }

    std::string type() const override { return "AND"; }
};


class OrGate : public Gate
{
public:
    OrGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_or(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }

    std::string type() const override { return "OR"; }
};


class XorGate : public Gate
{
public:
    XorGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_xor(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }

    std::string type() const override { return "XOR"; }
};

class TriStateBuffer : public Gate
{
  public:
    TriStateBuffer(std::string name, std::vector<Net *> in, 
        std::vector<Net *> out)
      : Gate(std::move(name), std::move(in), std::move(out))
    {
      if (p_inputs_.size() != 2) throw InvalidArgumentError();
      if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
      State enable = p_inputs_[1]->get_state();

      if (enable == State::OFF)     p_outputs_[0]->drive(State::Z);
      else if (enable == State::ON) p_outputs_[0]->drive(p_inputs_[0]->get_state());
      else                          p_outputs_[0]->drive(State::U);
    }

    std::string type() const override { return "TRISTATE"; }
};

class NandGate : public Gate
{
public:
    NandGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_and(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(logical_not(result));
    }

    std::string type() const override { return "NAND"; }
};


class NorGate : public Gate
{
public:
    NorGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_or(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(logical_not(result));
    }

    std::string type() const override { return "NOR"; }
};


class XnorGate : public Gate
{
public:
    XnorGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
        : Gate(std::move(name), std::move(in), std::move(out))
    {
        if (p_inputs_.size() < 1) throw InvalidArgumentError();
        if (p_outputs_.size() != 1) throw InvalidArgumentError();
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_xor(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(logical_not(result));
    }

    std::string type() const override { return "XNOR"; }
};
