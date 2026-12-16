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
 * Multithreading:
 * Steps 1 and 3 run on several cores (see thread-pool.h) once a pass has
 * at least parallel_min_batch() items. This is safe because within step 1
 * a component only reads committed net values and writes its own driver
 * slots, and within step 3 a net only reads and writes itself. Each chunk
 * of work queues what it produces into its own Local buffers, which are
 * merged after the chunks finish. Net values after every pass are exactly
 * the same as a serial run; only the order of items inside the queues may
 * differ, which no result depends on.
 *
 * Everything outside step() (set(), clear(), commit_now(), ...) must be
 * called from one thread at a time, as before.
 *
 *****************************************************************************/
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>
#include "core/component.h"
#include "core/net.h"
#include "core/thread-pool.h"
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
     * @brief Smallest pass (components to evaluate or nets to commit) that
     *        is split across threads by default
     * @details
     * Below this, waking the pool costs more than the work it would share.
     *************************************************************************/
    static constexpr std::size_t K_PARALLEL_MIN_BATCH = 2048;

    /*************************************************************************
     * @brief Turns multithreaded passes on or off
     * @param[in] enabled false runs every pass on the calling thread
     * @param[in] min_batch Smallest pass that is split across threads
     *************************************************************************/
    void set_parallel(bool enabled,
                      std::size_t min_batch = K_PARALLEL_MIN_BATCH)
    {
        parallel_ = enabled;
        min_batch_ = min_batch ? min_batch : 1;
    }

    [[nodiscard]] bool parallel() const { return parallel_; }
    [[nodiscard]] std::size_t parallel_min_batch() const { return min_batch_; }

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

        // Check if component is already in queue, return if yes. The
        // exchange makes sure only one thread queues it during a parallel
        // commit.
        if (c->evaluation_marker_.load(std::memory_order_relaxed) == target ||
            c->evaluation_marker_.exchange(target, std::memory_order_relaxed) ==
                target)
            return;

        // Add component to queue if no
        if (Local* l = local())
            l->eval.push_back(c);
        else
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
        if (Local* l = local())
            l->delayed.push_back({delay, {c, tag}});
        else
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
            push_dirty(n);
    }

    /*************************************************************************
     * @brief Adds an altered net to the queue
     * @param[in] Net to be added
     *************************************************************************/
    void mark_dirty(Net* n)
    {
        if (n->mark_dirty())
            push_dirty(n);
    }

    /*************************************************************************
     * @brief Commits a net right away, outside of the queue
     * @param[in] Net to be committed
     * @details
     * When an input switch is added or changed, the net is changed
     * right away. The loads will then be updated at the next pass.
     * Must not be called from inside evaluate().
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
        // evaluate new items, on several threads if there are enough
        evaluations_ += current_eval_.size();
        for_each_chunk(current_eval_.size(),
                       [this](std::size_t begin, std::size_t end) {
                           for (std::size_t i = begin; i < end; ++i)
                               current_eval_[i]->evaluate();
                       });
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
        std::atomic<bool> changed {false};
        committing_.swap(dirty_);
        dirty_.clear();
        // evaluate changed nets, on several threads if there are enough
        for_each_chunk(committing_.size(),
                       [this, &changed](std::size_t begin, std::size_t end) {
                           bool any = false;
                           for (std::size_t i = begin; i < end; ++i)
                           {
                               // if a net changes on commit, queue its outputs
                               if (committing_[i]->commit())
                               {
                                   any = true;
                                   queue_loads(committing_[i]);
                               }
                           }
                           if (any)
                               changed.store(true, std::memory_order_relaxed);
                       });
        // clear the temporary vector
        committing_.clear();

        // return if changed or busy
        return changed.load(std::memory_order_relaxed) || busy();
    }

    /************************************************************************
     * @brief Throws away all queued work
     ************************************************************************/
    void clear()
    {
        for (Component* c : next_eval_)
            c->evaluation_marker_.store(-1, std::memory_order_relaxed);
        next_eval_.clear();
        for (Net* n : dirty_)
            n->clean();
        dirty_.clear();
        wheel_.clear();
    }

    /************************************************************************
     * @brief Resets the simulation clock to zero
     ************************************************************************/
    void resetTime() { now_ = 0; }
private:
    struct Event
    {
        Component* c;
        std::uint64_t tag;
    };

    /*************************************************************************
     * @brief What one chunk of a parallel pass queued, merged after it ends
     *************************************************************************/
    struct Local
    {
        std::vector<Net*> dirty;                           ///< -> dirty_
        std::vector<Component*> eval;                      ///< -> next_eval_
        std::vector<std::pair<sim_time_t, Event>> delayed; ///< -> wheel_
    };

    /*************************************************************************
     * @brief Which scheduler and chunk the current thread is working for
     * @details
     * Set only while a chunk runs. Keyed by scheduler so that a circuit
     * simulated from inside another one's chunk still uses its own queues.
     *************************************************************************/
    struct Binding
    {
        const Scheduler* owner;
        Local* local;
    };
    // zero initialized, like every thread_local: no owner, no chunk
    static inline thread_local Binding t_binding;

    /*************************************************************************
     * @brief This thread's chunk buffers, or nullptr outside parallel work
     *************************************************************************/
    [[nodiscard]] Local* local() const
    {
        return t_binding.owner == this ? t_binding.local : nullptr;
    }

    void push_dirty(Net* n)
    {
        if (Local* l = local())
            l->dirty.push_back(n);
        else
            dirty_.push_back(n);
    }

    void queue_loads(Net* n)
    {
        for (Component* load : n->outputs())
            schedule_eval(load);
    }

    /*************************************************************************
     * @brief Runs body(begin, end) over [0, n), split across the pool if
     *        the pass is big enough
     * @details
     * Chunks are contiguous and merged in order, so the queues come out in
     * the same order a serial run would give whenever no net or load is
     * shared between chunks. If the pool is busy (another circuit is
     * using it) the work simply runs here.
     *************************************************************************/
    template <typename Body> void for_each_chunk(std::size_t n, Body&& body)
    {
        if (parallel_ && n >= min_batch_)
        {
            ThreadPool& pool = ThreadPool::shared();
            const std::size_t chunks =
                std::min<std::size_t>(n, std::size_t {pool.size()} * 4);
            if (chunks > 1)
            {
                if (locals_.size() < chunks)
                    locals_.resize(chunks);

                const ThreadPool::Job job = [&](std::size_t k) {
                    const Binding saved = t_binding;
                    t_binding = {this, &locals_[k]};
                    try
                    {
                        body(k * n / chunks, (k + 1) * n / chunks);
                    }
                    catch (...)
                    {
                        t_binding = saved;
                        throw;
                    }
                    t_binding = saved;
                };
                if (pool.run(chunks, job))
                {
                    merge_locals(chunks);
                    return;
                }
            }
        }
        body(0, n);
    }

    /*************************************************************************
     * @brief Moves what the chunks queued into the shared queues, in order
     *************************************************************************/
    void merge_locals(std::size_t chunks)
    {
        for (std::size_t k = 0; k < chunks; ++k)
        {
            Local& l = locals_[k];
            dirty_.insert(dirty_.end(), l.dirty.begin(), l.dirty.end());
            next_eval_.insert(next_eval_.end(), l.eval.begin(), l.eval.end());
            for (const auto& [due, e] : l.delayed)
                wheel_[due].push_back(e);
            l.dirty.clear();
            l.eval.clear();
            l.delayed.clear();
        }
    }

    sim_time_t now_ = 0;                             ///< passes run so far
    std::uint64_t evaluations_ = 0;                  ///< work counter
    std::vector<Component*> next_eval_;              ///< next evaluation pass
    std::vector<Component*> current_eval_;           ///< work for step()
    std::vector<Net*> dirty_;                        ///< nets to commit
    std::vector<Net*> committing_;                   ///< work for step()
    std::map<sim_time_t, std::vector<Event>> wheel_; ///< delayed outputs
    std::vector<Local> locals_;                      ///< one per chunk
    bool parallel_ = true;                           ///< use the pool
    std::size_t min_batch_ = K_PARALLEL_MIN_BATCH;   ///< smallest split pass
};
