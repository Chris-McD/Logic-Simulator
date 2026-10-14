/****************************************************************************
 *
 * @file circuit.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Defines the Circuit class of the simulator.
 * A Circuit is a Component that owns other components (gates, pins,
 * nested circuits) and the nets that wire them together. It runs the
 * simulation until every net has settled.
 *
 * One simulation pass (see net.h):
 *   1. begin_pass() on every net
 *   2. evaluate() every component, drivers call net->drive()
 *   3. commit() every net, returns true if anything changed
 *
 * settle() repeats passes until nothing changes (stable) or max_passes
 * is hit (the circuit oscillates).
 *
 * Nested circuits: a nested circuit's port nets (its in and out vectors)
 * belong to the parent. The nested circuit only begins and commits the
 * nets it created itself. The parent recurses into it every pass, so the
 * whole hierarchy moves in lock step.
 *
 ****************************************************************************/
#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "component.h"
#include "basic-component.h"
#include "net.h"
#include "pin.h"
#include "utils.h"

class Net;

/****************************************************************************
 * @brief Circuit Class. Inherits from Component class.
 * @details
 * Owns the nets, components, and nested circuits that make up a design.
 * Components and nets are created through the add functions so that the
 * circuit keeps ownership of everything it builds. Named input and output
 * pins are tracked by label so they can be looked up later and driven or
 * read from outside the circuit.
 *
 ****************************************************************************/
class Circuit : public Component
{
  public:
    /************************************************************************
     * @brief Circuit constructor, initialized with...
     * @param[in] in Inputs which this circuit has
     * @param[in] out Outputs which this circuit has
     * @param[in] label Name of this circuit
     * @param[in] state State of this circuit, defaults to State::U
     *
     * @details
     * Utilizes std::move for vector in/out ownership. For a nested circuit
     * the in and out vectors hold the nets the parent passes in as ports.
     ************************************************************************/
    Circuit(std::vector<Component *> in,
            std::vector<Component *> out,
            std::string label,
            State state = State::U)
        : Component(std::move(in), std::move(out),
                    std::move(label), state)
    {}

    /************************************************************************
     * @brief Circuit constructor for a top level circuit with no ports
     * @param[in] label Name of this circuit
     * @param[in] state State of this circuit, defaults to State::U
     ************************************************************************/
    explicit Circuit(std::string label, State state = State::U)
        : Circuit({}, {}, std::move(label), state)
    {}

    /************************************************************************
     * @brief Creates a new net owned by this circuit
     * @param[in] label Unique name of the net
     * @return Pointer to the new net, owned by this circuit
     *
     * @details
     * Throws InvalidArgumentError if the label is empty or if this
     * circuit already has a net with the same label.
     ************************************************************************/
    Net *add_net(const std::string &label)
    {
        if (label.empty() || p_nets_by_label_.count(label))
            throw InvalidArgumentError();
        p_nets_.push_back(std::make_unique<Net>(label));
        Net *ret = p_nets_.back().get();
        p_nets_by_label_[label] = ret;
        return ret;
    }

    /************************************************************************
     * @brief Looks up a net this circuit created
     * @param[in] label Name of the net to find
     * @return Pointer to the net, or nullptr if there is none
     ************************************************************************/
    Net *net(const std::string &label) const
    {
        auto it = p_nets_by_label_.find(label);
        return it == p_nets_by_label_.end() ? nullptr : it->second;
    }

    /************************************************************************
     * @brief Creates a component of type T and adds it to this circuit
     * @tparam T Component type to create, must be constructible from
     *           (in, out, label, state)
     * @param[in] in Inputs which the component has
     * @param[in] out Outputs which the component has
     * @param[in] label Name of the component
     * @param[in] state State of the component, defaults to State::U
     * @return Pointer to the new component, owned by this circuit
     *
     * @details
     * If T is a Circuit it is also recorded as a nested circuit so the
     * simulation can recurse into it every pass.
     ************************************************************************/
    template <typename T>
    T* add(std::vector<Component *> in,
           std::vector<Component *> out,
           std::string label,
           State state = State::U)
    {
        return adopt(new T(std::move(in), std::move(out),
                           std::move(label), state));
    }

    /************************************************************************
     * @brief Creates a BasicComponent and adds it to this circuit
     * @param[in] in Inputs which the component has
     * @param[in] out Outputs which the component has
     * @param[in] label Name of the component
     * @param[in] id Which basic component this is (not, and, or, etc)
     * @param[in] state State of the component, defaults to State::U
     * @return Pointer to the new BasicComponent, owned by this circuit
     ************************************************************************/
    BasicComponent *add(std::vector<Component *> in,
                        std::vector<Component *> out,
                        std::string label,
                        BasicComponents id,
                        State state = State::U)
    {
        return adopt(new BasicComponent(id, std::move(in), std::move(out),
                                        std::move(label), state));
    }

    /************************************************************************
     * @brief Adds a named input pin to this circuit
     * @param[in] label Unique name of the pin, also used as its net label
     * @param[in] state Starting state of the pin, defaults to State::U
     * @return Pointer to the new input pin
     *
     * @details
     * Creates a net with the same label and a Pin that drives it. The pin
     * can be found again later with input().
     ************************************************************************/
    BasicComponent *add_input(const std::string &label, State state = State::U)
    {
        Net *n = add_net(label);
        BasicComponent *ret = add({}, {n}, label,
                                  BasicComponents::SWITCH,state);
        input_switches_[label] = ret;
        return ret;
    }
    

    /************************************************************************
     * @brief Gets an input pin by label
     * @param[in] label Name given to add_input()
     * @return Pointer to the input pin
     *
     * @details
     * Throws std::out_of_range if no input pin has that label.
     ************************************************************************/
    BasicComponent *input(const std::string &label) const
    {
        return input_switches_.at(label);
    }

    /************************************************************************
     * @brief Adds a named output pin to this circuit
     * @param[in] label Unique name of the output, also used as its net label
     * @param[in] state Starting state of the pin, defaults to State::U
     * @return Pointer to the new output pin
     *
     * @details
     * Creates a net with the given label and a Pin that reads it. The pin
     * itself is labeled with "_out" appended. It can be found again later
     * with output().
     ************************************************************************/
    BasicComponent *add_output(const std::string &label,
                               State state = State::U)
    {
        Net *n = add_net(label);
        BasicComponent *ret = add({n}, {}, label + "_out",
                                  BasicComponents::SWITCH, state);
        output_switches_[label] = ret;
        return ret;
    }

    /************************************************************************
     * @brief Gets an output pin by label
     * @param[in] label Name given to add_output()
     * @return Pointer to the output pin
     *
     * @details
     * Throws std::out_of_range if no output pin has that label.
     ************************************************************************/
    BasicComponent *output(const std::string &label) const
    {
        return output_switches_.at(label);
    }

    /************************************************************************
     * @brief Creates a nested circuit and adds it to this circuit
     * @param[in] in Nets the parent passes in as the input ports
     * @param[in] out Nets the parent passes in as the output ports
     * @param[in] label Name of the nested circuit
     * @return Pointer to the new circuit, owned by this circuit
     ************************************************************************/
    Circuit *add_circuit(std::vector<Component *> in,
                         std::vector<Component *> out,
                         std::string label)
    {
        return add<Circuit>(std::move(in), std::move(out), std::move(label));
    }

    /************************************************************************
     * @brief Runs a single simulation pass
     * @return true if any net changed during the pass
     *
     * @details
     * Begins the pass on every net, evaluates every component, then
     * commits every net. Nested circuits are included.
     ************************************************************************/
    bool step()
    {
        circuit_begin_pass();
        circuit_evaluate();
        return circuit_commit();
    }

    /************************************************************************
     * @brief Runs passes until the circuit is stable
     * @param[in] max_passes Most passes to run before giving up,
     *                       defaults to 100
     * @return true if the circuit settled, false if max_passes was hit
     *
     * @details
     * A return of false means the circuit is still changing after
     * max_passes, which usually means it oscillates.
     ************************************************************************/
    bool settle(int max_passes = 100)
    {
        for (int passes = 0; passes < max_passes; ++passes)
            if (!step()) return true;
        return false;
    }

    /************************************************************************
     * @brief Evaluates this circuit by settling it
     *
     * @details
     * Overrides Component::evaluate(). Lets a Circuit be used like any
     * other component when it is placed inside a parent circuit.
     ************************************************************************/
    void evaluate() override { settle(); }

    void set(State state) override
    {
        for (auto &n : p_nets_) n->set(state);
        for (auto &c : p_components_) c->set(state);
        state_ = state;
    }
        
    /************************************************************************
     * @brief Resets this circuit to its starting state
     *
     * @details
     * Overrides Component::reset(). Resets every net and every owned
     * component, then sets this circuit's own state to State::U.
     ************************************************************************/
    void reset() override
    {
        set(State::U);
    }

    /************************************************************************
     * @brief Gets an input port of a nested circuit
     * @param[in] i Index into the input vector
     * @return Pointer to the net the parent passed in at that index
     *
     * @details
     * Throws std::out_of_range if i is past the end of the input vector.
     ************************************************************************/
    Net *port_in(std::size_t i) const  { return as_net(p_inputs_.at(i)); }

    /************************************************************************
     * @brief Gets an output port of a nested circuit
     * @param[in] i Index into the output vector
     * @return Pointer to the net the parent passed in at that index
     *
     * @details
     * Throws std::out_of_range if i is past the end of the output vector.
     ************************************************************************/
    Net *port_out(std::size_t i) const { return as_net(p_outputs_.at(i)); }

  private:
    /************************************************************************
     * @brief Takes ownership of a new component
     * @tparam T Type of the component
     * @param[in] c Newly allocated component
     * @return The same pointer that was passed in
     *
     * @details
     * If T derives from Circuit, the component is also recorded in
     * subcircuits_ so passes can recurse into it.
     ************************************************************************/
    template <typename T>
    T *adopt(T *c)
    {
        p_components_.emplace_back(c);
        // check if is sub-circuit
        if constexpr (std::is_base_of_v<Circuit, T>)
            subcircuits_.push_back(c);
        return c;
    }

    /************************************************************************
     * @brief Checks whether a component is a nested circuit of this one
     * @param[in] c Component to check
     * @return true if c is in subcircuits_
     ************************************************************************/
    bool is_subcircuit(const Component *c) const
    {
        for (const Circuit *s : subcircuits_)
            if (s == c) return true;
        return false;
    }

    /************************************************************************
     * @brief Begins a pass on this circuit's nets and nested circuits
     * @details Only nets this circuit created are begun here. Port nets
     * belong to the parent.
     ************************************************************************/
    void circuit_begin_pass()
    {
        for (auto &n : p_nets_) n->begin_pass();
        for (Circuit *s : subcircuits_) s->circuit_begin_pass();
    }

    /************************************************************************
     * @brief Evaluates every component in this circuit
     * @details Nested circuits are recursed into directly instead of
     * calling evaluate(), so they do not settle on their own. This keeps
     * the whole hierarchy in lock step.
     ************************************************************************/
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

    /************************************************************************
     * @brief Commits this circuit's nets and nested circuits
     * @return true if any net changed
     ************************************************************************/
    bool circuit_commit()
    {
        bool changed = false;
        for (auto &n : p_nets_) changed |= n->commit();
        for (Circuit *s : subcircuits_) changed |= s->circuit_commit();
        return changed;
    }

    std::vector<std::unique_ptr<Net>> p_nets_;        ///< nets owned by this circuit
    std::vector<std::unique_ptr<Component>> p_components_; ///< components owned by this circuit
    std::vector<Circuit *> subcircuits_;              ///< nested circuits, also in p_components_
    std::map<std::string, Net *> p_nets_by_label_;    ///< net lookup by label
    std::map<std::string, BasicComponent *> input_switches_;         ///< input pin lookup by label
    std::map<std::string, BasicComponent *> output_switches_;        ///< output pin lookup by label
};
