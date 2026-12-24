#pragma once

// CondVar.hpp — condition variable companion to std::mutex / std::unique_lock
// with predicate, timed, and StopToken-aware wait overloads.

#include "bbcore/CompilerFeatures.hpp"
#include "bbcore/concurrency/StopToken.hpp"

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace bbcore {

// Rust/C++-style condition variable. Pairs with std::mutex through
// std::unique_lock<std::mutex>; not copyable or movable, and must outlive
// every thread that waits on it.
class CondVar {
public:
    CondVar() = default;
    CondVar(const CondVar&) = delete;
    CondVar& operator=(const CondVar&) = delete;
    CondVar(CondVar&&) = delete;
    CondVar& operator=(CondVar&&) = delete;

    void notifyOne() noexcept { m_cv.notify_one(); }
    void notifyAll() noexcept { m_cv.notify_all(); }

    void wait(std::unique_lock<std::mutex>& lock) { m_cv.wait(lock); }

    template <typename Predicate>
    void wait(std::unique_lock<std::mutex>& lock, Predicate predicate) {
        m_cv.wait(lock, predicate);
    }

    // Waits until `predicate` holds or `token` requests stop. Returns true when
    // the predicate is satisfied; false when woken only because of stop.
    //
    // Stop callbacks do not run under the caller's user mutex, so a requestStop
    // that lands between the predicate check and blocking on m_cv can miss the
    // notify. To stay safe without taking the user lock inside the callback,
    // token-aware waits re-check at a bounded interval (~10ms) until the
    // predicate holds, stop is requested, or the user deadline expires.
    template <typename Predicate>
    bool wait(std::unique_lock<std::mutex>& lock, Predicate predicate, const StopToken& token) {
        if (token.stopRequested()) {
            return predicate();
        }
        if (!token.stopPossible()) {
            m_cv.wait(lock, predicate);
            return true;
        }
        StopCallback<Wakeup> callback(token, Wakeup{this});
        const auto recheck = std::chrono::milliseconds(10);
        while (!predicate() && !token.stopRequested()) {
            m_cv.wait_for(lock, recheck, [&predicate, &token]() {
                return predicate() || token.stopRequested();
            });
        }
        return predicate();
    }

    template <typename Rep, typename Period, typename Predicate>
    bool waitFor(std::unique_lock<std::mutex>& lock,
                 const std::chrono::duration<Rep, Period>& relTime,
                 Predicate predicate) {
        return m_cv.wait_for(lock, relTime, predicate);
    }

    template <typename Clock, typename Duration, typename Predicate>
    bool waitUntil(std::unique_lock<std::mutex>& lock,
                   const std::chrono::time_point<Clock, Duration>& absTime,
                   Predicate predicate) {
        return m_cv.wait_until(lock, absTime, predicate);
    }

    // Timed waits that also observe `token`; return true only when the
    // predicate is satisfied.
    template <typename Rep, typename Period, typename Predicate>
    bool waitFor(std::unique_lock<std::mutex>& lock,
                 const std::chrono::duration<Rep, Period>& relTime,
                 Predicate predicate,
                 const StopToken& token) {
        if (token.stopRequested()) {
            return predicate();
        }
        if (!token.stopPossible()) {
            return m_cv.wait_for(lock, relTime, predicate);
        }
        StopCallback<Wakeup> callback(token, Wakeup{this});
        const auto recheck = std::chrono::milliseconds(10);
        const auto deadline = std::chrono::steady_clock::now() + relTime;
        while (!predicate() && !token.stopRequested()) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline) {
                break;
            }
            const auto recheckDeadline = now + recheck;
            if (recheckDeadline < deadline) {
                m_cv.wait_until(lock, recheckDeadline, [&predicate, &token]() {
                    return predicate() || token.stopRequested();
                });
            } else {
                m_cv.wait_until(lock, deadline, [&predicate, &token]() {
                    return predicate() || token.stopRequested();
                });
            }
        }
        return predicate();
    }

    template <typename Clock, typename Duration, typename Predicate>
    bool waitUntil(std::unique_lock<std::mutex>& lock,
                   const std::chrono::time_point<Clock, Duration>& absTime,
                   Predicate predicate,
                   const StopToken& token) {
        if (token.stopRequested()) {
            return predicate();
        }
        if (!token.stopPossible()) {
            return m_cv.wait_until(lock, absTime, predicate);
        }
        StopCallback<Wakeup> callback(token, Wakeup{this});
        const auto recheck = std::chrono::milliseconds(10);
        while (!predicate() && !token.stopRequested()) {
            if (Clock::now() >= absTime) {
                break;
            }
            const auto recheckDeadline = Clock::now() + recheck;
            if (recheckDeadline < absTime) {
                m_cv.wait_until(lock, recheckDeadline, [&predicate, &token]() {
                    return predicate() || token.stopRequested();
                });
            } else {
                m_cv.wait_until(lock, absTime, [&predicate, &token]() {
                    return predicate() || token.stopRequested();
                });
            }
        }
        return predicate();
    }

private:
    // Stop callbacks run without the waiter's user mutex held (they must never
    // acquire it, to avoid deadlocking with a thread already holding the mutex
    // or joining the callback). notifyAll() is only a fast wakeup; correctness
    // comes from the bounded recheck loop in token-aware waits.
    struct Wakeup {
        CondVar* var;
        void operator()() const { var->notifyAll(); }
    };

    std::condition_variable m_cv;
};

}  // namespace bbcore
