#include <bbcore/collections/LruCache.hpp>

#include <gtest/gtest.h>

#include <string>
#include <utility>

TEST(LruCacheTest, EvictsLeastRecentlyUsedEntry) {
    bbcore::LruCache<int, std::string> cache(2);
    EXPECT_EQ(2u, cache.capacity());
    EXPECT_EQ(0u, cache.size());
    EXPECT_TRUE(cache.empty());

    cache.put(1, "one");
    cache.put(2, "two");
    EXPECT_EQ(2u, cache.size());
    EXPECT_FALSE(cache.empty());
    EXPECT_TRUE(cache.contains(1));
    EXPECT_TRUE(cache.contains(2));

    // Touching 1 makes 2 the least recently used entry.
    auto first = cache.get(1);
    ASSERT_TRUE(first.hasValue());
    EXPECT_EQ("one", *first);

    cache.put(3, "three");
    EXPECT_EQ(2u, cache.size());
    EXPECT_TRUE(cache.contains(1));
    EXPECT_FALSE(cache.contains(2));
    EXPECT_TRUE(cache.contains(3));

    auto missing = cache.get(2);
    EXPECT_FALSE(missing.hasValue());
}

TEST(LruCacheTest, GetPromotesEntryToMostRecentlyUsed) {
    bbcore::LruCache<int, int> cache(2);
    cache.put(1, 10);
    cache.put(2, 20);

    // 1 is the least recently used entry; reading it makes 2 the eviction
    // candidate instead.
    auto first = cache.get(1);
    ASSERT_TRUE(first.hasValue());
    EXPECT_EQ(10, *first);

    cache.put(3, 30);
    EXPECT_FALSE(cache.contains(2));
    EXPECT_TRUE(cache.contains(1));
    EXPECT_TRUE(cache.contains(3));

    auto retained = cache.get(1);
    ASSERT_TRUE(retained.hasValue());
    EXPECT_EQ(10, *retained);
}

TEST(LruCacheTest, PutExistingUpdatesValueAndMovesToFront) {
    bbcore::LruCache<int, int> cache(2);
    cache.put(1, 10);
    cache.put(2, 20);

    // Updating 1 makes it most recent, so 2 becomes the eviction candidate.
    cache.put(1, 11);
    EXPECT_EQ(2u, cache.size());

    cache.put(3, 30);
    EXPECT_FALSE(cache.contains(2));
    EXPECT_TRUE(cache.contains(1));
    EXPECT_TRUE(cache.contains(3));

    auto updated = cache.get(1);
    ASSERT_TRUE(updated.hasValue());
    EXPECT_EQ(11, *updated);
}

TEST(LruCacheTest, ZeroCapacityStoresNothing) {
    bbcore::LruCache<int, int> cache(0);
    EXPECT_EQ(0u, cache.capacity());

    cache.put(1, 10);
    EXPECT_EQ(0u, cache.size());
    EXPECT_TRUE(cache.empty());
    EXPECT_FALSE(cache.contains(1));

    auto missing = cache.get(1);
    EXPECT_FALSE(missing.hasValue());
    EXPECT_FALSE(cache.erase(1));
}

TEST(LruCacheTest, EraseAndClear) {
    bbcore::LruCache<int, int> cache(3);
    cache.put(1, 1);
    cache.put(2, 2);
    cache.put(3, 3);

    EXPECT_TRUE(cache.erase(2));
    EXPECT_FALSE(cache.erase(2));
    EXPECT_EQ(2u, cache.size());
    EXPECT_FALSE(cache.contains(2));
    EXPECT_TRUE(cache.contains(1));
    EXPECT_TRUE(cache.contains(3));

    cache.clear();
    EXPECT_EQ(0u, cache.size());
    EXPECT_TRUE(cache.empty());
    EXPECT_FALSE(cache.contains(1));
    EXPECT_FALSE(cache.contains(3));

    // The cache still works after clear().
    cache.put(4, 4);
    EXPECT_EQ(1u, cache.size());
    auto value = cache.get(4);
    ASSERT_TRUE(value.hasValue());
    EXPECT_EQ(4, *value);
}

TEST(LruCacheTest, EvictsInOrderAcrossManyEntries) {
    bbcore::LruCache<int, int> cache(3);
    cache.put(1, 1);
    cache.put(2, 2);
    cache.put(3, 3);
    cache.put(4, 4);
    EXPECT_FALSE(cache.contains(1));
    EXPECT_TRUE(cache.contains(2));
    EXPECT_TRUE(cache.contains(3));
    EXPECT_TRUE(cache.contains(4));

    cache.put(5, 5);
    EXPECT_FALSE(cache.contains(2));
    EXPECT_TRUE(cache.contains(3));
    EXPECT_TRUE(cache.contains(4));
    EXPECT_TRUE(cache.contains(5));

    cache.put(6, 6);
    EXPECT_FALSE(cache.contains(3));
    EXPECT_TRUE(cache.contains(4));
    EXPECT_TRUE(cache.contains(5));
    EXPECT_TRUE(cache.contains(6));
    EXPECT_EQ(3u, cache.size());
}

TEST(LruCacheTest, SwapKeepsLookupAndEvictionOrderConsistent) {
    bbcore::LruCache<int, std::string> first(2);
    bbcore::LruCache<int, std::string> second(3);
    first.put(1, "one");
    first.put(2, "two");
    second.put(10, "ten");

    first.swap(second);

    // swap() exchanges the whole cache state, capacity included.
    EXPECT_EQ(3u, first.capacity());
    EXPECT_EQ(2u, second.capacity());
    EXPECT_EQ(1u, first.size());
    EXPECT_EQ(2u, second.size());

    auto ten = first.get(10);
    ASSERT_TRUE(ten.hasValue());
    EXPECT_EQ("ten", *ten);

    auto one = second.get(1);
    ASSERT_TRUE(one.hasValue());
    EXPECT_EQ("one", *one);

    // Eviction order must follow the swapped-in list: 2 is now the LRU entry
    // of `second`, so inserting a third key evicts it.
    second.put(3, "three");
    EXPECT_FALSE(second.contains(2));
    EXPECT_TRUE(second.contains(1));
    EXPECT_TRUE(second.contains(3));

    // `first` has room for two more entries, so nothing is evicted here.
    first.put(11, "eleven");
    EXPECT_TRUE(first.contains(10));
    EXPECT_TRUE(first.contains(11));
    EXPECT_EQ(2u, first.size());
}

TEST(LruCacheTest, CopyIsIndependent) {
    bbcore::LruCache<int, int> cache(2);
    cache.put(1, 10);
    cache.put(2, 20);

    bbcore::LruCache<int, int> copy(cache);
    EXPECT_EQ(2u, copy.size());
    copy.put(3, 30);
    EXPECT_FALSE(copy.contains(1));
    EXPECT_TRUE(copy.contains(2));
    EXPECT_TRUE(copy.contains(3));
    EXPECT_TRUE(cache.contains(1));
    EXPECT_EQ(2u, cache.size());
    EXPECT_EQ(2u, copy.size());

    copy.put(2, 200);
    auto original = cache.get(2);
    ASSERT_TRUE(original.hasValue());
    EXPECT_EQ(20, *original);
    auto copied = copy.get(2);
    ASSERT_TRUE(copied.hasValue());
    EXPECT_EQ(200, *copied);

    bbcore::LruCache<int, int> assigned(1);
    assigned = cache;
    EXPECT_EQ(2u, assigned.size());
    EXPECT_FALSE(assigned.contains(3));
    EXPECT_TRUE(assigned.contains(1));
    EXPECT_TRUE(assigned.contains(2));
}

TEST(LruCacheTest, MoveTransfersEntries) {
    bbcore::LruCache<int, int> cache(2);
    cache.put(1, 10);
    cache.put(2, 20);

    bbcore::LruCache<int, int> moved(std::move(cache));
    EXPECT_EQ(2u, moved.size());
    EXPECT_TRUE(moved.contains(1));
    auto value = moved.get(1);
    ASSERT_TRUE(value.hasValue());
    EXPECT_EQ(10, *value);
    EXPECT_EQ(0u, cache.size());
    EXPECT_FALSE(cache.contains(1));

    bbcore::LruCache<int, int> target(1);
    target = std::move(moved);
    EXPECT_EQ(2u, target.size());
    EXPECT_TRUE(target.contains(2));
    EXPECT_TRUE(moved.empty());
}
