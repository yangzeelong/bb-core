#include <bbcore/collections/UnionFind.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

TEST(UnionFindTest, StartsWithEveryElementSeparate) {
    bbcore::UnionFind sets(5);
    EXPECT_EQ(5u, sets.size());
    EXPECT_EQ(5u, sets.count());

    for (std::size_t index = 0; index < 5u; ++index) {
        EXPECT_TRUE(sets.connected(index, index));
        EXPECT_EQ(index, sets.find(index));
    }
    EXPECT_FALSE(sets.connected(0, 1));
    EXPECT_FALSE(sets.connected(3, 4));
}

TEST(UnionFindTest, UniteReportsWhetherSetsMerged) {
    bbcore::UnionFind sets(4);

    EXPECT_TRUE(sets.unite(0, 1));
    EXPECT_EQ(3u, sets.count());
    EXPECT_TRUE(sets.connected(0, 1));

    // Already connected: no merge, count unchanged.
    EXPECT_FALSE(sets.unite(1, 0));
    EXPECT_EQ(3u, sets.count());

    EXPECT_TRUE(sets.unite(2, 3));
    EXPECT_EQ(2u, sets.count());
    EXPECT_TRUE(sets.unite(0, 3));
    EXPECT_EQ(1u, sets.count());
    EXPECT_TRUE(sets.connected(1, 2));
    EXPECT_FALSE(sets.unite(3, 1));
    EXPECT_EQ(1u, sets.count());
}

TEST(UnionFindTest, FindIsStableAfterPathCompression) {
    bbcore::UnionFind sets(8);
    // Unite consecutive pairs; union by rank keeps the forest shallow, and
    // repeated find() calls must keep returning the same representative.
    for (std::size_t index = 1; index < 8u; ++index) {
        sets.unite(index - 1, index);
    }

    const std::size_t root = sets.find(0);
    for (int repeat = 0; repeat < 5; ++repeat) {
        EXPECT_EQ(root, sets.find(0));
        EXPECT_EQ(root, sets.find(7));
        EXPECT_EQ(root, sets.find(3));
    }
    EXPECT_EQ(1u, sets.count());
}

TEST(UnionFindTest, ConstQueriesWork) {
    bbcore::UnionFind sets(4);
    sets.unite(0, 1);

    const bbcore::UnionFind& view = sets;
    EXPECT_EQ(view.find(0), view.find(1));
    EXPECT_TRUE(view.connected(0, 1));
    EXPECT_FALSE(view.connected(0, 2));
    EXPECT_EQ(3u, view.count());
}

TEST(UnionFindTest, MatchesNaiveComponentCount) {
    const std::size_t n = 64;
    bbcore::UnionFind sets(n);
    std::vector<std::vector<bool>> adjacency(n, std::vector<bool>(n, false));

    // Deterministic LCG so the test never depends on a random library.
    std::uint32_t state = 12345u;
    for (int step = 0; step < 1000; ++step) {
        state = state * 1664525u + 1013904223u;
        const std::size_t a = static_cast<std::size_t>(state % n);
        state = state * 1664525u + 1013904223u;
        const std::size_t b = static_cast<std::size_t>(state % n);

        sets.unite(a, b);
        adjacency[a][b] = true;
        adjacency[b][a] = true;
    }

    // Naive reference: flood fill the recorded edges and label components.
    std::vector<std::size_t> componentOf(n, n);
    std::size_t components = 0;
    for (std::size_t start = 0; start < n; ++start) {
        if (componentOf[start] != n) {
            continue;
        }
        std::vector<std::size_t> stack;
        stack.push_back(start);
        componentOf[start] = components;
        while (!stack.empty()) {
            const std::size_t node = stack.back();
            stack.pop_back();
            for (std::size_t next = 0; next < n; ++next) {
                if (adjacency[node][next] && componentOf[next] == n) {
                    componentOf[next] = components;
                    stack.push_back(next);
                }
            }
        }
        ++components;
    }

    EXPECT_EQ(components, sets.count());
    for (std::size_t a = 0; a < n; ++a) {
        for (std::size_t b = 0; b < n; ++b) {
            EXPECT_EQ(componentOf[a] == componentOf[b], sets.connected(a, b));
        }
    }
}

TEST(UnionFindTest, HandlesZeroElements) {
    bbcore::UnionFind sets(0);
    EXPECT_EQ(0u, sets.size());
    EXPECT_EQ(0u, sets.count());
}
