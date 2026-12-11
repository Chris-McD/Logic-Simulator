/*****************************************************************************
 *
 * @file net.h
 * @author B. Landis, C. McDonald
 * @date 2026-10-14
 *
 * @details
 * Defines the Net class of the simulator.
 * A Net is the wire that connects components together. Drivers write a
 * value onto it and loads read the value back.
 *
 * Every driver owns a slot on the net that remembers the last value it
 * drove. A driver only has to drive again when its value changes, so a
 * gate whose inputs did not change does not need to be evaluated at all.
 * Driving a new value marks the net dirty; commit() resolves all of the
 * slots into one value and reports whether the net changed.
 *
 *****************************************************************************/
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>
#include "core/component.h"
#include "core/utils.h"

/****************************************************************************
 * @brief Net Class. Inherits from Component class.
 * @details
 * Stores the latched state of the wire plus one slot per driver. The
 * inputs of a net are its drivers and the outputs of a net are its loads.
 * A net does no work in evaluate(); the scheduler commits it directly.
 ****************************************************************************/
class Net : public Component
{
public:
    /************************************************************************
     * @brief Net constructor, initialized with...
     * @param[in] in Drivers which this net has
     * @param[in] out Loads which this net has
     * @param[in] label Name of this net
     * @param[in] state State of this net
     ************************************************************************/
    Net(std::vector<Component*> in, std::vector<Component*> out,
        std::string label, State state)
        : Component(std::move(in), std::move(out), std::move(label), state),
          slots_(p_inputs_.size(), State::Z)
    {}

    /************************************************************************
     * @brief Net constructor for an unconnected net
     * @param[in] label Name of this net
     * @param[in] state State of this net, defaults to State::U
     ************************************************************************/
    explicit Net(std::string label, State state = State::U)
        : Net({}, {}, std::move(label), state)
    {}

    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    /************************************************************************
     * @brief Does nothing, net holds only a value
     ************************************************************************/
    void evaluate() override {}

    /*************************************************************************
     * @brief Forces state, forgetting its drivers value
     * @param[in] State to override with
     * @details
     * Owning circuit marks as dirty so the conflict becomes resolved
     *************************************************************************/
    void set(State state) override
    {
        state_ = state;
        for (State& s : slots_)
            s = State::Z;
        conflict_ = false;
        dirty_.store(false, std::memory_order_relaxed);
    }

    /************************************************************************
     * @brief Resets this net to its starting state
     ************************************************************************/
    void reset() override { set(State::U); }

    /************************************************************************
     * @brief Drive the value through the net into the component
     * @param[in] Slot index returned by add_driver()
     * @details
     * Safe to call from several threads at once as long as each uses its
     * own slot, which is how the Scheduler evaluates a pass in parallel.
     * @param[in] State driver is putting on net
     * @return true if net was made dirty after call, lets caller
     *         know to add this to event queue for commit
     ************************************************************************/
    bool drive(std::size_t i, State s)
    {
        if (slots_[i] == s)
            return false;
        slots_[i] = s;
        return mark_dirty();
    }

    /*************************************************************************
     * @brief Flags net to be resolved at next commit
     * @return True if net was already clean
     * @details
     * Thread safe: when several drivers dirty the net at once, exactly one
     * of them is told it was clean, so the net is queued only once.
     *************************************************************************/
    bool mark_dirty()
    {
        // cheap read first: most calls find the net already dirty
        if (dirty_.load(std::memory_order_relaxed))
            return false;
        return !dirty_.exchange(true, std::memory_order_relaxed);
    }

    /*************************************************************************
     * @brief Cleans dirty status without resolving
     *************************************************************************/
    void clean() { dirty_.store(false, std::memory_order_relaxed); }

    /************************************************************************
     * @brief Resolves all drivers in slot into one value
     * @return true if the state of the net changed
     *
     * @details
     * If a net is clean, no work is done. Dirty flag is then recomputed
     * for new work being done.
     ************************************************************************/
    bool commit()
    {
        if (!dirty_.load(std::memory_order_relaxed))
            return false;
        dirty_.store(false, std::memory_order_relaxed);

        State r = State::Z;
        bool on = false, off = false;
        for (State s : slots_)
        {
            if (s == State::ON)
                on = true;
            if (s == State::OFF)
                off = true;
            r = merge(r, s);
        }
        conflict_ = on && off;

        if (r == state_)
            return false;
        state_ = r;
        return true;
    }

    /************************************************************************
     * @brief Checks for a driver conflict
     * @return true if two or more drivers disagreed on the last pass
     ************************************************************************/
    [[nodiscard]] bool conflict() const { return conflict_; }

    /************************************************************************
     * @brief Adds a driver to this net
     * @param[in] c Component that drives this net
     * @return Index of slot which driver must 'pass' to drive
     ************************************************************************/
    std::size_t add_driver(Component* c)
    {
        p_inputs_.push_back(c);
        slots_.push_back(State::Z);
        return slots_.size() - 1;
    }

    /************************************************************************
     * @brief Adds a load to this net
     * @param[in] c Component that reads this net
     *
     * @details
     * Adds to the output vector of the net.
     ************************************************************************/
    void add_load(Component* c) { p_outputs_.push_back(c); }

    void remove_load(Component* c)
    {
        auto it = std::find(p_outputs_.begin(), p_outputs_.end(), c);
        if (it != p_outputs_.end())
            p_outputs_.erase(it);
    }
protected:
    /************************************************************************
     * @brief Resolves two driver values into one
     * @param[in] a First state
     * @param[in] b Second state
     * @return The merged state
     *
     * @details
     * Resolution table for more than one driver on a net.
     *   Z yields to everything else.
     *   U poisons the result.
     *   ON against OFF is a short circuit, reported as U with the
     *   conflict flag set by drive().
     ************************************************************************/
    static State merge(State a, State b)
    {
        if (a == State::Z)
            return b;
        if (b == State::Z)
            return a;
        if (a == State::U || b == State::U)
            return State::U;
        if (a == b)
            return a;
        return State::U;
    }

    std::vector<State> slots_;        ///< last value from every driver
    std::atomic<bool> dirty_ {false}; ///< slot changed from last commit
    bool conflict_ = false;           ///< true if drivers disagreed this pass
};

/****************************************************************************
 * @brief Casts a Component pointer to a Net pointer
 * @param[in] c Component that is known to be a Net
 * @return The same pointer as a Net pointer
 *
 * @details
 * Uses static_cast with no runtime check, so c must really be a Net.
 ****************************************************************************/
inline Net* as_net(Component* c)
{
    return static_cast<Net*>(c);
}
