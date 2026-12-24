#include <bbcore/collections/HashMap.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

struct NoDefaultKey {
    explicit NoDefaultKey(int value) : value(value) {}
    int value;
};

struct NoDefaultKeyHash {
    std::size_t operator()(const NoDefaultKey& key) const { return std::hash<int>()(key.value); }
};

struct NoDefaultKeyEqual {
    bool operator()(const NoDefaultKey& lhs, const NoDefaultKey& rhs) const {
        return lhs.value == rhs.value;
    }
};

struct NoDefaultValue {
    explicit NoDefaultValue(int value) : value(value) {}
    int value;
};

} // namespace

TEST(HashMapTest, InsertFindContainsErase) {
    bbcore::HashMap<std::string, int> map;
    EXPECT_TRUE(map.empty());
    EXPECT_EQ(0u, map.size());

    EXPECT_TRUE(map.insert("a", 1));
    EXPECT_TRUE(map.insert("b", 2));
    EXPECT_FALSE(map.insert("a", 99));
    EXPECT_EQ(2u, map.size());
    EXPECT_FALSE(map.empty());

    EXPECT_EQ(1, map.at("a"));
    EXPECT_EQ(2, map.at("b"));
    EXPECT_TRUE(map.contains("a"));
    EXPECT_FALSE(map.contains("missing"));

    auto found = map.find("b");
    ASSERT_NE(map.end(), found);
    EXPECT_EQ("b", found->first);
    EXPECT_EQ(2, found->second);
    EXPECT_EQ(map.end(), map.find("missing"));

    EXPECT_TRUE(map.erase("a"));
    EXPECT_FALSE(map.erase("a"));
    EXPECT_EQ(1u, map.size());
    EXPECT_FALSE(map.contains("a"));
    EXPECT_TRUE(map.contains("b"));

    map.clear();
    EXPECT_TRUE(map.empty());
    EXPECT_EQ(0u, map.size());
    EXPECT_FALSE(map.contains("b"));
}

TEST(HashMapTest, InsertOrAssignOverwritesExistingValue) {
    bbcore::HashMap<std::string, int> map;
    EXPECT_TRUE(map.insertOrAssign("a", 1));
    EXPECT_FALSE(map.insertOrAssign("a", 2));
    EXPECT_EQ(1u, map.size());
    EXPECT_EQ(2, map.at("a"));
    EXPECT_FALSE(map.insert("a", 3));
    EXPECT_EQ(2, map.at("a"));
    EXPECT_TRUE(map.insertOrAssign("b", 4));
    EXPECT_EQ(2u, map.size());
}

TEST(HashMapTest, SubscriptInsertsDefaultConstructedValue) {
    bbcore::HashMap<std::string, int> map;
    EXPECT_EQ(0, map["a"]);
    EXPECT_EQ(1u, map.size());
    map["a"] = 5;
    map["b"] = 7;
    EXPECT_EQ(2u, map.size());
    EXPECT_EQ(5, map.at("a"));
    EXPECT_EQ(7, map.at("b"));

    map[std::string("c")] = 9;
    EXPECT_EQ(3u, map.size());
    EXPECT_EQ(9, map.at("c"));
}

TEST(HashMapTest, AtThrowsOutOfRangeWhenMissing) {
    bbcore::HashMap<std::string, int> map;
    map.insert("a", 1);

    EXPECT_NO_THROW(map.at("a"));
    EXPECT_THROW(map.at("missing"), std::out_of_range);

    const auto& constMap = map;
    EXPECT_EQ(1, constMap.at("a"));
    EXPECT_THROW(constMap.at("missing"), std::out_of_range);
}

TEST(HashMapTest, FindOnConstMapReturnsConstIterator) {
    bbcore::HashMap<int, int> map;
    map.insert(5, 50);

    const auto& constMap = map;
    auto found = constMap.find(5);
    ASSERT_NE(constMap.end(), found);
    EXPECT_EQ(5, found->first);
    EXPECT_EQ(50, found->second);
    EXPECT_EQ(constMap.end(), constMap.find(6));
    EXPECT_TRUE(constMap.contains(5));
    EXPECT_FALSE(constMap.contains(6));
}

TEST(HashMapTest, RehashKeepsEveryEntry) {
    bbcore::HashMap<int, int> map;
    const int count = 2000;
    for (int i = 0; i < count; ++i) {
        EXPECT_TRUE(map.insert(i, i * 2));
    }

    ASSERT_EQ(static_cast<std::size_t>(count), map.size());
    EXPECT_GT(map.capacity(), 0u);
    for (int i = 0; i < count; ++i) {
        auto found = map.find(i);
        ASSERT_NE(map.end(), found);
        EXPECT_EQ(i, found->first);
        EXPECT_EQ(i * 2, found->second);
    }

    std::size_t visited = 0;
    long long keySum = 0;
    for (const auto& entry : map) {
        keySum += entry.first;
        ++visited;
    }
    EXPECT_EQ(static_cast<std::size_t>(count), visited);
    EXPECT_EQ(static_cast<long long>(count) * (count - 1) / 2, keySum);
}

TEST(HashMapTest, EraseAndReinsertCleansTombstones) {
    bbcore::HashMap<int, int> map;
    const int count = 500;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(map.insert(i, i));
    }

    for (int i = 0; i < count; i += 2) {
        EXPECT_TRUE(map.erase(i));
    }
    EXPECT_EQ(static_cast<std::size_t>(count / 2), map.size());
    for (int i = 0; i < count; ++i) {
        EXPECT_EQ(i % 2 == 1, map.contains(i));
    }

    // Reinserting the erased keys plus many new ones forces the table to drop
    // its tombstones and grow.
    for (int i = 0; i < count * 4; ++i) {
        map.insert(i, i);
    }
    EXPECT_EQ(static_cast<std::size_t>(count * 4), map.size());
    for (int i = 0; i < count * 4; ++i) {
        ASSERT_TRUE(map.contains(i));
        EXPECT_EQ(i, map.at(i));
    }

    std::size_t visited = 0;
    for (auto it = map.begin(); it != map.end(); it++) {
        ++visited;
    }
    EXPECT_EQ(static_cast<std::size_t>(count * 4), visited);
}

TEST(HashMapTest, IterationSkipsErasedEntries) {
    bbcore::HashMap<std::string, int> map;
    map.insert("a", 1);
    map.insert("b", 2);
    map.insert("c", 3);
    map.insert("d", 4);
    ASSERT_TRUE(map.erase("b"));
    ASSERT_TRUE(map.erase("d"));

    std::size_t visited = 0;
    int valueSum = 0;
    for (const auto& entry : map) {
        ASSERT_TRUE(entry.first == "a" || entry.first == "c");
        valueSum += entry.second;
        ++visited;
    }
    EXPECT_EQ(2u, visited);
    EXPECT_EQ(4, valueSum);
}

TEST(HashMapTest, IteratorsOfEmptyMapAreEqual) {
    bbcore::HashMap<int, int> map;
    EXPECT_EQ(map.begin(), map.end());
    EXPECT_EQ(map.cbegin(), map.cend());
    EXPECT_FALSE(map.begin() != map.end());
}

TEST(HashMapTest, ReserveAvoidsRehashDuringInsertion) {
    bbcore::HashMap<int, int> map;
    map.reserve(100);
    const std::size_t reservedCapacity = map.capacity();
    EXPECT_GE(reservedCapacity * 3 / 4, 100u);

    for (int i = 0; i < 100; ++i) {
        EXPECT_TRUE(map.insert(i, i));
    }
    EXPECT_EQ(100u, map.size());
    EXPECT_EQ(reservedCapacity, map.capacity());
    for (int i = 0; i < 100; ++i) {
        EXPECT_TRUE(map.contains(i));
    }
}

TEST(HashMapTest, UpdatingExistingKeysDoesNotRehash) {
    bbcore::HashMap<int, int> map;
    for (int i = 0; i < 6; ++i) {
        ASSERT_TRUE(map.insert(i, i * 10));
    }
    ASSERT_EQ(8u, map.capacity());
    ASSERT_EQ(6u, map.size());
    const int* address = &map.at(3);

    map[3] = 31;
    EXPECT_EQ(8u, map.capacity());
    EXPECT_EQ(address, &map.at(3));
    EXPECT_EQ(31, map.at(3));

    EXPECT_FALSE(map.insertOrAssign(3, 32));
    EXPECT_EQ(8u, map.capacity());
    EXPECT_EQ(address, &map.at(3));
    EXPECT_EQ(32, map.at(3));

    EXPECT_FALSE(map.insert(3, 33));
    EXPECT_EQ(8u, map.capacity());
    EXPECT_EQ(address, &map.at(3));
    EXPECT_EQ(32, map.at(3));
    EXPECT_EQ(6u, map.size());
}

TEST(HashMapTest, ReserveCountsTombstones) {
    bbcore::HashMap<int, int> map;
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(map.insert(i, i));
    }
    ASSERT_EQ(16u, map.capacity());
    ASSERT_EQ(12u, map.size());
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(map.erase(i));
    }
    ASSERT_EQ(0u, map.size());

    map.reserve(12);
    const std::size_t reservedCapacity = map.capacity();
    EXPECT_EQ(32u, reservedCapacity);

    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(map.insert(100 + i, i));
        EXPECT_EQ(reservedCapacity, map.capacity());
    }
    EXPECT_EQ(12u, map.size());
    EXPECT_EQ(reservedCapacity, map.capacity());
}

TEST(HashMapTest, ReserveRejectsUnrepresentableCount) {
    bbcore::HashMap<int, int> map;
    EXPECT_THROW(map.reserve(static_cast<std::size_t>(-1)), std::length_error);
    // The map stays usable after the rejected request.
    EXPECT_TRUE(map.insert(1, 1));
    EXPECT_EQ(1u, map.size());
}

TEST(HashMapTest, CopyConstructAndAssignAreIndependent) {
    bbcore::HashMap<std::string, int> original;
    original.insert("a", 1);
    original.insert("b", 2);
    original.insert("c", 3);
    ASSERT_TRUE(original.erase("b"));

    bbcore::HashMap<std::string, int> copy(original);
    EXPECT_EQ(2u, copy.size());
    EXPECT_EQ(1, copy.at("a"));
    EXPECT_EQ(3, copy.at("c"));
    EXPECT_FALSE(copy.contains("b"));

    copy.insert("d", 4);
    copy.at("a") = 100;
    EXPECT_EQ(2u, original.size());
    EXPECT_EQ(1, original.at("a"));
    EXPECT_FALSE(original.contains("d"));

    bbcore::HashMap<std::string, int> assigned;
    assigned.insert("x", 9);
    assigned = original;
    EXPECT_EQ(2u, assigned.size());
    EXPECT_FALSE(assigned.contains("x"));
    EXPECT_EQ(3, assigned.at("c"));

    assigned.erase("a");
    EXPECT_TRUE(original.contains("a"));
    EXPECT_EQ(2u, original.size());
}

TEST(HashMapTest, MoveTransfersEntriesAndLeavesSourceUsable) {
    bbcore::HashMap<std::string, int> source;
    for (int i = 0; i < 100; ++i) {
        source.insert("k" + std::to_string(i), i);
    }
    ASSERT_EQ(100u, source.size());

    bbcore::HashMap<std::string, int> moved(std::move(source));
    EXPECT_EQ(100u, moved.size());
    EXPECT_EQ(42, moved.at("k42"));
    EXPECT_TRUE(source.empty());
    EXPECT_EQ(0u, source.size());

    source.insert("fresh", 7);
    EXPECT_EQ(1u, source.size());
    EXPECT_EQ(7, source.at("fresh"));
    EXPECT_FALSE(moved.contains("fresh"));

    bbcore::HashMap<std::string, int> target;
    target.insert("old", 1);
    target = std::move(moved);
    EXPECT_EQ(100u, target.size());
    EXPECT_EQ(42, target.at("k42"));
    EXPECT_FALSE(target.contains("old"));
    EXPECT_TRUE(moved.empty());

    moved.insert("again", 5);
    EXPECT_EQ(1u, moved.size());
    EXPECT_EQ(5, moved.at("again"));
    EXPECT_FALSE(target.contains("again"));
}

TEST(HashMapTest, SupportsNonDefaultConstructibleKeyAndValue) {
    using Map = bbcore::HashMap<NoDefaultKey, NoDefaultValue, NoDefaultKeyHash, NoDefaultKeyEqual>;
    Map map;

    EXPECT_TRUE(map.insert(NoDefaultKey(1), NoDefaultValue(10)));
    EXPECT_TRUE(map.insert(NoDefaultKey(2), NoDefaultValue(20)));
    EXPECT_FALSE(map.insert(NoDefaultKey(1), NoDefaultValue(99)));
    EXPECT_EQ(10, map.at(NoDefaultKey(1)).value);

    EXPECT_FALSE(map.insertOrAssign(NoDefaultKey(1), NoDefaultValue(11)));
    EXPECT_EQ(11, map.at(NoDefaultKey(1)).value);
    EXPECT_TRUE(map.insertOrAssign(NoDefaultKey(3), NoDefaultValue(30)));
    EXPECT_EQ(3u, map.size());

    EXPECT_TRUE(map.erase(NoDefaultKey(2)));
    EXPECT_FALSE(map.contains(NoDefaultKey(2)));
    EXPECT_EQ(2u, map.size());
}

TEST(HashMapTest, SupportsMoveOnlyValues) {
    bbcore::HashMap<std::string, std::unique_ptr<int>> map;
    EXPECT_TRUE(map.insert("a", std::unique_ptr<int>(new int(1))));
    EXPECT_TRUE(map.insertOrAssign("b", std::unique_ptr<int>(new int(2))));
    ASSERT_TRUE(map.contains("a"));
    ASSERT_TRUE(map.contains("b"));
    EXPECT_EQ(1, *map.at("a"));
    EXPECT_EQ(2, *map.at("b"));

    EXPECT_FALSE(map.insertOrAssign("a", std::unique_ptr<int>(new int(10))));
    EXPECT_EQ(10, *map.at("a"));

    map["c"] = std::unique_ptr<int>(new int(5));
    EXPECT_EQ(3u, map.size());
    EXPECT_EQ(5, *map.at("c"));

    EXPECT_TRUE(map.erase("c"));
    EXPECT_EQ(2u, map.size());
}
