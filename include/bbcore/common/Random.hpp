#pragma once

// Random.hpp — seeded PRNG wrapper (std::mt19937_64) with uniform integers,
// doubles, booleans, byte filling, and shuffling.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace bbcore {
namespace common {

class Random {
public:
    // Seeds from std::random_device mixed with the steady clock so two
    // default-constructed generators in one process do not share a stream.
    Random() : m_engine(seedFromEntropy()) {}

    explicit Random(std::uint64_t seed) : m_engine(seed) {}

    std::uint64_t nextU64() { return m_engine(); }

    std::uint32_t nextU32() { return static_cast<std::uint32_t>(m_engine() >> 32); }

    // Uniform in [0, bound); returns 0 when bound is 0. Rejection sampling
    // keeps the distribution identical across standard libraries.
    std::uint64_t nextBelow(std::uint64_t bound) {
        if (bound == 0) {
            return 0;
        }
        const std::uint64_t threshold = (0u - bound) % bound;
        for (;;) {
            const std::uint64_t value = m_engine();
            if (value >= threshold) {
                return value % bound;
            }
        }
    }

    // Uniform in [low, high] inclusive; requires low <= high. The full int64
    // range is supported. Offsets are computed in unsigned arithmetic so wide
    // ranges cannot overflow.
    std::int64_t nextInt(std::int64_t low, std::int64_t high) {
        const std::uint64_t span =
            static_cast<std::uint64_t>(high) - static_cast<std::uint64_t>(low) + 1u;
        if (span == 0u) {
            // [INT64_MIN, INT64_MAX]: every 64-bit pattern maps to a valid
            // result, so use the raw engine output as the offset.
            return static_cast<std::int64_t>(static_cast<std::uint64_t>(low) + m_engine());
        }
        return static_cast<std::int64_t>(static_cast<std::uint64_t>(low) + nextBelow(span));
    }

    // Uniform in [0, 1) with 53 bits of precision.
    double nextDouble() {
        return static_cast<double>(m_engine() >> 11) * (1.0 / 9007199254740992.0);
    }

    bool nextBool() { return (m_engine() & 1u) != 0; }

    // Fills `size` bytes at `data` with pseudo-random bytes.
    void fillBytes(void* data, std::size_t size) {
        unsigned char* out = static_cast<unsigned char*>(data);
        while (size >= 8) {
            const std::uint64_t value = m_engine();
            std::memcpy(out, &value, 8);
            out += 8;
            size -= 8;
        }
        if (size > 0) {
            const std::uint64_t value = m_engine();
            std::memcpy(out, &value, size);
        }
    }

    std::string bytes(std::size_t size) {
        std::string out(size, '\0');
        if (size > 0) {
            fillBytes(&out[0], size);
        }
        return out;
    }

    // Fisher-Yates shuffle.
    template <typename RandomAccessIterator>
    void shuffle(RandomAccessIterator first, RandomAccessIterator last) {
        const auto count = last - first;
        for (auto remaining = count; remaining > 1; --remaining) {
            const auto index =
                static_cast<decltype(count)>(nextBelow(static_cast<std::uint64_t>(remaining)));
            std::iter_swap(first + (remaining - 1), first + index);
        }
    }

    template <typename T>
    void shuffle(std::vector<T>& items) {
        shuffle(items.begin(), items.end());
    }

private:
    static std::uint64_t seedFromEntropy() {
        std::random_device device;
        const std::uint64_t high = static_cast<std::uint64_t>(device());
        const std::uint64_t low = static_cast<std::uint64_t>(device());
        const std::uint64_t now = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        return (high << 32) ^ low ^ now;
    }

    std::mt19937_64 m_engine;
};

}  // namespace common
}  // namespace bbcore
