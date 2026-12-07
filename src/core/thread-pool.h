/*****************************************************************************
 *
 * @file thread-pool.h
 * @author B. Landis
 * @date 2026-12-07
 *
 * @details
 * Defines the ThreadPool class of the simulator.
 * A small fork/join pool used by the Scheduler to evaluate one pass on
 * several cores. The caller of run() works too, so a pool of N threads has
 * N - 1 workers. Jobs are split into numbered chunks that threads pull from
 * a shared counter until none are left; run() returns once all are done.
 *
 * One job runs at a time. A second caller (another circuit on another
 * thread, or a job that itself asks the pool for help) is told the pool is
 * busy and runs its work serially instead, so the pool can never deadlock.
 *
 *****************************************************************************/
#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

/*****************************************************************************
 * @brief ThreadPool Class. Fork/join pool for data parallel passes.
 *****************************************************************************/
class ThreadPool
{
public:
    using Job = std::function<void(std::size_t)>;

    /*************************************************************************
     * @brief Starts the worker threads
     * @param[in] threads Total threads including the caller of run(),
     *                    so 1 (or 0) means no workers at all
     *************************************************************************/
    explicit ThreadPool(unsigned threads)
    {
        const unsigned workers = threads > 1 ? threads - 1 : 0;
        workers_.reserve(workers);
        for (unsigned i = 0; i < workers; ++i)
            workers_.emplace_back([this] { workerLoop(); });
    }

    ~ThreadPool()
    {
        {
            std::lock_guard<std::mutex> lock(m_);
            stop_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : workers_)
            t.join();
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    /*************************************************************************
     * @brief Pool shared by every circuit in the process
     * @details
     * Created on first use with one thread per core, so programs that never
     * simulate a large circuit never start any threads.
     *************************************************************************/
    static ThreadPool& shared()
    {
        static ThreadPool pool(std::max(1u, std::thread::hardware_concurrency()));
        return pool;
    }

    /*************************************************************************
     * @brief Threads that work on a job, including the caller of run()
     *************************************************************************/
    [[nodiscard]] unsigned size() const
    {
        return static_cast<unsigned>(workers_.size()) + 1;
    }

    /*************************************************************************
     * @brief Runs job(0) .. job(chunks - 1) across the pool, then returns
     * @param[in] chunks Number of pieces of work
     * @param[in] job Called once per chunk, possibly on several threads
     * @return false if the pool was busy with another job: nothing was run
     *         and the caller should do the work itself
     * @details
     * An exception thrown by a chunk is rethrown here once every thread
     * has stopped; the remaining chunks may or may not have run.
     *************************************************************************/
    bool run(std::size_t chunks, const Job& job)
    {
        bool expected = false;
        if (!busy_.compare_exchange_strong(expected, true,
                                           std::memory_order_acquire))
            return false;

        if (workers_.empty() || chunks <= 1)
        {
            for (std::size_t i = 0; i < chunks; ++i)
                job(i);
            busy_.store(false, std::memory_order_release);
            return true;
        }

        {
            std::lock_guard<std::mutex> lock(m_);
            job_ = &job;
            chunks_ = chunks;
            next_.store(0, std::memory_order_relaxed);
            active_ = workers_.size();
            error_ = nullptr;
            ++generation_;
        }
        wake_.notify_all();

        drain(job, chunks);

        std::exception_ptr error;
        {
            std::unique_lock<std::mutex> lock(m_);
            done_.wait(lock, [this] { return active_ == 0; });
            job_ = nullptr;
            error = error_;
            error_ = nullptr;
        }
        busy_.store(false, std::memory_order_release);

        if (error)
            std::rethrow_exception(error);
        return true;
    }
private:
    /*************************************************************************
     * @brief Takes chunks off the shared counter until none are left
     *************************************************************************/
    void drain(const Job& job, std::size_t chunks)
    {
        try
        {
            for (std::size_t i = next_.fetch_add(1, std::memory_order_relaxed);
                 i < chunks; i = next_.fetch_add(1, std::memory_order_relaxed))
                job(i);
        }
        catch (...)
        {
            // stop handing out chunks and report the first failure
            next_.store(chunks, std::memory_order_relaxed);
            std::lock_guard<std::mutex> lock(m_);
            if (!error_)
                error_ = std::current_exception();
        }
    }

    /*************************************************************************
     * @brief Body of every worker: wait for a job, help with it, repeat
     *************************************************************************/
    void workerLoop()
    {
        std::uint64_t seen = 0;
        for (;;)
        {
            const Job* job = nullptr;
            std::size_t chunks = 0;
            {
                std::unique_lock<std::mutex> lock(m_);
                wake_.wait(lock,
                           [&] { return stop_ || generation_ != seen; });
                if (stop_)
                    return;
                seen = generation_;
                job = job_;
                chunks = chunks_;
            }

            drain(*job, chunks);

            std::lock_guard<std::mutex> lock(m_);
            if (--active_ == 0)
                done_.notify_one();
        }
    }

    std::vector<std::thread> workers_;
    std::atomic<bool> busy_ {false};      ///< a run() is in progress
    std::atomic<std::size_t> next_ {0};   ///< next chunk to hand out

    std::mutex m_;                        ///< guards everything below
    std::condition_variable wake_;        ///< a job was posted, or stop
    std::condition_variable done_;        ///< the last worker finished
    const Job* job_ = nullptr;            ///< job being run
    std::size_t chunks_ = 0;              ///< its chunk count
    std::size_t active_ = 0;              ///< workers still on this job
    std::uint64_t generation_ = 0;        ///< bumped for every job
    std::exception_ptr error_;            ///< first exception from a chunk
    bool stop_ = false;                   ///< destructor is running
};
