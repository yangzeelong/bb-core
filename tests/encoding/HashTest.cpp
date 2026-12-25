#include "bbcore/encoding/Hash.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <unordered_map>

using namespace bbcore::encoding;

namespace {

struct PairKey {
    int a;
    std::string b;

    bool operator==(const PairKey& rhs) const { return a == rhs.a && b == rhs.b; }
};

struct PairKeyHash {
    std::size_t operator()(const PairKey& k) const {
        std::size_t seed = 0;
        hashCombine(seed, k.a);
        hashCombine(seed, k.b);
        return seed;
    }
};

}  // namespace

TEST(HashTest, Fnv1aStandardVectors) {
    EXPECT_EQ(fnv1a32(""), 0x811c9dc5u);
    EXPECT_EQ(fnv1a32("a"), 0xe40c292cu);
    EXPECT_EQ(fnv1a32("foobar"), 0xbf9cf968u);

    EXPECT_EQ(fnv1a64(""), 0xcbf29ce484222325ULL);
    EXPECT_EQ(fnv1a64("a"), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(fnv1a64("foobar"), 0x85944171f73967e8ULL);
}

TEST(HashTest, Crc32CheckValueAndIncremental) {
    // Standard IEEE 802.3 CRC-32 check value for "123456789" is 0xCBF43926.
    EXPECT_EQ(crc32("123456789"), 0xCBF43926u);
    EXPECT_EQ(crc32(""), 0x00000000u);

    std::uint32_t partial = crc32Update(0u, "1234", 4);
    std::uint32_t combined = crc32Update(partial, "56789", 5);
    EXPECT_EQ(combined, 0xCBF43926u);
}

TEST(HashTest, Crc32CCheckValueAndIncremental) {
    // Castagnoli CRC-32C check value for "123456789" is 0xE3069283.
    EXPECT_EQ(crc32c("123456789"), 0xE3069283u);
    EXPECT_EQ(crc32c(""), 0x00000000u);

    std::uint32_t partial = crc32cUpdate(0u, "1234", 4);
    std::uint32_t combined = crc32cUpdate(partial, "56789", 5);
    EXPECT_EQ(combined, 0xE3069283u);
}

TEST(HashTest, XxHashStandardVectors) {
    EXPECT_EQ(xxHash32(""), 0x02CC5D05u);
    EXPECT_EQ(xxHash32("a"), 0x550D7456u);
    EXPECT_EQ(xxHash32("abc"), 0x32D153FFu);

    EXPECT_EQ(xxHash64(""), 0xEF46DB3751D8E999ULL);
    EXPECT_EQ(xxHash64("a"), 0xD24EC4F1A98C6E5BULL);
    EXPECT_EQ(xxHash64("abc"), 0x44BC2CF5AD770999ULL);

    EXPECT_NE(xxHash32WithSeed("abc", 1u), xxHash32("abc"));
    EXPECT_NE(xxHash64WithSeed("abc", 1ULL), xxHash64("abc"));
}

TEST(HashTest, XxHashLongInputsAreStable) {
    const std::string longInput =
        "The quick brown fox jumps over the lazy dog. 0123456789 abcdefghijklmnopqrstuvwxyz";
    ASSERT_GT(longInput.size(), 32u);
    const std::uint32_t h32 = xxHash32(longInput);
    const std::uint64_t h64 = xxHash64(longInput);
    EXPECT_EQ(h32, xxHash32(std::string(longInput)));
    EXPECT_EQ(h64, xxHash64(std::string(longInput)));

    std::string changed = longInput;
    changed[10] = 'X';
    EXPECT_NE(h32, xxHash32(changed));
    EXPECT_NE(h64, xxHash64(changed));
}

TEST(HashTest, Crc16CcittFalseCheckValueAndIncremental) {
    // CRC-16/CCITT-FALSE check value for "123456789" is 0x29B1.
    EXPECT_EQ(crc16CcittFalse("123456789"), 0x29B1);
    EXPECT_EQ(crc16CcittFalse(""), 0xFFFF);

    const std::uint16_t partial = crc16CcittFalseUpdate(0xFFFFu, "1234", 4);
    EXPECT_EQ(crc16CcittFalseUpdate(partial, "56789", 5), 0x29B1);

    const std::uint8_t raw[] = {0x00u, 0xFFu, 0x80u, 0x01u};
    EXPECT_EQ(crc16CcittFalse(raw, sizeof(raw)),
              crc16CcittFalseUpdate(0xFFFFu, raw, sizeof(raw)));
}

TEST(HashTest, Crc16ModbusCheckValueAndIncremental) {
    // CRC-16/MODBUS check value for "123456789" is 0x4B37.
    EXPECT_EQ(crc16Modbus("123456789"), 0x4B37);
    EXPECT_EQ(crc16Modbus(""), 0xFFFF);

    const std::uint16_t partial = crc16ModbusUpdate(0xFFFFu, "1234", 4);
    EXPECT_EQ(crc16ModbusUpdate(partial, "56789", 5), 0x4B37);

    const std::uint8_t raw[] = {0x00u, 0xFFu, 0x80u, 0x01u};
    EXPECT_EQ(crc16Modbus(raw, sizeof(raw)), crc16ModbusUpdate(0xFFFFu, raw, sizeof(raw)));
}

TEST(HashTest, Adler32CheckValueAndIncremental) {
    // Adler-32 check value for "Wikipedia" is 0x11E60398.
    EXPECT_EQ(adler32("Wikipedia"), 0x11E60398u);
    EXPECT_EQ(adler32(""), 1u);

    const std::uint32_t partial = adler32Update(1u, "Wiki", 4);
    EXPECT_EQ(adler32Update(partial, "pedia", 5), 0x11E60398u);

    const std::uint8_t raw[] = {0x00u, 0xFFu, 0x80u, 0x01u};
    EXPECT_EQ(adler32(raw, sizeof(raw)), adler32Update(1u, raw, sizeof(raw)));
}

TEST(HashTest, HashCombineForUnorderedMapKey) {
    std::unordered_map<PairKey, int, PairKeyHash> table;
    table[{1, "alpha"}] = 10;
    table[{2, "beta"}] = 20;
    table[{1, "beta"}] = 30;

    EXPECT_EQ(table.size(), 3u);
    EXPECT_EQ((table[{1, "alpha"}]), 10);
    EXPECT_EQ((table[{2, "beta"}]), 20);
    EXPECT_EQ((table[{1, "beta"}]), 30);
}
