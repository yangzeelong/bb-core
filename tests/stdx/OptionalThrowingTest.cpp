#include "bbcore/stdx/Optional.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <utility>

namespace {

struct ThrowingCopy {
    static int copiesLeft;
    static int constructed;
    static int destroyed;

    ThrowingCopy() { ++constructed; }

    ThrowingCopy(const ThrowingCopy&) {
        if (copiesLeft <= 0) {
            throw std::runtime_error("ThrowingCopy: copy failed");
        }
        --copiesLeft;
        ++constructed;
    }

    ~ThrowingCopy() { ++destroyed; }

    static void ResetCounters(int copies) {
        copiesLeft = copies;
        constructed = 0;
        destroyed = 0;
    }
};

int ThrowingCopy::copiesLeft = 0;
int ThrowingCopy::constructed = 0;
int ThrowingCopy::destroyed = 0;

TEST(OptionalThrowingTest, ResetLeavesOptionalEmptyWhenConstructionThrows) {
    ThrowingCopy::ResetCounters(0);

    Optional<ThrowingCopy> optional;
    ASSERT_FALSE(optional.hasValue());

    EXPECT_THROW(optional.reset(ThrowingCopy()), std::runtime_error);
    EXPECT_FALSE(optional.hasValue());

    const int destroyedBefore = ThrowingCopy::destroyed;
    optional.reset();
    EXPECT_EQ(ThrowingCopy::destroyed, destroyedBefore);
}

TEST(OptionalThrowingTest, CopyAssignmentLeavesDestinationEmptyWhenCopyThrows) {
    ThrowingCopy::ResetCounters(10);

    Optional<ThrowingCopy> source;
    source.reset(ThrowingCopy());
    ASSERT_TRUE(source.hasValue());

    Optional<ThrowingCopy> destination;
    destination.reset(ThrowingCopy());
    ASSERT_TRUE(destination.hasValue());

    ThrowingCopy::copiesLeft = 0;
    EXPECT_THROW(destination = source, std::runtime_error);
    EXPECT_FALSE(destination.hasValue());
    EXPECT_TRUE(source.hasValue());
}

TEST(OptionalThrowingTest, CopyConstructionFailureKeepsSourceValid) {
    ThrowingCopy::ResetCounters(1);

    Optional<ThrowingCopy> source;
    source.reset(ThrowingCopy());
    ASSERT_TRUE(source.hasValue());

    ThrowingCopy::copiesLeft = 0;
    EXPECT_THROW(Optional<ThrowingCopy> copy(source), std::runtime_error);
    EXPECT_TRUE(source.hasValue());
}

TEST(OptionalThrowingTest, MapTransformsPresentValue) {
    Optional<int> value(21);

    Optional<int> doubled = value.map([](int input) { return input * 2; });
    ASSERT_TRUE(doubled.hasValue());
    EXPECT_EQ(42, doubled.value());
    EXPECT_TRUE(value.hasValue());

    Optional<int> empty;
    Optional<int> mapped = empty.map([](int input) { return input * 2; });
    EXPECT_FALSE(mapped.hasValue());
}

TEST(OptionalThrowingTest, AndThenChainsPresentValue) {
    Optional<int> value(20);

    Optional<int> chained = value.andThen([](int input) { return Optional<int>(input + 22); });
    ASSERT_TRUE(chained.hasValue());
    EXPECT_EQ(42, chained.value());

    Optional<int> empty;
    Optional<int> skipped = empty.andThen([](int input) { return Optional<int>(input); });
    EXPECT_FALSE(skipped.hasValue());
}

TEST(OptionalThrowingTest, FilterKeepsMatchingValue) {
    Optional<int> value(10);

    Optional<int> kept = value.filter([](int input) { return input > 5; });
    ASSERT_TRUE(kept.hasValue());
    EXPECT_EQ(10, kept.value());

    EXPECT_FALSE(value.filter([](int input) { return input > 50; }).hasValue());

    Optional<int> empty;
    EXPECT_FALSE(empty.filter([](int) { return true; }).hasValue());
}

TEST(OptionalThrowingTest, TakeMovesValueOut) {
    Optional<std::string> value(std::string("payload"));

    EXPECT_EQ("payload", value.take());
    EXPECT_FALSE(value.hasValue());

    Optional<std::string> empty;
    EXPECT_THROW(empty.take(), std::runtime_error);
    EXPECT_FALSE(empty.hasValue());
}

TEST(OptionalThrowingTest, ReplaceSwapsValue) {
    Optional<int> value(1);

    Optional<int>& same = value.replace(2);
    EXPECT_EQ(&value, &same);
    ASSERT_TRUE(value.hasValue());
    EXPECT_EQ(2, value.value());

    Optional<int> empty;
    empty.replace(3);
    ASSERT_TRUE(empty.hasValue());
    EXPECT_EQ(3, empty.value());
}

TEST(OptionalThrowingTest, EqualityComparesPresenceAndValue) {
    Optional<int> first(1);
    Optional<int> same(1);
    Optional<int> other(2);
    Optional<int> empty;

    EXPECT_TRUE(first == same);
    EXPECT_FALSE(first != same);
    EXPECT_FALSE(first == other);
    EXPECT_TRUE(first != other);

    EXPECT_TRUE(empty == Optional<int>());
    EXPECT_FALSE(empty != Optional<int>());

    EXPECT_FALSE(first == empty);
    EXPECT_TRUE(first != empty);
}

} // namespace
