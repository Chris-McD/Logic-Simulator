/*****************************************************************************
 *
 * @file basic-component.h
 * @author C. McDonald
 * @date 2026-10-14
 *
 * @details
 * Defines the BasicComponent class of the simulator
 * Basic components include all of the basic gates (not, and, or, etc)
 * as well as buffers, parities and switches. The BasicComponent class has
 * an id member of the BasicComponents type.
 *
 * Delay:
 * Every gate has a delay in passes, 1 by default. A gate evaluated in
 * pass t puts its new value on its output net at the end of pass
 * t + delay - 1, so a delay of 1 is the plain unit delay. With
 * DelayModel::INERTIAL (the default) a change that is undone before it
 * comes due is dropped, so pulses shorter than the delay never get
 * through. With DelayModel::TRANSPORT every change gets through, later.
 *
 * Switches ignore delay. Setting an input switch changes its net at
 * once; it is stimulus, not a gate.
 *
 *****************************************************************************/
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "core/component.h"
#include "core/net.h"
#include "core/scheduler.h"
#include "core/utils.h"

/*****************************************************************************
 * @brief BasicComponent Class. Inherits from Component class.
 * @details
 * Models every individual component by utilizing a switch-case
 * on BasicComponents type to provide correct behavior to a component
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
     * Registers as a load on every input net and as a driver on every
     * output net, keeping the slot each output net hands back.
     *************************************************************************/
    BasicComponent(BasicComponents kind, std::vector<Component*> in = {},
                   std::vector<Component*> out = {}, std::string label = "",
                   State state = State::OFF)
        : Component(std::move(in), std::move(out), std::move(label), state),
          kind_(kind)
    {
        for (Component* c : p_inputs_)
            as_net(c)->add_load(this);
        for (Component* c : p_outputs_)
            out_slots_.push_back(as_net(c)->add_driver(this));
    }

    /*************************************************************************
     * @brief Sets delay for this component
     * @param[in] delay Delay in in passes 0 == 1
     * @param[in] model DelayModel type
     * @return this, so it can be chained into Circuit::add()
     *************************************************************************/
    BasicComponent* set_delay(std::uint64_t delay,
                              DelayModel model = DelayModel::INERTIAL)
    {
        delay_ = delay ? delay : 1;
        model_ = model;
        return this;
    }

    [[nodiscard]] std::uint64_t delay() const { return delay_; }
    [[nodiscard]] DelayModel delay_model() const { return model_; }
    [[nodiscard]] BasicComponents kind() const { return kind_; }

    /*************************************************************************
     * @brief Inverts (or stops inverting) one input before the gate sees it
     * @param[in] i Input index. Indexes past the current input count are
     *              allowed, so the flag survives an input being removed
     *              and added back.
     * @param[in] negated true to invert the input
     * @details
     * Takes effect on the next evaluate(); the caller queues the
     * component. A negated Z or U input reads as U.
     *************************************************************************/
    void set_input_negated(std::size_t i, bool negated)
    {
        if (i >= negated_.size())
            negated_.resize(i + 1, false);
        negated_[i] = negated;
    }

    /*************************************************************************
     * @brief Whether input i is inverted before gate sees it
     *************************************************************************/
    [[nodiscard]] bool input_negated(std::size_t i) const
    {
        return i < negated_.size() && negated_[i];
    }

    /*************************************************************************
     * @brief Forces a component to this state
     * @param[in] state to be forced in
     * @details
     * Cancels any delayed output and puts state on every output net.
     * An input switch commits its nets right away so the new value is
     * seen in the next pass; anything else is queued to re-evaluate.
     *************************************************************************/
    void set(State state) override
    {
        state_ = state;
        ++curr_generation_;
        for (std::size_t i = 0; i < p_outputs_.size(); ++i)
            p_scheduler_->drive(as_net(p_outputs_[i]), out_slots_[i], state);
        driven_ = projected_ = state;

        if (is_input_switch())
            for (Component* c : p_outputs_)
                p_scheduler_->commit_now(as_net(c));
        else
            p_scheduler_->schedule_eval(this);
    }

    void reset() override { state_ = State::U; }

    /*************************************************************************
     * @brief Recomputes output from committed input values
     *************************************************************************/
    void evaluate() override
    {
        if (kind_ == BasicComponents::SWITCH)
        {
            if (!p_inputs_.empty())
                state_ = p_inputs_[0]->get_state();
            drive_all(state_);
        }
        else if (kind_ == BasicComponents::LED)
            state_ = p_inputs_.empty() ? State::U : in(0);
        else
        {
            state_ = compute();
            output(state_);
        }
    }

    /*************************************************************************
     * @brief A delayed output is due
     * @param[in] tag of component, carries state + generation
     * @details
     * If gate was reset or rescheduled it is ignored because it was
     * requeued
     *************************************************************************/
    void evaluate_delay(std::uint64_t tag) override
    {
        if ((tag >> 2) != curr_generation_)
            return;
        // tag & 3u resets generation to 1, sets state of generation
        // to off
        auto s = static_cast<State>(tag & 3u);
        drive_all(s);
        driven_ = s;
    }
private:
    [[nodiscard]] bool is_input_switch() const
    {
        return (kind_ == BasicComponents::SWITCH && p_inputs_.empty());
    }

    [[nodiscard]] State in(std::size_t i) const
    {
        State s = p_inputs_[i]->get_state();
        return input_negated(i) ? logical_not(s) : s;
    }

    /*************************************************************************
     * @brief BasicComponent logic table
     * @return computed State of logic component
     * @details
     * Switch-case for different kind of gate, allowing logic to be
     * encapsulated into one base class
     *************************************************************************/
    [[nodiscard]] State compute() const
    {
        if (p_inputs_.empty())
            return State::U;
        State r = in(0);
        std::size_t n = p_inputs_.size();

        switch (kind_)
        {
        case BasicComponents::NOT: return logical_not(r);

        case BasicComponents::AND:
        case BasicComponents::NAND:
            for (std::size_t i = 1; i < n; ++i)
                r = logical_and(r, in(i));
            return (kind_ == BasicComponents::AND ? r : logical_not(r));

        case BasicComponents::OR:
        case BasicComponents::NOR:
            for (std::size_t i = 1; i < n; ++i)
                r = logical_or(r, in(i));
            return (kind_ == BasicComponents::OR ? r : logical_not(r));

        case BasicComponents::XOR:
        case BasicComponents::XNOR:
        case BasicComponents::ODD_PARITY:
        case BasicComponents::EVEN_PARITY:
            for (std::size_t i = 1; i < n; ++i)
                r = logical_xor(r, in(i));
            return ((kind_ == BasicComponents::XOR ||
                     kind_ == BasicComponents::ODD_PARITY)
                        ? r
                        : logical_not(r));

        case BasicComponents::BUFFER:            return r;
        case BasicComponents::CONTROLLED_BUFFER:
        case BasicComponents::CONTROLLED_INVERTER:
        {
            State enable = (n > 1 ? in(1) : State::U);
            if (enable == State::OFF)
                return State::Z;
            if (enable != State::ON)
                return State::U;
            return (kind_ == BasicComponents::CONTROLLED_BUFFER
                        ? r
                        : logical_not(r));
        }

        default: return State::U;
        }
    }

    /*************************************************************************
     * @brief Sends out newly computed values, either now or after delay
     * @param[in] incoming state of net
     *************************************************************************/
    void output(State s)
    {
        if (delay_ <= 1)
        {
            drive_all(s);
            driven_ = projected_ = s;
            return;
        }
        if (s == projected_)
            return;
        sim_time_t due =
            p_scheduler_->now() + static_cast<sim_time_t>(delay_) - 1;

        if (model_ == DelayModel::TRANSPORT)
        {
            projected_ = s;
            p_scheduler_->schedule_delay(this, due, tag(s));
            return;
        }

        ++curr_generation_;
        projected_ = s;
        if (s != driven_)
            p_scheduler_->schedule_delay(this, due, tag(s));
    }


    void drive_all(State s)
    {
        for (std::size_t i = 0; i < p_outputs_.size(); ++i)
            p_scheduler_->drive(as_net(p_outputs_[i]), out_slots_[i], s);
    }


    [[nodiscard]] std::uint64_t tag(State s) const
    {
        return ((curr_generation_ << 2) | static_cast<std::uint64_t>(s));
    }

    BasicComponents kind_;
    std::vector<std::size_t> out_slots_;
    std::uint64_t delay_ = 1;
    DelayModel model_ = DelayModel::INERTIAL;
    State driven_ = State::U;
    State projected_ = State::U;
    std::uint64_t curr_generation_ = 0;
    std::vector<bool> negated_; ///< per input: invert before use
};
