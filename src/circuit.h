// ---------------------------------------------------------------------------
//
// File   : circuit.h
// Authors: B. Landis, C. McDonald
//
// Description:
//     A Circuit is a Component that owns other components (gates, pins,
//     nested circuits) and the nets that wire them together, and runs
//     the simulation until every net has settled.
//
//     One simulation pass (see net.h):
//         1. begin_pass() on every net
//         2. evaluate() every component  -> drivers call net->drive()
//         3. commit() every net          -> true if anything changed
//     settle() repeats passes until nothing changes (stable) or
//     max_passes is hit (the circuit oscillates).
//
//     Nested circuits: a sub circuit's port nets (its in/out vectors)
//     belong to the parent. The sub circuit only begins/commits the nets
//     it created itself; the parent recurses into it every pass, so the
//     whole hierarchy moves in lock-step.
//
// ---------------------------------------------------------------------------
#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "component.h"
#include "gate.h"
#include "net.h"
#include "pin.h"
#include "utils.h"

class Circuit : public Component
{
  public:
    Circuit(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state = State::U)
        : Component(std::move(in), std::move(out),
                    std::move(label), state)
    {}

    explicit Circuit(std::string label, State state = State::U)
        : Circuit({}, {}, std::move(label), state)
    {}

    Net *add_net(const std::string &label)
    {
        if (label.empty() || p_nets_by_label_.count(label))
            throw InvalidArgumentError();
        p_nets_.push_back(std::make_unique<Net>(label));
        Net *ret = p_nets_.back().get();
        p_nets_by_label_[label] = ret;
        return ret;
    }

    // look up a net this circuit created (nullptr if there is none)
    Net *net(const std::string &label) const
    {
        auto it = p_nets_by_label_.find(label);
        return it == p_nets_by_label_.end() ? nullptr : it->second;
    }

    template <typename T>
    T *add(std::vector<Component *> in,
           std::vector<Component *> out,
           std::string label,
           State state = State::U)
    {
        return adopt(new T(std::move(in), std::move(out),
                           std::move(label), state));
    }

    BasicComponent *add(std::vector<Component *> in,
                        std::vector<Component *> out,
                        std::string label,
                        BasicComponents id,
                        State state = State::U)
    {
        return adopt(new BasicComponent(std::move(in), std::move(out),
                                        std::move(label), state, id));
    }
    
    Pin *add_input(const std::string &label, State state = State::U)
    {
        Net *n = add_net(label);
        Pin *ret = add<Pin>({}, {n}, label, state);
        input_pins_[label] = ret;
        return ret;
    }

    Pin *input(const std::string &label) const
    {
        return input_pins_.at(label);
    }
    
    Pin *add_output(const std::string &label, State state = State::U)
    {
        Net *n = add_net(label);
        Pin *ret = add<Pin>({n}, {}, label + "_out", state);
        output_pins_[label] = ret;
        return ret;
    }

    Pin *output(const std::string &label) const
    {
        return output_pins_.at(label);
    }

    Circuit *add_circuit(std::vector<Component *> in,
                         std::vector<Component *> out,
                         std::string label)
    {
        return add<Circuit>(std::move(in), std::move(out), std::move(label));
    }

    // one pass, returns true if a net has changed
    bool step()
    {
        circuit_begin_pass();
        circuit_evaluate();
        return circuit_commit();
    }

    // runs passes until stable; returns false if max_passes was hit
    bool settle(int max_passes = 100)
    {
        for (int passes = 0; passes < max_passes; ++passes)
            if (!step()) return true;
        return false;
    }

    void evaluate() override { settle(); }

    void reset() override
    {
        for (auto &n : p_nets_) n->reset_state();
        for (auto &c : p_components_) c->reset();
        state_ = State::U;
    }

    // port access for nested circuits: the nets the parent passed in
    Net *port_in(std::size_t i) const  { return as_net(p_inputs_.at(i)); }
    Net *port_out(std::size_t i) const { return as_net(p_outputs_.at(i)); }

  private:
    template <typename T>
    T *adopt(T *c)
    {
        p_components_.emplace_back(c);
        // check if is sub-circuit
        if constexpr (std::is_base_of_v<Circuit, T>)
            subcircuits_.push_back(c);
        return c;
    }

    bool is_subcircuit(const Component *c) const
    {
        for (const Circuit *s : subcircuits_)
            if (s == c) return true;
        return false;
    }

    void circuit_begin_pass()
    {
        for (auto &n : p_nets_) n->begin_pass();
        for (Circuit *s : subcircuits_) s->circuit_begin_pass();
    }

    void circuit_evaluate()
    {
        for (auto &c : p_components_)
        {
            if (is_subcircuit(c.get()))
                static_cast<Circuit *>(c.get())->circuit_evaluate();
            else
                c->evaluate();
        }
    }

    bool circuit_commit()
    {
        bool changed = false;
        for (auto &n : p_nets_) changed |= n->commit();
        for (Circuit *s : subcircuits_) changed |= s->circuit_commit();
        return changed;
    }

    std::vector<std::unique_ptr<Net>> p_nets_;
    std::vector<std::unique_ptr<Component>> p_components_;
    std::vector<Circuit *> subcircuits_;
    std::map<std::string, Net *> p_nets_by_label_;
    std::map<std::string, Pin *> input_pins_;
    std::map<std::string, Pin *> output_pins_;
};
