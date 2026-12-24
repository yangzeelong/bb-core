#pragma once

// Channel.hpp — bounded/unbounded multi-producer multi-consumer channel with
// blocking, non-blocking, and timed send/recv plus close semantics.

#include "bbcore/stdx/Optional.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <utility>

namespace bbcore {

// Thread-safe FIFO channel. `capacity == 0` means unbounded; any positive
// capacity makes senders block until a slot frees up. close() is sticky:
// blocked senders fail, blocked receivers wake, and receivers still drain
// items that were queued before close before recv returns nullOpt.
//
// The channel must outlive every thread blocked on it: close() and join all
// senders/receivers before destroying it, otherwise the waiters touch a
// destroyed mutex/queue.
template <typename T>
class Channel {
public:
    explicit Channel(std::size_t capacity = 0) : m_capacity(capacity) {}

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    Channel(Channel&&) = delete;
    Channel& operator=(Channel&&) = delete;

    // Blocks until the value is queued or the channel is closed. Returns false
    // if the channel was closed before the value could be sent.
    bool send(const T& value) { return sendImpl(value); }
    bool send(T&& value) { return sendImpl(std::move(value)); }

    // Returns false when the channel is full or closed.
    bool trySend(const T& value) { return trySendImpl(value); }
    bool trySend(T&& value) { return trySendImpl(std::move(value)); }

    // Returns false on timeout or when the channel is closed.
    template <typename Rep, typename Period>
    bool sendFor(const T& value, const std::chrono::duration<Rep, Period>& timeout) {
        return sendForImpl(value, timeout);
    }
    template <typename Rep, typename Period>
    bool sendFor(T&& value, const std::chrono::duration<Rep, Period>& timeout) {
        return sendForImpl(std::move(value), timeout);
    }
    template <typename Clock, typename Duration>
    bool sendUntil(const T& value, const std::chrono::time_point<Clock, Duration>& deadline) {
        return sendUntilImpl(value, deadline);
    }
    template <typename Clock, typename Duration>
    bool sendUntil(T&& value, const std::chrono::time_point<Clock, Duration>& deadline) {
        return sendUntilImpl(std::move(value), deadline);
    }

    // Blocks until a value is available or the channel is closed and drained.
    // Returns nullOpt when the channel is closed and empty.
    Optional<T> recv() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_notEmpty.wait(lock, [this]() { return m_closed || !m_queue.empty(); });
        return popLocked(lock);
    }

    // Returns nullOpt when the channel is empty or closed and empty.
    Optional<T> tryRecv() {
        std::unique_lock<std::mutex> lock(m_mutex);
        return popLocked(lock);
    }

    // Returns nullOpt on timeout or when the channel is closed and empty.
    template <typename Rep, typename Period>
    Optional<T> recvFor(const std::chrono::duration<Rep, Period>& timeout) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (!m_notEmpty.wait_for(lock, timeout, [this]() { return m_closed || !m_queue.empty(); })) {
            return nullOpt;
        }
        return popLocked(lock);
    }
    template <typename Clock, typename Duration>
    Optional<T> recvUntil(const std::chrono::time_point<Clock, Duration>& deadline) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (!m_notEmpty.wait_until(lock, deadline, [this]() { return m_closed || !m_queue.empty(); })) {
            return nullOpt;
        }
        return popLocked(lock);
    }

    // Closes the channel and wakes everyone blocked on it. Returns false if it
    // was already closed.
    bool close() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_closed) {
                return false;
            }
            m_closed = true;
        }
        m_notEmpty.notify_all();
        m_notFull.notify_all();
        return true;
    }

    bool isClosed() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_closed;
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size();
    }

    std::size_t capacity() const noexcept { return m_capacity; }

private:
    template <typename U>
    bool sendImpl(U&& value) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (m_capacity > 0) {
            m_notFull.wait(lock, [this]() { return m_closed || m_queue.size() < m_capacity; });
        }
        if (m_closed) {
            return false;
        }
        m_queue.push_back(std::forward<U>(value));
        lock.unlock();
        m_notEmpty.notify_one();
        return true;
    }

    template <typename U>
    bool trySendImpl(U&& value) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_closed || (m_capacity > 0 && m_queue.size() >= m_capacity)) {
                return false;
            }
            m_queue.push_back(std::forward<U>(value));
        }
        m_notEmpty.notify_one();
        return true;
    }

    template <typename U, typename Rep, typename Period>
    bool sendForImpl(U&& value, const std::chrono::duration<Rep, Period>& timeout) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (m_capacity > 0) {
            const bool ready = m_notFull.wait_for(lock, timeout, [this]() {
                return m_closed || m_queue.size() < m_capacity;
            });
            if (!ready) {
                return false;
            }
        }
        if (m_closed) {
            return false;
        }
        m_queue.push_back(std::forward<U>(value));
        lock.unlock();
        m_notEmpty.notify_one();
        return true;
    }

    template <typename U, typename Clock, typename Duration>
    bool sendUntilImpl(U&& value, const std::chrono::time_point<Clock, Duration>& deadline) {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (m_capacity > 0) {
            const bool ready = m_notFull.wait_until(lock, deadline, [this]() {
                return m_closed || m_queue.size() < m_capacity;
            });
            if (!ready) {
                return false;
            }
        }
        if (m_closed) {
            return false;
        }
        m_queue.push_back(std::forward<U>(value));
        lock.unlock();
        m_notEmpty.notify_one();
        return true;
    }

    Optional<T> popLocked(std::unique_lock<std::mutex>& lock) {
        if (m_queue.empty()) {
            return nullOpt;
        }
        Optional<T> result(std::move(m_queue.front()));
        m_queue.pop_front();
        lock.unlock();
        m_notFull.notify_one();
        return result;
    }

    mutable std::mutex m_mutex;
    std::condition_variable m_notEmpty;
    std::condition_variable m_notFull;
    std::deque<T> m_queue;
    std::size_t m_capacity;
    bool m_closed = false;
};

}  // namespace bbcore
