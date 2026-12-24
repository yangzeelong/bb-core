#include <bbcore/stdx/TypeTraits.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

// Instantiating this trait is a hard error, so it may only appear in a
// conjunction/disjunction that short-circuits before reaching it.
template <typename T>
struct Poisoned {
    using type = typename T::thisMemberDoesNotExist;
};

template <typename T>
using HasSize = decltype(std::declval<const T&>().size());

enum class Small : std::uint8_t { kZero = 0, kMax = 255 };

enum class Wide : std::int64_t { kMin = -9000000000LL };

}  // namespace

TEST(TypeTraitsTest, VoidTMapsAnyPackToVoid) {
    EXPECT_TRUE((std::is_same<bbcore::void_t<int>, void>::value));
    EXPECT_TRUE((std::is_same<bbcore::void_t<int, double, char>, void>::value));
    EXPECT_TRUE((std::is_same<bbcore::void_t<>, void>::value));
}

TEST(TypeTraitsTest, ConjunctionShortCircuits) {
    EXPECT_TRUE((bbcore::conjunction<>::value));
    EXPECT_TRUE((bbcore::conjunction<std::true_type>::value));
    EXPECT_TRUE((bbcore::conjunction<std::true_type, std::true_type>::value));
    EXPECT_FALSE((bbcore::conjunction<std::true_type, std::false_type>::value));
    // The second trait would be ill-formed if it were instantiated.
    EXPECT_FALSE((bbcore::conjunction<std::false_type, Poisoned<int>>::value));
}

TEST(TypeTraitsTest, DisjunctionShortCircuits) {
    EXPECT_FALSE((bbcore::disjunction<>::value));
    EXPECT_TRUE((bbcore::disjunction<std::false_type, std::true_type>::value));
    EXPECT_FALSE((bbcore::disjunction<std::false_type, std::false_type>::value));
    // The second trait would be ill-formed if it were instantiated.
    EXPECT_TRUE((bbcore::disjunction<std::true_type, Poisoned<int>>::value));
}

TEST(TypeTraitsTest, NegationInverts) {
    EXPECT_FALSE((bbcore::negation<std::true_type>::value));
    EXPECT_TRUE((bbcore::negation<std::false_type>::value));
    EXPECT_TRUE((bbcore::negation<bbcore::conjunction<std::false_type>>::value));
}

TEST(TypeTraitsTest, IsDetectedFindsMemberFunctions) {
    EXPECT_TRUE((bbcore::isDetected<HasSize, std::vector<int>>::value));
    EXPECT_FALSE((bbcore::isDetected<HasSize, int>::value));
    EXPECT_FALSE((bbcore::isDetected<HasSize, double>::value));
}

TEST(TypeTraitsTest, DetectorFallsBackToDefault) {
    EXPECT_TRUE((std::is_same<bbcore::detector<void, HasSize, int>::type, void>::value));
    EXPECT_TRUE((std::is_same<bbcore::detector<void, HasSize, std::vector<int>>::type,
                              std::vector<int>::size_type>::value));
    EXPECT_FALSE((bbcore::detector<void, HasSize, int>::value_t::value));
    EXPECT_TRUE((bbcore::detector<void, HasSize, std::vector<int>>::value_t::value));
}

TEST(TypeTraitsTest, ToUnderlyingReturnsEnumValue) {
    EXPECT_EQ(255, static_cast<int>(bbcore::toUnderlying(Small::kMax)));
    EXPECT_EQ(0, static_cast<int>(bbcore::toUnderlying(Small::kZero)));
    EXPECT_EQ(-9000000000LL, bbcore::toUnderlying(Wide::kMin));
    EXPECT_TRUE((std::is_same<decltype(bbcore::toUnderlying(Small::kZero)),
                              std::uint8_t>::value));
    EXPECT_TRUE((std::is_same<decltype(bbcore::toUnderlying(Wide::kMin)),
                              std::int64_t>::value));
}
