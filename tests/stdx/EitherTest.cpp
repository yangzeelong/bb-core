#include "bbcore/stdx/Either.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

using namespace bbcore;

TEST(EitherTest, BasicLeftAndRight) {
    const Either<int, std::string> left = Either<int, std::string>::left(42);
    EXPECT_TRUE(left.isValid());
    EXPECT_TRUE(left.isLeft());
    EXPECT_FALSE(left.isRight());
    EXPECT_EQ(left.leftValue(), 42);
    EXPECT_THROW(left.rightValue(), BadEitherAccess);

    Either<std::string, int> right = Either<std::string, int>::right(7);
    EXPECT_TRUE(right.isRight());
    EXPECT_EQ(right.rightValue(), 7);
    EXPECT_THROW(right.leftValue(), BadEitherAccess);

    right.rightValue() = 9;
    EXPECT_EQ(right.rightValue(), 9);

    // A string literal converts into the Left alternative.
    const Either<std::string, int> text = Either<std::string, int>::left("hello");
    EXPECT_EQ(text.leftValue(), "hello");
}

TEST(EitherTest, SameTypeAlternativesStayDistinct) {
    const Either<int, int> left = Either<int, int>::left(1);
    const Either<int, int> right = Either<int, int>::right(2);
    EXPECT_TRUE(left.isLeft());
    EXPECT_TRUE(right.isRight());
    EXPECT_EQ(left.leftValue(), 1);
    EXPECT_EQ(right.rightValue(), 2);
    EXPECT_THROW(left.rightValue(), BadEitherAccess);
    EXPECT_THROW(right.leftValue(), BadEitherAccess);
}

TEST(EitherTest, MatchWorksOnMutableAndConst) {
    Either<std::string, int> value = Either<std::string, int>::left("abc");
    const int length = value.match(
        [](std::string& text) -> int {
            text += "!";
            return static_cast<int>(text.size());
        },
        [](int& number) -> int { return number; });
    EXPECT_EQ(length, 4);
    EXPECT_EQ(value.leftValue(), "abc!");

    const Either<std::string, int>& constValue = value;
    const std::string rendered = constValue.match(
        [](const std::string& text) -> std::string { return "left:" + text; },
        [](const int& number) -> std::string { return "right:" + std::to_string(number); });
    EXPECT_EQ(rendered, "left:abc!");

    const Either<std::string, int> number = Either<std::string, int>::right(123);
    const std::string other = number.match(
        [](const std::string& text) -> std::string { return "left:" + text; },
        [](const int& n) -> std::string { return "right:" + std::to_string(n); });
    EXPECT_EQ(other, "right:123");
}

TEST(EitherTest, CopyAndMoveAssignments) {
    Either<std::string, int> a = Either<std::string, int>::left("one");
    Either<std::string, int> b = a;
    EXPECT_TRUE(b.isLeft());
    EXPECT_EQ(b.leftValue(), "one");

    b = Either<std::string, int>::right(5);
    EXPECT_TRUE(b.isRight());
    EXPECT_EQ(b.rightValue(), 5);

    a = b;  // cross-alternative copy assignment
    EXPECT_TRUE(a.isRight());
    EXPECT_EQ(a.rightValue(), 5);

    Either<std::string, int> c = Either<std::string, int>::left("three");
    c = std::move(a);  // same-alternative move assignment
    EXPECT_TRUE(c.isRight());
    EXPECT_EQ(c.rightValue(), 5);

    c = Either<std::string, int>::left("four");  // cross-alternative move assignment
    EXPECT_TRUE(c.isLeft());
    EXPECT_EQ(c.leftValue(), "four");

    Either<std::string, int>& alias = c;
    c = alias;
    EXPECT_TRUE(c.isLeft());
    EXPECT_EQ(c.leftValue(), "four");
}

TEST(EitherTest, SupportsMoveOnlyAlternatives) {
    typedef Either<std::unique_ptr<int>, int> Value;
    Value left = Value::left(std::unique_ptr<int>(new int(11)));
    EXPECT_TRUE(left.isLeft());
    EXPECT_EQ(*left.leftValue(), 11);

    Value moved(std::move(left));
    EXPECT_TRUE(moved.isLeft());
    EXPECT_EQ(*moved.leftValue(), 11);

    Value other = Value::right(3);
    other = std::move(moved);
    EXPECT_TRUE(other.isLeft());
    EXPECT_EQ(*other.leftValue(), 11);

    const int result = other.match(
        [](const std::unique_ptr<int>& pointer) -> int { return *pointer; },
        [](const int& number) -> int { return number; });
    EXPECT_EQ(result, 11);
}

namespace {

struct ThrowingMove {
    static int aliveCount;
    static bool throwOnMove;

    int value;

    explicit ThrowingMove(int v) : value(v) { ++aliveCount; }
    ThrowingMove(const ThrowingMove& other) : value(other.value) { ++aliveCount; }
    ThrowingMove(ThrowingMove&& other) : value(other.value) {
        if (throwOnMove) {
            throw std::runtime_error("move failed");
        }
        ++aliveCount;
    }
    ThrowingMove& operator=(const ThrowingMove& other) {
        value = other.value;
        return *this;
    }
    ThrowingMove& operator=(ThrowingMove&& other) {
        value = other.value;
        return *this;
    }
    ~ThrowingMove() { --aliveCount; }
};

int ThrowingMove::aliveCount = 0;
bool ThrowingMove::throwOnMove = false;

} // namespace

TEST(EitherTest, HandlesThrowingMoveDuringAssignment) {
    ThrowingMove::aliveCount = 0;
    ThrowingMove::throwOnMove = false;
    {
        Either<ThrowingMove, int> left =
            Either<ThrowingMove, int>::left(ThrowingMove(1));
        Either<ThrowingMove, int> right = Either<ThrowingMove, int>::right(9);
        EXPECT_EQ(ThrowingMove::aliveCount, 1);

        ThrowingMove::throwOnMove = true;
        EXPECT_THROW(right = std::move(left), std::runtime_error);
        EXPECT_FALSE(right.isValid());
        EXPECT_FALSE(right.isLeft());
        EXPECT_FALSE(right.isRight());
        EXPECT_THROW(right.leftValue(), BadEitherAccess);
        EXPECT_THROW(right.rightValue(), BadEitherAccess);
        EXPECT_EQ(ThrowingMove::aliveCount, 1);

        ThrowingMove::throwOnMove = false;
    }
    EXPECT_EQ(ThrowingMove::aliveCount, 0);
}
