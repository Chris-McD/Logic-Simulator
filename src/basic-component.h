/*****************************************************************************
 *
 * @file basic-component.h
 * @author C. McDonald
 * @date 2026-10-07
 *
 * @details
 * Defines the BasicComponent class of the simulator
 * Basic components include all of the basic gates (not, and, or, etc)
 * as well as buffers and parities. The BasicComponent class has an
 * id member of the BasicComponents type.
 * 
 *****************************************************************************/
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "component.h"
#include "net.h"
#include "utils.h"   

/*****************************************************************************
 * @brief BasicComponent Class. Inherits from Component class.
 * @details
 * Models every individual component by utilizing a switch-case
 * on BasicComponents type to provide correct behavior to a component
 * 
 *****************************************************************************/
class BasicComponent : public Component
{
public:
    /*************************************************************************
     * @brief BasicComponent constructor, initialized with...
     * @param[in] Inputs which this component has
     * @param[out] Outputs which this component has
     * @param[label] Name of this component
     * @param[state] State of this component
     * @param[id] Component id
     *
     * @details
     * Utilizes std::move for vector in/out ownership. Once a
     * BasicComponent is initilized, every input and output net
     * must have this component added to it's own input(loads)
     * and output(drivers) vectors.
     *************************************************************************/
    BasicComponent(BasicComponents id,
                   std::vector<Component *> in = {},
                   std::vector<Component *> out = {},
                   std::string label = "",
                   State state = State::U
                   )
        : Component(std::move(in), std::move(out),
                    std::move(label), state), kind_(id)
    {
        for (Component *c : p_inputs_) as_net(c)->add_load(this);
        for (Component *c : p_outputs_) as_net(c)->add_driver(this);
    }

    // TODO:
    // update reset to use a new "set(State state)" method
    // allows us to set components/nets with any state


    void set(State state)
    {
        for (Component *c : p_inputs_) as_net(c)->set(state);
        for (Component *c : p_outputs_) as_net(c)->set(state);
        state_ = state;
    } 
    
    void reset() override
    {
        set(State::U);
    }

    void evaluate() override
    {
        if (kind_ == BasicComponents::SWITCH)
        {
            if (!p_inputs_.empty()) state_ = p_inputs_[0]->get_state();
            for (Component *c : p_outputs_) as_net(c)->drive(state_);
            return;
        }
        
        State result = p_inputs_[0]->get_state();

        State enable = State::U;
        if (p_inputs_.size() > 1)
            enable = p_inputs_[1]->get_state();

        switch (kind_)
        {
            case BasicComponents::NOT:
                state_ = logical_not(p_inputs_[0]->get_state());
                as_net(p_outputs_[0])->drive(state_);
                break;

            case BasicComponents::AND:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_and(result, p_inputs_[i]->get_state());
                state_ = result;
                as_net(p_outputs_[0])->drive(result);
                break;

            case BasicComponents::NAND:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_and(result, p_inputs_[i]->get_state());
                state_ = logical_not(result);
                as_net(p_outputs_[0])->drive(logical_not(result));
                break;
                
            case BasicComponents::OR:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_or(result, p_inputs_[i]->get_state());
                state_ = result;
                as_net(p_outputs_[0])->drive(result);
                break;

            case BasicComponents::NOR:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_or(result, p_inputs_[i]->get_state());
                state_ = logical_not(result);
                as_net(p_outputs_[0])->drive(logical_not(result));
                break;
                
            case BasicComponents::XOR:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_xor(result, p_inputs_[i]->get_state());
                state_ = result;
                as_net(p_outputs_[0])->drive(result);
                break;

            case BasicComponents::XNOR:
                for (std::size_t i = 1; i < p_inputs_.size(); ++i)
                    result = logical_xor(result, p_inputs_[i]->get_state());
                state_ = logical_not(result);
                as_net(p_outputs_[0])->drive(logical_not(result));
                break;

            case BasicComponents::BUFFER:
                state_ = result;
                as_net(p_outputs_[0])->drive(result);
                break; 
                
            case BasicComponents::CONTROLLED_BUFFER:
                if (enable == State::OFF)
                    as_net(p_outputs_[0])->drive(State::Z);
                else if (enable == State::ON)
                    as_net(p_outputs_[0])->drive(result);
                else
                    as_net(p_outputs_[0])->drive(State::U);
                break;
                
            default: break;
        }
    }
              
protected:
    BasicComponents kind_; 
};
