#include "bbcore/concurrency/ThreadPool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

using bbcore::ThreadPool;

TEST(ThreadPoolTest, SubmitReturnsResults) {
    ThreadPool pool(2);

    std::future<int> sum = pool.submit([](int a, int b) { return a + b; }, 2, 3);
    EXPECT_EQ(sum.get(), 5);

    std::atomic<int> counter(0);
    std::future<void> voidResult = pool.submit([&counter]() { counter.fetch_add(1); });
    voidResult.get();
    EXPECT_EQ(counter.load(), 1);
}

TEST(ThreadPoolTest, DefaultConstructorCreatesWorkers) {
    ThreadPool pool;
    EXPECT_GE(pool.threadCount(), 1u);

    std::future<int> result = pool.submit([]() { return 42; });
    EXPECT_EQ(result.get(), 42);
}

TEST(ThreadPoolTest, RunsAllSubmittedTasks) {
    ThreadPool pool(4);
    constexpr int kTasks = 100;
    std::atomic<int> completed(0);
    std::vector<std::future<int>> futures;
    futures.reserve(kTasks);

    for (int i = 0; i < kTasks; ++i) {
        futures.push_back(pool.submit([&completed, i]() {
            completed.fetch_add(1, std::memory_order_relaxed);
            return i;
        }));
    }

    int total = 0;
    for (auto& future : futures) {
        total += future.get();
    }
    EXPECT_EQ(completed.load(), kTasks);
    EXPECT_EQ(total, (kTasks - 1) * kTasks / 2);
}

TEST(ThreadPoolTest, ExceptionPropagatesToFuture) {
    ThreadPool pool(1);
    std::future<int> failing = pool.submit([]() -> int { throw std::runtime_error("boom"); });
    EXPECT_THROW(failing.get(), std::runtime_error);

    // The worker must stay usable after a task throws.
    std::future<int> next = pool.submit([]() { return 7; });
    EXPECT_EQ(next.get(), 7);
}

TEST(ThreadPoolTest, ShutdownDrainsQueuedTasks) {
    std::atomic<int> completed(0);
    constexpr int kTasks = 5;
    {
        ThreadPool pool(1);
        for (int i = 0; i < kTasks; ++i) {
            pool.submit([&completed]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                completed.fetch_add(1, std::memory_order_relaxed);
            });
        }
        EXPECT_GT(pool.pendingTasks(), 0u);
    }
    EXPECT_EQ(completed.load(), kTasks);
}

TEST(ThreadPoolTest, ShutdownRejectsNewTasks) {
    ThreadPool pool(1);
    pool.shutdown();
    EXPECT_THROW(pool.submit([]() { return 1; }), std::runtime_error);
    pool.shutdown();  // idempotent
}

TEST(ThreadPoolTest, ConcurrentShutdownWaitsForJoin) {
    ThreadPool pool(2);
    std::mutex mutex;
    std::condition_variable cv;
    int startedCount = 0;
    bool release = false;
    std::atomic<int> completed(0);

    auto blockingTask = [&]() {
        std::unique_lock<std::mutex> lock(mutex);
        ++startedCount;
        cv.notify_all();
        cv.wait(lock, [&]() { return release; });
        completed.fetch_add(1, std::memory_order_relaxed);
    };

    pool.submit(blockingTask);
    pool.submit(blockingTask);
    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&]() { return startedCount == 2; });
    }

    std::atomic<bool> firstShutdownReturned(false);
    std::thread first([&]() {
        pool.shutdown();
        firstShutdownReturned.store(true, std::memory_order_release);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(firstShutdownReturned.load(std::memory_order_acquire));

    std::atomic<bool> secondShutdownReturned(false);
    std::thread second([&]() {
        pool.shutdown();
        secondShutdownReturned.store(true, std::memory_order_release);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_FALSE(secondShutdownReturned.load(std::memory_order_acquire));

    {
        std::lock_guard<std::mutex> lock(mutex);
        release = true;
    }
    cv.notify_all();

    first.join();
    second.join();
    EXPECT_TRUE(firstShutdownReturned.load(std::memory_order_acquire));
    EXPECT_TRUE(secondShutdownReturned.load(std::memory_order_acquire));
    EXPECT_EQ(completed.load(), 2);
}

TEST(ThreadPoolTest, SubmitRacingShutdownNeverLosesAcceptedTasks) {
    ThreadPool pool(2);
    std::atomic<int> accepted(0);
    std::atomic<int> completed(0);
    std::atomic<bool> stopSubmitting(false);
    std::atomic<bool> firstSubmitted(false);

    std::thread producer([&]() {
        while (!stopSubmitting.load(std::memory_order_acquire)) {
            try {
                pool.submit([&completed]() {
                    completed.fetch_add(1, std::memory_order_relaxed);
                });
                accepted.fetch_add(1, std::memory_order_relaxed);
                firstSubmitted.store(true, std::memory_order_release);
            } catch (const std::runtime_error&) {
                // Shutdown won the race: the task was rejected, not lost.
                return;
            }
        }
    });

    // Wait until at least one task was accepted so the race below is real even
    // on a heavily loaded machine.
    while (!firstSubmitted.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    pool.shutdown();
    stopSubmitting.store(true, std::memory_order_release);
    producer.join();

    // Every accepted task must run before shutdown() returns.
    EXPECT_EQ(completed.load(), accepted.load());
    EXPECT_GT(accepted.load(), 0);
}

TEST(ThreadPoolTest, ConcurrentSubmitFromMultipleProducers) {
    ThreadPool pool(4);
    // static constexpr: MSVC C3493 rejects capturing a plain constexpr local
    // without a default capture mode.
    static constexpr int kProducers = 4;
    static constexpr int kTasksPerProducer = 25;
    std::atomic<int> sum(0);

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&pool, &sum, p]() {
            std::vector<std::future<int>> futures;
            for (int i = 0; i < kTasksPerProducer; ++i) {
                futures.push_back(pool.submit([p, i]() { return p * 100 + i; }));
            }
            int local = 0;
            for (auto& future : futures) {
                local += future.get();
            }
            sum.fetch_add(local, std::memory_order_relaxed);
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }

    int expected = 0;
    for (int p = 0; p < kProducers; ++p) {
        for (int i = 0; i < kTasksPerProducer; ++i) {
            expected += p * 100 + i;
        }
    }
    EXPECT_EQ(sum.load(), expected);
}
