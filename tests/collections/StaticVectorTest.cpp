#include <bbcore/collections/StaticVector.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

// Tracks construction/destruction so the tests can prove that every element is
// destroyed exactly once and in reverse order.
struct Counted {
    static int liveCount;
    static int constructedCount;
    static int destroyedCount;
    static std::vector<int> destructionOrder;

    explicit Counted(int value) : value(value) {
        ++liveCount;
        ++constructedCount;
    }

    Counted(const Counted& other) : value(other.value) {
        ++liveCount;
        ++constructedCount;
    }

    Counted(Counted&& other) noexcept : value(other.value) {
        ++liveCount;
        ++constructedCount;
    }

    Counted& operator=(const Counted&) = default;
    Counted& operator=(Counted&&) = default;

    ~Counted() {
        --liveCount;
        ++destroyedCount;
        destructionOrder.push_back(value);
    }

    int value;
};

int Counted::liveCount = 0;
int Counted::constructedCount = 0;
int Counted::destroyedCount = 0;
std::vector<int> Counted::destructionOrder;

void resetCounted() {
    Counted::liveCount = 0;
    Counted::constructedCount = 0;
    Counted::destroyedCount = 0;
    Counted::destructionOrder.clear();
}

struct NoDefault {
    explicit NoDefault(int value) : value(value) {}
    int value;
};

// Throws from its copy constructor after a configurable number of successful
// copies, so the tests can exercise the rollback paths.
struct Throwing {
    static int liveCount;
    static int copiesUntilThrow; // negative disables throwing

    explicit Throwing(int value) : value(value) { ++liveCount; }

    Throwing(const Throwing& other) : value(other.value) {
        if (copiesUntilThrow == 0) {
            throw std::runtime_error("Throwing: copy failed");
        }
        if (copiesUntilThrow > 0) {
            --copiesUntilThrow;
        }
        ++liveCount;
    }

    Throwing(Throwing&& other) noexcept : value(other.value) { ++liveCount; }

    ~Throwing() { --liveCount; }

    int value;
};

int Throwing::liveCount = 0;
int Throwing::copiesUntilThrow = -1;

void resetThrowing() {
    Throwing::liveCount = 0;
    Throwing::copiesUntilThrow = -1;
}

} // namespace

TEST(StaticVectorTest, PushBackAndAccess) {
    bbcore::StaticVector<int, 4> values;
    EXPECT_TRUE(values.empty());
    EXPECT_FALSE(values.full());
    EXPECT_EQ(0u, values.size());
    EXPECT_EQ(4u, values.capacity());

    EXPECT_TRUE(values.pushBack(1));
    EXPECT_TRUE(values.pushBack(2));

    EXPECT_EQ(2u, values.size());
    EXPECT_FALSE(values.empty());
    EXPECT_EQ(1, values.front());
    EXPECT_EQ(2, values.back());
    EXPECT_EQ(1, values[0]);
    EXPECT_EQ(2, values[1]);
    EXPECT_EQ(1, *values.data());
}

TEST(StaticVectorTest, RejectsPushBeyondCapacity) {
    bbcore::StaticVector<int, 3> values;
    EXPECT_TRUE(values.pushBack(1));
    EXPECT_TRUE(values.pushBack(2));
    EXPECT_TRUE(values.pushBack(3));
    EXPECT_TRUE(values.full());
    EXPECT_EQ(3u, values.capacity());

    EXPECT_FALSE(values.pushBack(4));
    EXPECT_EQ(3u, values.size());
    EXPECT_EQ(3, values.back());
    EXPECT_EQ(3, values[2]);
}

TEST(StaticVectorTest, EmplaceBackReturnsNullWhenFull) {
    bbcore::StaticVector<std::string, 2> values;
    EXPECT_NE(nullptr, values.emplaceBack("a"));
    EXPECT_NE(nullptr, values.emplaceBack(3u, 'b'));
    EXPECT_EQ("bbb", values[1]);

    EXPECT_EQ(nullptr, values.emplaceBack("c"));
    EXPECT_EQ(2u, values.size());
    EXPECT_EQ("bbb", values.back());
}

TEST(StaticVectorTest, PopBackAndClear) {
    bbcore::StaticVector<int, 4> values;
    values.pushBack(1);
    values.pushBack(2);

    values.popBack();
    EXPECT_EQ(1u, values.size());
    EXPECT_EQ(1, values.back());

    values.clear();
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(0u, values.size());
    EXPECT_EQ(4u, values.capacity());

    // The storage is reusable after clear().
    EXPECT_TRUE(values.pushBack(9));
    EXPECT_EQ(9, values.front());
}

TEST(StaticVectorTest, SupportsNonDefaultConstructibleTypes) {
    bbcore::StaticVector<NoDefault, 2> values;
    EXPECT_NE(nullptr, values.emplaceBack(7));
    EXPECT_TRUE(values.pushBack(NoDefault(8)));
    EXPECT_EQ(7, values[0].value);
    EXPECT_EQ(8, values[1].value);

    EXPECT_FALSE(values.pushBack(NoDefault(9)));
    EXPECT_EQ(2u, values.size());
}

TEST(StaticVectorTest, CopyIsIndependent) {
    bbcore::StaticVector<std::string, 3> original;
    original.pushBack(std::string("a"));
    original.pushBack(std::string("b"));

    bbcore::StaticVector<std::string, 3> copy = original;
    copy.pushBack(std::string("c"));

    EXPECT_EQ(2u, original.size());
    EXPECT_EQ(3u, copy.size());
    EXPECT_EQ("b", original.back());
    EXPECT_EQ("c", copy.back());
    EXPECT_EQ("a", copy.front());
}

TEST(StaticVectorTest, CopyAssignmentReplacesContents) {
    bbcore::StaticVector<int, 3> source;
    source.pushBack(1);
    source.pushBack(2);

    bbcore::StaticVector<int, 3> target;
    target.pushBack(7);
    target.pushBack(8);
    target.pushBack(9);

    target = source;
    EXPECT_EQ(2u, target.size());
    EXPECT_EQ(1, target[0]);
    EXPECT_EQ(2, target[1]);

    // Self-assignment must be a no-op (the alias keeps clang's
    // -Wself-assign-overloaded quiet).
    bbcore::StaticVector<int, 3>& alias = target;
    target = alias;
    EXPECT_EQ(2u, target.size());
    EXPECT_EQ(2, target.back());
}

TEST(StaticVectorTest, MoveLeavesSourceEmpty) {
    bbcore::StaticVector<std::string, 3> original;
    original.pushBack(std::string("x"));
    original.pushBack(std::string("y"));

    bbcore::StaticVector<std::string, 3> moved = std::move(original);

    EXPECT_EQ(2u, moved.size());
    EXPECT_EQ("x", moved[0]);
    EXPECT_EQ("y", moved[1]);
    EXPECT_EQ(0u, original.size());
    EXPECT_TRUE(original.empty());
}

TEST(StaticVectorTest, MoveAssignmentReplacesContents) {
    bbcore::StaticVector<std::string, 3> source;
    source.pushBack(std::string("m"));

    bbcore::StaticVector<std::string, 3> target;
    target.pushBack(std::string("old"));

    target = std::move(source);
    EXPECT_EQ(1u, target.size());
    EXPECT_EQ("m", target.front());
    EXPECT_EQ(0u, source.size());
}

TEST(StaticVectorTest, DestroysElementsInReverseOrder) {
    resetCounted();
    {
        bbcore::StaticVector<Counted, 4> values;
        values.emplaceBack(1);
        values.emplaceBack(2);
        values.emplaceBack(3);
        EXPECT_EQ(3, Counted::liveCount);

        values.popBack();
        EXPECT_EQ(2, Counted::liveCount);
        EXPECT_EQ(1, Counted::destroyedCount);
    }

    EXPECT_EQ(0, Counted::liveCount);
    EXPECT_EQ(3, Counted::constructedCount);
    EXPECT_EQ(3, Counted::destroyedCount);
    ASSERT_EQ(3u, Counted::destructionOrder.size());
    EXPECT_EQ(3, Counted::destructionOrder[0]);
    EXPECT_EQ(2, Counted::destructionOrder[1]);
    EXPECT_EQ(1, Counted::destructionOrder[2]);
}

TEST(StaticVectorTest, CopyAndMoveDestroyTheirOwnElements) {
    resetCounted();
    {
        bbcore::StaticVector<Counted, 2> original;
        original.emplaceBack(1);
        original.emplaceBack(2);

        bbcore::StaticVector<Counted, 2> copy = original;
        EXPECT_EQ(4, Counted::liveCount);

        // The move constructs two new elements and then clears the source.
        bbcore::StaticVector<Counted, 2> moved = std::move(original);
        EXPECT_EQ(4, Counted::liveCount);
        EXPECT_EQ(0u, original.size());
    }

    EXPECT_EQ(0, Counted::liveCount);
    EXPECT_EQ(6, Counted::constructedCount);
    EXPECT_EQ(6, Counted::destroyedCount);
}

TEST(StaticVectorTest, ThrowingEmplaceLeavesContainerUnchanged) {
    resetThrowing();
    bbcore::StaticVector<Throwing, 4> values;
    values.emplaceBack(1);
    values.emplaceBack(2);
    EXPECT_EQ(2, Throwing::liveCount);

    {
        const Throwing extra(3);
        Throwing::copiesUntilThrow = 0;
        EXPECT_THROW(values.emplaceBack(extra), std::runtime_error);
    }

    // m_size is bumped only after construction succeeds, so nothing changed.
    EXPECT_EQ(2u, values.size());
    EXPECT_EQ(2, Throwing::liveCount);
    EXPECT_EQ(1, values[0].value);
    EXPECT_EQ(2, values[1].value);
}

TEST(StaticVectorTest, ThrowingCopyConstructionRollsBack) {
    resetThrowing();
    bbcore::StaticVector<Throwing, 4> original;
    original.emplaceBack(1);
    original.emplaceBack(2);
    original.emplaceBack(3);
    EXPECT_EQ(3, Throwing::liveCount);

    // The first copy succeeds, the second throws: the partially built copy
    // must destroy what it already constructed.
    Throwing::copiesUntilThrow = 1;
    bool threw = false;
    try {
        bbcore::StaticVector<Throwing, 4> copy(original);
        (void)copy;
    } catch (const std::runtime_error&) {
        threw = true;
    }
    EXPECT_TRUE(threw);
    EXPECT_EQ(3, Throwing::liveCount);
    EXPECT_EQ(3u, original.size());
}

TEST(StaticVectorTest, ThrowingCopyAssignmentRollsBack) {
    resetThrowing();
    bbcore::StaticVector<Throwing, 4> source;
    source.emplaceBack(1);
    source.emplaceBack(2);
    source.emplaceBack(3);

    bbcore::StaticVector<Throwing, 4> target;
    target.emplaceBack(9);
    EXPECT_EQ(4, Throwing::liveCount);

    Throwing::copiesUntilThrow = 1;
    EXPECT_THROW(target = source, std::runtime_error);

    // The old contents were destroyed and the partial copy was rolled back;
    // the target is empty but still usable.
    EXPECT_EQ(3, Throwing::liveCount);
    EXPECT_TRUE(target.empty());
    Throwing::copiesUntilThrow = -1;
    EXPECT_TRUE(target.pushBack(Throwing(5)));
    EXPECT_EQ(1u, target.size());
    EXPECT_EQ(5, target.front().value);
}

TEST(StaticVectorTest, AtThrowsWhenOutOfRange) {
    bbcore::StaticVector<int, 4> values;
    values.pushBack(1);

    EXPECT_EQ(1, values.at(0));
    EXPECT_THROW(values.at(1), std::out_of_range);
    EXPECT_THROW(values.at(4), std::out_of_range);

    const bbcore::StaticVector<int, 4>& constRef = values;
    EXPECT_EQ(1, constRef.at(0));
    EXPECT_THROW(constRef.at(1), std::out_of_range);
}

TEST(StaticVectorTest, IteratesInOrder) {
    bbcore::StaticVector<int, 4> values;
    values.pushBack(1);
    values.pushBack(2);
    values.pushBack(3);

    int sum = 0;
    for (int value : values) {
        sum += value;
    }
    EXPECT_EQ(6, sum);
    EXPECT_EQ(3, static_cast<int>(std::distance(values.begin(), values.end())));

    const bbcore::StaticVector<int, 4>& constRef = values;
    int constSum = 0;
    for (const int& value : constRef) {
        constSum += value;
    }
    EXPECT_EQ(6, constSum);
    EXPECT_EQ(3, static_cast<int>(std::distance(constRef.cbegin(), constRef.cend())));
}

TEST(StaticVectorTest, ZeroCapacityNeverStores) {
    bbcore::StaticVector<int, 0> values;
    EXPECT_EQ(0u, values.size());
    EXPECT_EQ(0u, values.capacity());
    EXPECT_TRUE(values.empty());
    EXPECT_TRUE(values.full());

    EXPECT_FALSE(values.pushBack(1));
    EXPECT_EQ(nullptr, values.emplaceBack(1));
    EXPECT_EQ(0u, values.size());

    EXPECT_EQ(values.begin(), values.end());
    EXPECT_EQ(values.cbegin(), values.cend());

    values.clear();
    EXPECT_TRUE(values.empty());
}
