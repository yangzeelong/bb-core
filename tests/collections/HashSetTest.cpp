#include <bbcore/collections/HashSet.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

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

} // namespace

TEST(HashSetTest, InsertContainsErase) {
    bbcore::HashSet<std::string> set;
    EXPECT_TRUE(set.empty());
    EXPECT_EQ(0u, set.size());
    EXPECT_EQ(set.begin(), set.end());

    EXPECT_TRUE(set.insert("a"));
    EXPECT_FALSE(set.insert("a"));
    EXPECT_TRUE(set.insert(std::string("b")));
    EXPECT_EQ(2u, set.size());
    EXPECT_FALSE(set.empty());

    EXPECT_TRUE(set.contains("a"));
    EXPECT_TRUE(set.contains("b"));
    EXPECT_FALSE(set.contains("c"));

    EXPECT_TRUE(set.erase("a"));
    EXPECT_FALSE(set.erase("a"));
    EXPECT_EQ(1u, set.size());
    EXPECT_FALSE(set.contains("a"));
    EXPECT_TRUE(set.contains("b"));

    set.clear();
    EXPECT_TRUE(set.empty());
    EXPECT_EQ(0u, set.size());
    EXPECT_FALSE(set.contains("b"));
    EXPECT_EQ(set.begin(), set.end());
}

TEST(HashSetTest, IteratesEveryElementAfterGrowth) {
    bbcore::HashSet<int> set;
    const int count = 1000;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(set.insert(i));
    }
    EXPECT_EQ(static_cast<std::size_t>(count), set.size());
    EXPECT_FALSE(set.contains(count));

    std::vector<bool> seen(static_cast<std::size_t>(count), false);
    std::size_t visited = 0;
    for (const int& value : set) {
        ASSERT_GE(value, 0);
        ASSERT_LT(value, count);
        const std::size_t index = static_cast<std::size_t>(value);
        EXPECT_FALSE(seen[index]);
        seen[index] = true;
        ++visited;
    }
    EXPECT_EQ(static_cast<std::size_t>(count), visited);
    for (std::size_t i = 0; i < seen.size(); ++i) {
        EXPECT_TRUE(seen[i]);
    }
}

TEST(HashSetTest, IterationSkipsErasedKeys) {
    bbcore::HashSet<int> set;
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(set.insert(i));
    }
    for (int i = 0; i < 20; i += 2) {
        ASSERT_TRUE(set.erase(i));
    }
    ASSERT_EQ(10u, set.size());

    std::size_t visited = 0;
    int sum = 0;
    for (auto it = set.begin(); it != set.end(); ++it) {
        ASSERT_EQ(1, *it % 2);
        sum += *it;
        ++visited;
    }
    EXPECT_EQ(10u, visited);
    EXPECT_EQ(100, sum);
}

TEST(HashSetTest, ConstIterationWorks) {
    bbcore::HashSet<int> set;
    set.insert(7);
    set.insert(8);

    const auto& constSet = set;
    std::size_t visited = 0;
    for (const int& value : constSet) {
        EXPECT_TRUE(value == 7 || value == 8);
        ++visited;
    }
    EXPECT_EQ(2u, visited);
    EXPECT_EQ(constSet.cbegin(), constSet.begin());
    EXPECT_EQ(constSet.cend(), constSet.end());
}

TEST(HashSetTest, ReserveAndCapacity) {
    bbcore::HashSet<int> set;
    set.reserve(50);
    const std::size_t reservedCapacity = set.capacity();
    EXPECT_GE(reservedCapacity * 3 / 4, 50u);

    for (int i = 0; i < 50; ++i) {
        EXPECT_TRUE(set.insert(i));
    }
    EXPECT_EQ(50u, set.size());
    EXPECT_EQ(reservedCapacity, set.capacity());
}

TEST(HashSetTest, RejectedRvalueInsertLeavesSourceIntact) {
    bbcore::HashSet<std::string> set;
    ASSERT_TRUE(set.insert(std::string("dup")));

    std::string duplicate = "dup";
    EXPECT_FALSE(set.insert(std::move(duplicate)));
    // A rejected duplicate must not move the caller's key out from under it.
    EXPECT_EQ("dup", duplicate);
    EXPECT_EQ(1u, set.size());
}

TEST(HashSetTest, SupportsNonDefaultConstructibleKeys) {
    bbcore::HashSet<NoDefaultKey, NoDefaultKeyHash, NoDefaultKeyEqual> set;
    EXPECT_TRUE(set.insert(NoDefaultKey(3)));
    EXPECT_FALSE(set.insert(NoDefaultKey(3)));
    EXPECT_TRUE(set.insert(NoDefaultKey(4)));
    EXPECT_EQ(2u, set.size());
    EXPECT_TRUE(set.contains(NoDefaultKey(3)));
    EXPECT_FALSE(set.contains(NoDefaultKey(5)));

    std::size_t visited = 0;
    for (const NoDefaultKey& key : set) {
        EXPECT_TRUE(key.value == 3 || key.value == 4);
        ++visited;
    }
    EXPECT_EQ(2u, visited);

    EXPECT_TRUE(set.erase(NoDefaultKey(3)));
    EXPECT_TRUE(set.contains(NoDefaultKey(4)));
    EXPECT_FALSE(set.contains(NoDefaultKey(3)));
}
