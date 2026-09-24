// ---------------------------------------------------------------------------
//
// File  : gate.h
// Author: C. McDonald
//
// ---------------------------------------------------------------------------
#pragma once

#include <string> 
#include <vector> 

#include "component.h"
#include "net.h"
#include "utils.h"

// ---------------------------------------------------------
// Error handling if too many inputs / outputs are given
// to a gate
// ---------------------------------------------------------
class InvalidArgumentError {}; 


class NotGate : public Component
{
public:
    NotGate(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {
        for (Net *n : p_inputs_)
        {
            n->add_load(this);
        }
        for (Net *n : p_outputs_)
        {
            n->add_driver(this);
        }
    }

    void reset() override
    {
        for (Net *n : p_inputs_) n->reset_state();
        for (Net *n : p_outputs_) n->reset_state();
        state_ = State::OFF;
    }

    
    void evaluate() override
    {
        p_outputs_[0]->drive(logical_not(p_inputs_[0]->get_state()));
    }
};


class AndGate : public Component
{
public:
    AndGate(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {
        for (Net *n : p_inputs_)
        {
            n->add_load(this);
        }
        for (Net *n : p_outputs_)
        {
            n->add_driver(this);
        }
    }
    
    void reset() override
    {
        for (Net *n : p_inputs_) n->reset_state();
        for (Net *n : p_outputs_) n->reset_state();
        state_ = State::OFF;
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_and(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }
};


class OrGate : public Component
{
public:
    OrGate(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {
        for (Net *n : p_inputs_)
        {
            n->add_load(this);
        }
        for (Net *n : p_outputs_)
        {
            n->add_driver(this);
        }
    }
    
    void reset() override
    {
        for (Net *n : p_inputs_) n->reset_state();
        for (Net *n : p_outputs_) n->reset_state();
        state_ = State::OFF;
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_or(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }
};


class XorGate : public Component
{
public:
    XorGate(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state)
        : Component(std::move(in), std::move(out),
                    std::move(label), std::move(state))
    {
        for (Net *n : p_inputs_)
        {
            n->add_load(this);
        }
        for (Net *n : p_outputs_)
        {
            n->add_driver(this);
        }
    }
    
    void reset() override
    {
        for (Net *n : p_inputs_) n->reset_state();
        for (Net *n : p_outputs_) n->reset_state();
        state_ = State::OFF;
    }

    void evaluate() override
    {
        State result = p_inputs_[0]->get_state();
        for (std::size_t i = 1; i < p_inputs_.size(); ++i)
            result = logical_xor(result, p_inputs_[i]->get_state());
        p_outputs_[0]->drive(result);
    }
};


// class TriStateBuffer : public Gate
// {
// public:
//     TriStateBuffer(std::string name, std::vector<Net *> in, 
//                    std::vector<Net *> out)
//         : Gate(std::move(name), std::move(in), std::move(out))
//     {
//         if (p_inputs_.size() != 2) throw InvalidArgumentError();
//         if (p_outputs_.size() != 1) throw InvalidArgumentError();
//     }

//     void evaluate() override
//     {
//         State enable = p_inputs_[1]->get_state();

//         if (enable == State::OFF)     p_outputs_[0]->drive(State::Z);
//         else if (enable == State::ON) p_outputs_[0]->drive(p_inputs_[0]->get_state());
//         else                          p_outputs_[0]->drive(State::U);
//     }

//     std::string type() const override { return "TRISTATE"; }
// };

// class NandGate : public Gate
// {
// public:
//     NandGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
//         : Gate(std::move(name), std::move(in), std::move(out))
//     {
//         if (p_inputs_.size() < 1) throw InvalidArgumentError();
//         if (p_outputs_.size() != 1) throw InvalidArgumentError();
//     }

//     void evaluate() override
//     {
//         State result = p_inputs_[0]->get_state();
//         for (std::size_t i = 1; i < p_inputs_.size(); ++i)
//             result = logical_and(result, p_inputs_[i]->get_state());
//         p_outputs_[0]->drive(logical_not(result));
//     }

//     std::string type() const override { return "NAND"; }
// };


// class NorGate : public Gate
// {
// public:
//     NorGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
//         : Gate(std::move(name), std::move(in), std::move(out))
//     {
//         if (p_inputs_.size() < 1) throw InvalidArgumentError();
//         if (p_outputs_.size() != 1) throw InvalidArgumentError();
//     }

//     void evaluate() override
//     {
//         State result = p_inputs_[0]->get_state();
//         for (std::size_t i = 1; i < p_inputs_.size(); ++i)
//             result = logical_or(result, p_inputs_[i]->get_state());
//         p_outputs_[0]->drive(logical_not(result));
//     }

//     std::string type() const override { return "NOR"; }
// };


// class XnorGate : public Gate
//
// public:
//     XnorGate(std::string name, std::vector<Net *> in, std::vector<Net *> out)
//         : Gate(std::move(name), std::move(in), std::move(out))
//     {
//         if (p_inputs_.size() < 1) throw InvalidArgumentError();
//         if (p_outputs_.size() != 1) throw InvalidArgumentError();
//     }

//     void evaluate() override
//     {
//         State result = p_inputs_[0]->get_state();
//         for (std::size_t i = 1; i < p_inputs_.size(); ++i)
//             result = logical_xor(result, p_inputs_[i]->get_state());
//         p_outputs_[0]->drive(logical_not(result));
//     }

//     std::string type() const override { return "XNOR"; }
// };
