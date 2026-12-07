/****************************************************************************
 *
 * @file circuit.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-14
 *
 * @details
 * Defines the Circuit class of the simulator.
 * A Circuit is a Component that owns other components (gates, pins,
 * nested circuits) and the nets that wire them together. It runs the
 * simulation until every net has settled.
 *
 * Passes are run by a Scheduler (see scheduler.h) that only evaluates
 * components whose inputs changed, plus delayed outputs that come due.
 *
 * settle() repeats passes until nothing changes and nothing is waiting
 * (stable) or max_passes is hit (the circuit oscillates). Time is counted
 * in passes, so gate delays add to the passes a circuit needs.
 *
 * Nested circuits: a nested circuit's port nets (its in and out vectors)
 * belong to the parent. The whole hierarchy shares the top level
 * circuit's scheduler, so it moves in lock step. Calling step() or
 * settle() on a nested circuit runs the whole hierarchy.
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
#include "core/basic-component.h"
#include "core/component.h"
#include "core/net.h"
#include "core/scheduler.h"
#include "core/utils.h"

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
    Circuit(std::vector<Component*> in, std::vector<Component*> out,
            std::string label, State state = State::U)
        : Component(std::move(in), std::move(out), std::move(label), state),
          p_scheduler_owner_(std::make_shared<Scheduler>())
    {
        p_scheduler_ = p_scheduler_owner_.get();
    }

    /************************************************************************
     * @brief Attaches this circuit to a scheduler owned by its parent
     * @param[in] s Scheduler shared by the enclosing circuit hierarchy
     * @details
     * A nested circuit calls this before creating nets or gates so they are
     * registered with the parent's scheduler. Marking it nested keeps set()
     * from clearing that shared scheduler.
     ************************************************************************/
    void attachScheduler(Scheduler* s)
    {
        p_scheduler_ = s;
        nested_ = true;
    }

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
     * @details
     * Throws InvalidArgumentError if the label is empty or if this
     * circuit already has a net with the same label.
     *******************************p*****************************************/
    Net* add_net(const std::string& label)
    {
        if (label.empty() || nets_by_label_.count(label))
            throw InvalidArgumentError();

        p_nets_.push_back(std::make_unique<Net>(label));
        Net* ret = p_nets_.back().get();
        nets_by_label_[label] = ret;
        static_cast<Component*>(ret)->p_scheduler_ = p_scheduler_;
        p_scheduler_->mark_dirty(ret);

        return ret;
    }

    /************************************************************************
     * @brief Looks up a net this circuit created
     * @param[in] label Name of the net to find
     * @return Pointer to the net, or nullptr if there is none
     ************************************************************************/
    [[nodiscard]] Net* net(const std::string& label) const
    {
        auto ret = nets_by_label_.find(label);
        return (ret == nets_by_label_.end() ? nullptr : ret->second);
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
    T* add(std::vector<Component*> in, std::vector<Component*> out,
           std::string label, State state = State::U)
    {
        return adopt(
            new T(std::move(in), std::move(out), std::move(label), state));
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
    BasicComponent* add(std::vector<Component*> in, std::vector<Component*> out,
                        std::string label, BasicComponents id,
                        State state = State::U)
    {
        return adopt(new BasicComponent(id, std::move(in), std::move(out),
                                        std::move(label), state));
    }

    /************************************************************************
     * @brief Adds a named input switch to this circuit
     * @param[in] label Unique name of the switch, also used as its net label
     * @param[in] state Starting state of the switch, defaults to State::U
     * @return Pointer to the new input pin
     *
     * @details
     * Creates a net with the same label and a Pin that drives it. The pin
     * can be found again later with input().
     ************************************************************************/
    BasicComponent* add_input(const std::string& label, State state = State::U)
    {
        Net* n = add_net(label);
        BasicComponent* ret =
            add({}, {n}, label, BasicComponents::SWITCH, state);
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
    [[nodiscard]] BasicComponent* input(const std::string& label) const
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
    BasicComponent* add_output(const std::string& label, State state = State::U)
    {
        Net* n = add_net(label);
        BasicComponent* ret =
            add({n}, {}, label + "_out", BasicComponents::SWITCH, state);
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
    [[nodiscard]] BasicComponent* output(const std::string& label) const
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
    Circuit* add_circuit(std::vector<Component*> in,
                         std::vector<Component*> out, std::string label)
    {
        return add<Circuit>(std::move(in), std::move(out), std::move(label));
    }

    /************************************************************************
     * @brief Runs a single simulation pass
     * @return true if any net changed or delayed outputs are waiting,
     *         false once the circuit is stable
     *
     * @details
     * Only components whose inputs changed in the last pass are
     * evaluated, plus delayed outputs coming due. Nested circuits share
     * this scheduler, so they are included.
     ************************************************************************/
    bool step() { return p_scheduler_->step(); }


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
            if (!step())
                return true;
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


    /*************************************************************************
     * @brief Forces every net and component into this state
     * @details
     * Queued work is thrown away. Every component is moved to next in the
     * queue, so everything is recomputed in this new state
     *************************************************************************/
    void set(State state) override
    {
        if (!nested_)
            p_scheduler_->clear();

        for (auto& n : p_nets_)
        {
            n->set(state);
            p_scheduler_->mark_dirty(n.get());
        }

        for (auto& c : p_components_)
            c->set(state);

        state_ = state;
    }

    /************************************************************************
     * @brief Resets this circuit to its starting state
     *
     * @details
     * Overrides Component::reset(). Resets every net and every owned
     * component, then sets this circuit's own state to State::U.
     ************************************************************************/
    void reset() override { set(State::U); }

    /*************************************************************************
     * @brief Turns multithreaded passes on or off for the whole hierarchy
     * @param[in] enabled false runs every pass on the calling thread
     * @param[in] min_batch Smallest pass that is split across threads
     * @details
     * On by default; only passes with at least min_batch components or
     * nets are split, so small circuits always run serially.
     *************************************************************************/
    void set_parallel(bool enabled,
                      std::size_t min_batch = Scheduler::K_PARALLEL_MIN_BATCH)
    {
        p_scheduler_->set_parallel(enabled, min_batch);
    }

    /*************************************************************************
     * @brief Current simulation time
     *************************************************************************/
    [[nodiscard]] sim_time_t time() const { return p_scheduler_->now(); }

    /*************************************************************************
     * @brief Number of evaluations run on this circuit, for testing
     *************************************************************************/
    [[nodiscard]] std::uint64_t evaluations() const
    {
        return p_scheduler_->evaluations();
    }

    /*************************************************************************
     * @brief Number of BasicComponent objects in circuit, inc. contents
     *        of subcircuits
     *************************************************************************/
    [[nodiscard]] std::size_t leaf_count() const
    {
        std::size_t ret = 0;
        for (const auto& c : p_components_)
        {
            const Circuit* s = subcircuit_of(c.get());
            ret += s ? s->leaf_count() : 1;
        }
        return ret;
    }

    /************************************************************************
     * @brief Gets an input port of a nested circuit
     * @param[in] i Index into the input vector
     * @return Pointer to the net the parent passed in at that index
     *
     * @details
     * Throws std::out_of_range if i is past the end of the input vector.
     ************************************************************************/
    [[nodiscard]] Net* port_in(std::size_t i) const
    {
        return as_net(p_inputs_.at(i));
    }

    /************************************************************************
     * @brief Gets an output port of a nested circuit
     * @param[in] i Index into the output vector
     * @return Pointer to the net the parent passed in at that index
     *
     * @details
     * Throws std::out_of_range if i is past the end of the output vector.
     ************************************************************************/
    [[nodiscard]] Net* port_out(std::size_t i) const
    {
        return as_net(p_outputs_.at(i));
    }
private:
    /************************************************************************
     * @brief Takes ownership of a new component
     * @tparam T Type of the component
     * @param[in] c Newly allocated component
     * @return The same pointer that was passed in
     *
     * @details
     * The component joins this hierarchy's scheduler. A nested circuit
     * takes over the parent's scheduler (it is still empty at this
     * point, so nothing was registered with its own). Anything else is
     * queued for evaluation so a freshly built circuit computes its
     * outputs on the first pass even without a reset.
     ************************************************************************/
    template <typename T> T* adopt(T* c)
    {
        p_components_.emplace_back(c);
        static_cast<Component*>(c)->p_scheduler_ = p_scheduler_;

        // check if is sub-circuit
        if constexpr (std::is_base_of_v<Circuit, T>)
        {
            c->p_scheduler_owner_ = p_scheduler_owner_;
            c->nested_ = true;
            p_subcircuits_.push_back(c);
        }
        else
            p_scheduler_->schedule_eval(c);

        return c;
    }

    /*************************************************************************
     * @brief Checks if circuit c is a subcircuit
     * @return C as nested circuit or nullptr
     *************************************************************************/
    const Circuit* subcircuit_of(const Component* c) const
    {
        for (const Circuit* s : p_subcircuits_)
            if (s == c)
                return s;
        return nullptr;
    }

    std::shared_ptr<Scheduler> p_scheduler_owner_; ///< Shared by hierarchy
    bool nested_ = false;                          ///< true inside parent
    std::vector<std::unique_ptr<Net>> p_nets_; ///< nets owned by this circuit
    std::vector<std::unique_ptr<Component>>
        p_components_; ///< components owned by this circuit
    std::vector<Circuit*>
        p_subcircuits_; ///< nested circuits, also in p_components_
    std::map<std::string, Net*> nets_by_label_; ///< net lookup by label
    std::map<std::string, BasicComponent*>
        input_switches_; ///< input pin lookup by label
    std::map<std::string, BasicComponent*>
        output_switches_; ///< output pin lookup by label
};
