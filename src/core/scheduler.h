/*****************************************************************************
 *
 * @file scheduler.h
 * @author C. McDonald
 * @date 2026-10-14
 *
 * @details
 * Defines the Scheduler class of the simulator.
 * One Scheduler is shared by a whole circuit. It ensures that
 * only components which have changed are ran.
 *
 * One pass is completed at time t as follows:
 *   1. evaluate every component queued for t (an input of it changed
 *      at the end of t-1, or it was reset or newly added)
 *   2. fire every delayed output that comes due at t
 *   3. commit every net that was driven with a new value, and queue the
 *      loads of every net whose value changed for t+1
 *
 *****************************************************************************/
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>
#include "core/component.h"
#include "core/net.h"
#include "core/utils.h"

/*****************************************************************************
 * @brief Scheduler Class. Pass based event scheduler.
 * @details
 * Holds the components to evaluate next pass, a timing wheel of delayed
 * outputs keyed by the pass they come due, and the nets to commit.
 *****************************************************************************/
class Scheduler
{
public:
    /*************************************************************************
     * @brief Current simulation time
     *************************************************************************/
    [[nodiscard]] sim_time_t now() const { return now_; }

    /*************************************************************************
     * @brief Total number of component evaluations used for testing
     *************************************************************************/
    [[nodiscard]] std::uint64_t evaluations() const { return evaluations_; }

    /*************************************************************************
     * @brief Adds a component to the evaluation queue for next pass
     * @param[in] Component to be added into queue
     * @details
     * If a component has already been added, it is skipped during the pass
     *************************************************************************/
    void schedule_eval(Component* c)
    {
        // Get current time + 1
        sim_time_t target = now_ + 1;

        // Check if component is already in queue, return if yes
        if (c->evaluation_marker_ == target)
            return;

        // Add component to queue if no
        c->evaluation_marker_ = target;
        next_eval_.push_back(c);
    }

    /*************************************************************************
     * @brief Adds a delayed component to evaluation wheel
     * @param[in] Component to be added to wheel
     * @param[in] Delay time for component to be added at
     * @param[in] Event tag
     *************************************************************************/
    void schedule_delay(Component* c, sim_time_t delay, std::uint64_t tag)
    {
        wheel_[delay].push_back({c, tag});
    }

    /*************************************************************************
     * @brief Puts a value into a 'drive' slot, queues net to commit
     * @param[in] Net to be driven
     * @param[in] Index of drive slot
     * @param[in] State to be committed
     *************************************************************************/
    void drive(Net* n, std::size_t i, State s)
    {
        if (n->drive(i, s))
            dirty_.push_back(n);
    }

    /*************************************************************************
     * @brief Adds an altered net to the queue
     * @param[in] Net to be added
     *************************************************************************/
    void mark_dirty(Net* n)
    {
        if (n->mark_dirty())
            dirty_.push_back(n);
    }

    /*************************************************************************
     * @brief Commits a net right away, outside of the queue
     * @param[in] Net to be committed
     * @details
     * When an input switch is added or changed, the net is changed
     * right away. The loads will then be updated at the next pass
     *************************************************************************/
    void commit_now(Net* n)
    {
        if (n->commit())
            queue_loads(n);
    }

    /*************************************************************************
     * @brief Returns true if there is any work waiting
     *************************************************************************/
    [[nodiscard]] bool busy() const
    {
        return !next_eval_.empty() || !wheel_.empty() || !dirty_.empty();
    }

    /*************************************************************************
     * @brief Runs one pass
     * @return true if a net has changed or work is still waiting
     *         false when the circuit is stable
     *************************************************************************/
    bool step()
    {
        // increment time by 1
        ++now_;

        // get components from queue and move to working vector
        current_eval_.swap(next_eval_);
        next_eval_.clear();
        // evaluate new items
        for (Component* c : current_eval_)
        {
            ++evaluations_;
            c->evaluate();
        }
        // clear the temporary vector
        current_eval_.clear();

        // work on delayed items in wheel
        auto due = wheel_.find(now_);
        if (due != wheel_.end())
        {
            // get the delayed events from wheel and move to temp vector
            // and remove events from the wheel
            std::vector<Event> events;
            events.swap(due->second);
            wheel_.erase(due);
            // evaluate delayed events,
            for (const Event& e : events)
                e.c->evaluate_delay(e.tag);
        }

        // get changed nets from queue and move to working vector
        bool changed = false;
        committing_.swap(dirty_);
        dirty_.clear();
        // evaluate changed nets
        for (Net* n : committing_)
        {
            // if a net changes on commit, queue its outputs
            if (n->commit())
            {
                changed = true;
                queue_loads(n);
            }
        }
        // clear the temporary vector
        committing_.clear();

        // return if changed or busy
        return changed || busy();
    }

    /************************************************************************
     * @brief Throws away all queued work
     ************************************************************************/
    void clear()
    {
        for (Component* c : next_eval_)
            c->evaluation_marker_ = -1;
        next_eval_.clear();
        for (Net* n : dirty_)
            n->clean();
        dirty_.clear();
        wheel_.clear();
    }
private:
    struct Event
    {
        Component* c;
        std::uint64_t tag;
    };

    void queue_loads(Net* n)
    {
        for (Component* load : n->outputs())
            schedule_eval(load);
    }

    sim_time_t now_ = 0;                             ///< passes run so far
    std::uint64_t evaluations_ = 0;                  ///< work counter
    std::vector<Component*> next_eval_;              ///< next evaluation pass
    std::vector<Component*> current_eval_;           ///< work for step()
    std::vector<Net*> dirty_;                        ///< nets to commit
    std::vector<Net*> committing_;                   ///< work for step()
    std::map<sim_time_t, std::vector<Event>> wheel_; ///< delayed outputs
};
