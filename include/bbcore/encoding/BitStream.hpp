#pragma once

// BitStream.hpp — MSB-first bit packing. BitWriter appends the low `count`
// bits of a value (most significant of those bits first) and BitReader reads
// them back with bounds checking.

#include "bbcore/stdx/Result.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace bbcore {
namespace encoding {

class BitWriter {
public:
    BitWriter() : m_bytes(), m_bitLength(0) {}

    // Writes the low `count` bits of `value`, most significant bit first.
    // Throws std::invalid_argument when `count > 64`. `count == 0` is a no-op.
    void writeBits(std::uint64_t value, std::size_t count) {
        if (count > 64) {
            throw std::invalid_argument("BitWriter::writeBits: count must be <= 64");
        }
        for (std::size_t i = count; i > 0; --i) {
            const std::uint8_t bit =
                static_cast<std::uint8_t>((value >> static_cast<unsigned int>(i - 1)) & 1u);
            const std::size_t bitIndex = m_bitLength;
            if ((bitIndex & 7u) == 0u) {
                m_bytes.push_back(0u);
            }
            if (bit != 0u) {
                m_bytes.back() = static_cast<std::uint8_t>(
                    m_bytes.back() | (1u << static_cast<unsigned int>(7u - (bitIndex & 7u))));
            }
            ++m_bitLength;
        }
    }

    void writeBit(bool value) { writeBits(value ? 1u : 0u, 1); }

    // Pads the current partial byte with zero bits up to the next byte
    // boundary. `bitSize()` includes the padding afterwards.
    void alignToByte() {
        if ((m_bitLength & 7u) != 0u) {
            m_bitLength = (m_bitLength + 7u) & ~static_cast<std::size_t>(7u);
        }
    }

    const std::vector<std::uint8_t>& bytes() const noexcept { return m_bytes; }
    std::size_t size() const noexcept { return m_bytes.size(); }
    // Number of bits in the stream, including alignment padding.
    std::size_t bitSize() const noexcept { return m_bitLength; }
    void reset() noexcept {
        m_bytes.clear();
        m_bitLength = 0;
    }

private:
    std::vector<std::uint8_t> m_bytes;
    std::size_t m_bitLength;
};

// Non-owning bit reader. Constructors taking pointers or references do not
// copy the buffer; keep the source alive while reading.
class BitReader {
public:
    BitReader(const std::uint8_t* data, std::size_t byteSize, std::size_t bitSize)
        : m_data(data),
          m_bitSize(bitSize > byteSize * 8u ? byteSize * 8u : bitSize),
          m_pos(0) {}

    BitReader(const std::uint8_t* data, std::size_t byteSize)
        : m_data(data), m_bitSize(byteSize * 8u), m_pos(0) {}

    explicit BitReader(const std::vector<std::uint8_t>& bytes)
        : m_data(bytes.empty() ? nullptr : bytes.data()),
          m_bitSize(bytes.size() * 8u),
          m_pos(0) {}

    explicit BitReader(const BitWriter& writer)
        : m_data(writer.bytes().empty() ? nullptr : writer.bytes().data()),
          m_bitSize(writer.bitSize()),
          m_pos(0) {}

    std::size_t position() const noexcept { return m_pos; }
    std::size_t bitSize() const noexcept { return m_bitSize; }
    std::size_t remainingBits() const noexcept { return m_bitSize - m_pos; }
    bool empty() const noexcept { return m_pos >= m_bitSize; }

    // Reads `count` bits into the low bits of the result. Fails when
    // `count > 64` or fewer than `count` bits remain.
    Result<std::uint64_t, std::string> readBits(std::size_t count) {
        if (count > 64) {
            return Result<std::uint64_t, std::string>::Err(
                "BitReader::readBits: count must be <= 64");
        }
        if (count > remainingBits()) {
            return Result<std::uint64_t, std::string>::Err(
                "BitReader: unexpected end of bit stream");
        }
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t bitIndex = m_pos;
            const std::uint8_t byte = m_data[bitIndex >> 3];
            const std::uint8_t bit = static_cast<std::uint8_t>(
                (byte >> static_cast<unsigned int>(7u - (bitIndex & 7u))) & 1u);
            value = (value << 1) | static_cast<std::uint64_t>(bit);
            ++m_pos;
        }
        return Result<std::uint64_t, std::string>::Ok(value);
    }

    Result<bool, std::string> readBit() {
        if (remainingBits() < 1u) {
            return Result<bool, std::string>::Err("BitReader: unexpected end of bit stream");
        }
        const std::size_t bitIndex = m_pos;
        ++m_pos;
        const std::uint8_t byte = m_data[bitIndex >> 3];
        return Result<bool, std::string>::Ok(
            ((byte >> static_cast<unsigned int>(7u - (bitIndex & 7u))) & 1u) != 0u);
    }

    // Discards the remaining bits of the current partial byte. Clamps to the
    // end of the stream when the padding reaches past the last readable bit.
    void alignToByte() noexcept {
        if ((m_pos & 7u) != 0u) {
            m_pos = (m_pos + 7u) & ~static_cast<std::size_t>(7u);
            if (m_pos > m_bitSize) {
                m_pos = m_bitSize;
            }
        }
    }

private:
    const std::uint8_t* m_data;
    std::size_t m_bitSize;
    std::size_t m_pos;
};

}  // namespace encoding
}  // namespace bbcore
