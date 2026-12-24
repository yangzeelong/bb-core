#include <bbcore/collections/Arena.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace {

struct Aligned64 {
    alignas(64) char payload[64];
};

// Records construction as +id and destruction as -id so tests can check the
// destruction order.
struct CountingObject {
    CountingObject(std::vector<int>& log, int id) : m_log(&log), m_id(id) {
        m_log->push_back(m_id);
    }
    ~CountingObject() { m_log->push_back(-m_id); }

    int id() const { return m_id; }

    CountingObject(const CountingObject&) = delete;
    CountingObject& operator=(const CountingObject&) = delete;

private:
    std::vector<int>* m_log;
    int m_id;
};

} // namespace

TEST(ArenaTest, AllocatesAlignedStorage) {
    bbcore::Arena arena;
    void* first = arena.allocate(1, 1);
    void* second = arena.allocate(16, 16);
    void* third = arena.allocate(8, 64);
    void* fourth = arena.allocate(3, 128);

    ASSERT_NE(nullptr, first);
    ASSERT_NE(nullptr, second);
    ASSERT_NE(nullptr, third);
    ASSERT_NE(nullptr, fourth);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(second) % 16u);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(third) % 64u);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(fourth) % 128u);

    EXPECT_EQ(1u, arena.blockCount());
    EXPECT_EQ(28u, arena.bytesAllocated());

    // The returned storage is writable up to the requested size.
    std::uint64_t* value = static_cast<std::uint64_t*>(second);
    *value = 0x1122334455667788ull;
    EXPECT_EQ(0x1122334455667788ull, *value);
}

TEST(ArenaTest, CreateRespectsOverAlignment) {
    bbcore::Arena arena;
    Aligned64* object = arena.create<Aligned64>();
    ASSERT_NE(nullptr, object);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(object) % alignof(Aligned64));
    object->payload[0] = 'x';
    object->payload[63] = 'y';
    EXPECT_EQ('x', object->payload[0]);
    EXPECT_EQ('y', object->payload[63]);
}

TEST(ArenaTest, SpansMultipleBlocks) {
    bbcore::Arena arena(64);
    const int count = 100;
    std::vector<void*> pointers;
    pointers.reserve(static_cast<std::size_t>(count));

    for (int i = 0; i < count; ++i) {
        void* pointer = arena.allocate(8, alignof(std::uint64_t));
        ASSERT_NE(nullptr, pointer);
        *static_cast<std::uint64_t*>(pointer) = static_cast<std::uint64_t>(i);
        pointers.push_back(pointer);
    }

    EXPECT_GT(arena.blockCount(), 1u);
    EXPECT_EQ(static_cast<std::size_t>(count) * 8u, arena.bytesAllocated());

    // Every block of storage stayed intact, so no two allocations overlapped.
    for (int i = 0; i < count; ++i) {
        void* pointer = pointers[static_cast<std::size_t>(i)];
        EXPECT_EQ(static_cast<std::uint64_t>(i), *static_cast<std::uint64_t*>(pointer));
    }
}

TEST(ArenaTest, LargeAllocationGetsItsOwnBlock) {
    bbcore::Arena arena(64);
    void* small = arena.allocate(16, 8);
    ASSERT_NE(nullptr, small);
    const std::size_t blocksBefore = arena.blockCount();

    const std::size_t largeSize = 4096;
    void* large = arena.allocate(largeSize, 16);
    ASSERT_NE(nullptr, large);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(large) % 16u);
    EXPECT_EQ(blocksBefore + 1, arena.blockCount());
    EXPECT_EQ(largeSize + 16u, arena.bytesAllocated());

    unsigned char* bytes = static_cast<unsigned char*>(large);
    for (std::size_t i = 0; i < largeSize; ++i) {
        bytes[i] = static_cast<unsigned char>(i & 0xffu);
    }
    for (std::size_t i = 0; i < largeSize; ++i) {
        ASSERT_EQ(static_cast<unsigned char>(i & 0xffu), bytes[i]);
    }
}

TEST(ArenaTest, ZeroSizedAllocationReturnsAlignedPointer) {
    bbcore::Arena arena;
    void* pointer = arena.allocate(0, 32);
    ASSERT_NE(nullptr, pointer);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(pointer) % 32u);
    EXPECT_EQ(0u, arena.bytesAllocated());
}

TEST(ArenaTest, ResetRunsDestructorsInReverseOrder) {
    std::vector<int> log;
    log.reserve(16);
    {
        bbcore::Arena arena;
        CountingObject* first = arena.create<CountingObject>(log, 1);
        CountingObject* second = arena.create<CountingObject>(log, 2);
        CountingObject* third = arena.create<CountingObject>(log, 3);
        EXPECT_EQ(1, first->id());
        EXPECT_EQ(2, second->id());
        EXPECT_EQ(3, third->id());
        ASSERT_EQ(3u, log.size());
        EXPECT_EQ(1, log[0]);
        EXPECT_EQ(2, log[1]);
        EXPECT_EQ(3, log[2]);

        arena.reset();
        ASSERT_EQ(6u, log.size());
        EXPECT_EQ(-3, log[3]);
        EXPECT_EQ(-2, log[4]);
        EXPECT_EQ(-1, log[5]);
        EXPECT_EQ(0u, arena.blockCount());
        EXPECT_EQ(0u, arena.bytesAllocated());

        // The arena is usable again once reset.
        CountingObject* fourth = arena.create<CountingObject>(log, 4);
        EXPECT_EQ(4, fourth->id());
        EXPECT_EQ(7u, log.size());
        EXPECT_EQ(4, log[6]);
    }
    ASSERT_EQ(8u, log.size());
    EXPECT_EQ(-4, log[7]);
}

TEST(ArenaTest, DestructorDestroysRegisteredObjects) {
    std::vector<int> log;
    log.reserve(16);
    {
        bbcore::Arena arena;
        arena.create<CountingObject>(log, 1);
        arena.create<CountingObject>(log, 2);
        ASSERT_EQ(2u, log.size());
    }
    ASSERT_EQ(4u, log.size());
    EXPECT_EQ(1, log[0]);
    EXPECT_EQ(2, log[1]);
    EXPECT_EQ(-2, log[2]);
    EXPECT_EQ(-1, log[3]);
}

TEST(ArenaTest, RepeatedResetKeepsArenaUsable) {
    std::vector<int> log;
    log.reserve(16);
    bbcore::Arena arena(128);

    for (int round = 0; round < 3; ++round) {
        const int id = round + 1;
        CountingObject* object = arena.create<CountingObject>(log, id);
        EXPECT_EQ(id, object->id());
        EXPECT_GT(arena.blockCount(), 0u);
        EXPECT_GT(arena.bytesAllocated(), 0u);

        arena.reset();
        EXPECT_EQ(0u, arena.blockCount());
        EXPECT_EQ(0u, arena.bytesAllocated());
    }

    ASSERT_EQ(6u, log.size());
    EXPECT_EQ(1, log[0]);
    EXPECT_EQ(-1, log[1]);
    EXPECT_EQ(2, log[2]);
    EXPECT_EQ(-2, log[3]);
    EXPECT_EQ(3, log[4]);
    EXPECT_EQ(-3, log[5]);
}

TEST(ArenaTest, RejectsSizesAndAlignmentsThatOverflow) {
    bbcore::Arena arena;
    const std::size_t maxSize = (std::numeric_limits<std::size_t>::max)();

    EXPECT_THROW(arena.allocate(maxSize - 8, 1), std::bad_alloc);
    EXPECT_THROW(arena.allocate(1, maxSize), std::bad_alloc);
    EXPECT_THROW(arena.allocate(maxSize, 1), std::bad_alloc);

    // Failed requests leave the arena untouched and usable.
    EXPECT_EQ(0u, arena.blockCount());
    EXPECT_EQ(0u, arena.bytesAllocated());

    void* normal = arena.allocate(16, 64);
    ASSERT_NE(nullptr, normal);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(normal) % 64u);
    EXPECT_EQ(1u, arena.blockCount());
    EXPECT_EQ(16u, arena.bytesAllocated());

    // A failed request on a populated arena does not disturb existing blocks.
    EXPECT_THROW(arena.allocate(maxSize - 8, 1), std::bad_alloc);
    void* second = arena.allocate(8, 8);
    ASSERT_NE(nullptr, second);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(second) % 8u);
    EXPECT_EQ(1u, arena.blockCount());
    EXPECT_EQ(24u, arena.bytesAllocated());

    arena.reset();
    void* overAligned = arena.allocate(8, 4096);
    ASSERT_NE(nullptr, overAligned);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(overAligned) % 4096u);
}

TEST(ArenaTest, CreatesNonTrivialObject) {
    bbcore::Arena arena;
    std::string* text = arena.create<std::string>("hello arena");
    ASSERT_NE(nullptr, text);
    EXPECT_EQ("hello arena", *text);
    EXPECT_EQ(0u, reinterpret_cast<std::uintptr_t>(text) % alignof(std::string));
    EXPECT_GT(arena.bytesAllocated(), 0u);
}
