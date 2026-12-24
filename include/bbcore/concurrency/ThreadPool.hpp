#pragma once

// ThreadPool.hpp — fixed-size worker pool with future-returning submit and a
// draining shutdown.

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace bbcore {

// Fixed-size pool of worker threads. Results are delivered through
// std::future; exceptions thrown by a task are captured into its future.
// shutdown() (and the destructor) stops accepting new tasks, drains tasks that
// are already queued, and joins every worker. Do not call shutdown() from a
// task running on the same pool. A task that blocks forever also blocks
// shutdown() and the destructor, so tasks must be able to finish.
class ThreadPool {
public:
    // 0 selects std::thread::hardware_concurrency(), falling back to 1.
    explicit ThreadPool(std::size_t threadCount = 0) : m_threadCount(resolveCount(threadCount)) {
        try {
            m_workers.reserve(m_threadCount);
            for (std::size_t i = 0; i < m_threadCount; ++i) {
                m_workers.emplace_back(&ThreadPool::workerLoop, this);
            }
        } catch (...) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_stopping = true;
            }
            m_cv.notify_all();
            for (auto& worker : m_workers) {
                if (worker.joinable()) {
                    worker.join();
                }
            }
            throw;
        }
    }

    ~ThreadPool() { shutdown(); }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    // Queues `fn(args...)` on a worker and returns a future for its result.
    // Throws std::runtime_error if the pool has been shut down.
    template <typename Fn, typename... Args>
    std::future<typename std::result_of<Fn(Args...)>::type> submit(Fn&& fn, Args&&... args) {
        using Result = typename std::result_of<Fn(Args...)>::type;
        auto task = std::make_shared<std::packaged_task<Result()>>(
            std::bind(std::forward<Fn>(fn), std::forward<Args>(args)...));
        std::future<Result> future = task->get_future();
        enqueue(std::function<void()>([task]() { (*task)(); }));
        return future;
    }

    // Stops accepting tasks, lets queued tasks run, and joins all workers.
    // Safe to call more than once, including concurrently: callers serialize
    // on an internal shutdown mutex, so a second caller blocks until the first
    // has finished joining every worker.
    void shutdown() {
        std::lock_guard<std::mutex> shutdownLock(m_shutdownMutex);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
        }
        m_cv.notify_all();

        std::vector<std::thread> workers;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            workers.swap(m_workers);
        }
        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }

    std::size_t threadCount() const noexcept { return m_threadCount; }

    std::size_t pendingTasks() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_tasks.size();
    }

private:
    static std::size_t resolveCount(std::size_t requested) {
        if (requested > 0) {
            return requested;
        }
        const unsigned int hardware = std::thread::hardware_concurrency();
        return hardware > 0 ? static_cast<std::size_t>(hardware) : 1;
    }

    void enqueue(std::function<void()> task) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_stopping) {
                throw std::runtime_error("ThreadPool is shut down");
            }
            m_tasks.push(std::move(task));
        }
        m_cv.notify_one();
    }

    void workerLoop() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait(lock, [this]() { return m_stopping || !m_tasks.empty(); });
                if (m_stopping && m_tasks.empty()) {
                    return;
                }
                task = std::move(m_tasks.front());
                m_tasks.pop();
            }
            // packaged_task stores any exception into the associated future.
            task();
        }
    }

    std::mutex m_shutdownMutex;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::queue<std::function<void()>> m_tasks;
    std::vector<std::thread> m_workers;
    std::size_t m_threadCount;
    bool m_stopping = false;
};

}  // namespace bbcore
