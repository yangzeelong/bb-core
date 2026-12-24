#include "bbcore/concurrency/CondVar.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

using bbcore::CondVar;
using bbcore::StopSource;
using bbcore::StopToken;

TEST(CondVarTest, BasicWaitAndNotify) {
    std::mutex mutex;
    CondVar cv;
    bool ready = false;
    bool processed = false;
    std::atomic<bool> workerWaiting(false);

    std::thread worker([&]() {
        std::unique_lock<std::mutex> lock(mutex);
        workerWaiting.store(true, std::memory_order_release);
        cv.notifyAll();
        cv.wait(lock, [&]() { return ready; });
        processed = true;
        lock.unlock();
        cv.notifyAll();
    });

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&]() { return workerWaiting.load(std::memory_order_acquire); });
        ready = true;
    }
    cv.notifyOne();

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&]() { return processed; });
    }
    worker.join();
    EXPECT_TRUE(processed);
}

TEST(CondVarTest, PredicateAndTimeout) {
    std::mutex mutex;
    CondVar cv;
    bool flag = false;

    std::unique_lock<std::mutex> lock(mutex);
    EXPECT_FALSE(cv.waitFor(lock, std::chrono::milliseconds(20), [&]() { return flag; }));
    EXPECT_FALSE(cv.waitUntil(lock, std::chrono::steady_clock::now() + std::chrono::milliseconds(20),
                             [&]() { return flag; }));

    flag = true;
    const auto begin = std::chrono::steady_clock::now();
    EXPECT_TRUE(cv.waitFor(lock, std::chrono::seconds(5), [&]() { return flag; }));
    EXPECT_TRUE(cv.waitUntil(lock, std::chrono::steady_clock::now() + std::chrono::seconds(5),
                            [&]() { return flag; }));
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    EXPECT_LT(elapsed, std::chrono::seconds(1));
}

TEST(CondVarTest, NotifyAllWakesEveryWaiter) {
    constexpr int kWaiters = 4;
    std::mutex mutex;
    CondVar cv;
    int arrived = 0;
    bool release = false;
    std::atomic<int> done(0);

    std::vector<std::thread> threads;
    for (int i = 0; i < kWaiters; ++i) {
        threads.emplace_back([&]() {
            std::unique_lock<std::mutex> lock(mutex);
            ++arrived;
            cv.notifyAll();
            cv.wait(lock, [&]() { return release; });
            done.fetch_add(1, std::memory_order_relaxed);
        });
    }

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&]() { return arrived == kWaiters; });
        release = true;
    }
    cv.notifyAll();

    for (auto& thread : threads) {
        thread.join();
    }
    EXPECT_EQ(done.load(), kWaiters);
}

TEST(CondVarTest, StopTokenCancelsBlockingWait) {
    std::mutex mutex;
    CondVar cv;
    bool predicate = false;
    StopSource source;

    std::atomic<bool> waiterStarted(false);
    bool satisfied = true;

    std::thread worker([&]() {
        std::unique_lock<std::mutex> lock(mutex);
        waiterStarted.store(true, std::memory_order_release);
        satisfied = cv.wait(lock, [&]() { return predicate; }, source.getToken());
    });

    while (!waiterStarted.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(source.requestStop());

    worker.join();
    EXPECT_FALSE(satisfied);
}

TEST(CondVarTest, StopTokenCancelsTimedWait) {
    std::mutex mutex;
    CondVar cv;
    StopSource source;

    std::thread stopper([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        source.requestStop();
    });

    std::unique_lock<std::mutex> lock(mutex);
    const auto begin = std::chrono::steady_clock::now();
    const bool satisfied = cv.waitFor(lock, std::chrono::seconds(5), []() { return false; },
                                      source.getToken());
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    lock.unlock();

    stopper.join();
    EXPECT_FALSE(satisfied);
    EXPECT_LT(elapsed, std::chrono::seconds(2));
}

TEST(CondVarTest, StopTokenWaitWithoutTimeoutObservesStop) {
    std::mutex mutex;
    CondVar cv;
    StopSource source;
    std::atomic<bool> waiting(false);
    bool satisfied = true;

    std::thread worker([&]() {
        std::unique_lock<std::mutex> lock(mutex);
        waiting.store(true, std::memory_order_release);
        satisfied = cv.wait(lock, []() { return false; }, source.getToken());
    });

    while (!waiting.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    source.requestStop();

    const auto begin = std::chrono::steady_clock::now();
    worker.join();
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    EXPECT_FALSE(satisfied);
    EXPECT_LT(elapsed, std::chrono::seconds(1));
}

TEST(CondVarTest, StopTokenWaitRaceStress) {
    constexpr int kRounds = 200;
    for (int round = 0; round < kRounds; ++round) {
        std::mutex mutex;
        CondVar cv;
        StopSource source;
        std::atomic<bool> started(false);
        bool satisfied = true;

        std::thread worker([&]() {
            std::unique_lock<std::mutex> lock(mutex);
            started.store(true, std::memory_order_release);
            satisfied = cv.wait(lock, []() { return false; }, source.getToken());
        });

        while (!started.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        // Vary the delay so requestStop lands both before and after the waiter
        // blocks on the condition variable.
        if (round % 8 != 0) {
            std::this_thread::sleep_for(std::chrono::microseconds(250 * (round % 8)));
        }
        source.requestStop();

        const auto begin = std::chrono::steady_clock::now();
        worker.join();
        const auto elapsed = std::chrono::steady_clock::now() - begin;
        EXPECT_FALSE(satisfied);
        EXPECT_LT(elapsed, std::chrono::seconds(1));
    }
}

TEST(CondVarTest, StopTokenAlreadyTriggeredReturnsImmediately) {
    std::mutex mutex;
    CondVar cv;
    StopSource source;
    source.requestStop();

    std::unique_lock<std::mutex> lock(mutex);
    int counter = 0;
    EXPECT_FALSE(cv.wait(lock, [&]() { return counter > 0; }, source.getToken()));
    EXPECT_TRUE(cv.wait(lock, [&]() { return counter == 0; }, source.getToken()));
}

TEST(CondVarTest, StopTokenNotPossibleWaitsNormally) {
    std::mutex mutex;
    CondVar cv;
    bool ready = false;

    std::thread notifier([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::lock_guard<std::mutex> guard(mutex);
        ready = true;
        cv.notifyAll();
    });

    std::unique_lock<std::mutex> lock(mutex);
    EXPECT_TRUE(cv.wait(lock, [&]() { return ready; }, StopToken()));
    lock.unlock();
    notifier.join();
}
