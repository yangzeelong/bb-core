#pragma once

// TypeTraits.hpp — C++14 backports of the C++17 <type_traits> utilities used
// across the library: void_t, conjunction/disjunction/negation and the
// detection idiom, plus a small helper for enum underlying types.

#include <type_traits>

namespace bbcore {

namespace detail {

// Indirect alias so `void_t` stays well-formed on compilers that have not
// implemented CWG 1558 (unused parameters in alias templates).
template <typename...>
struct MakeVoid {
    using type = void;
};

}  // namespace detail

// Maps any well-formed parameter pack to `void`; the canonical SFINAE hook.
template <typename... Ts>
using void_t = typename detail::MakeVoid<Ts...>::type;

// Logical AND over a pack of traits, short-circuiting on the first false one:
// the remaining traits are never instantiated.
template <typename...>
struct conjunction : std::true_type {};

template <typename B1>
struct conjunction<B1> : B1 {};

template <typename B1, typename... Bn>
struct conjunction<B1, Bn...>
    : std::conditional<bool(B1::value), conjunction<Bn...>, B1>::type {};

// Logical OR over a pack of traits, short-circuiting on the first true one.
template <typename...>
struct disjunction : std::false_type {};

template <typename B1>
struct disjunction<B1> : B1 {};

template <typename B1, typename... Bn>
struct disjunction<B1, Bn...>
    : std::conditional<bool(B1::value), B1, disjunction<Bn...>>::type {};

// Logical NOT of a single trait.
template <typename B>
struct negation : std::integral_constant<bool, !bool(B::value)> {};

namespace detail {

template <typename Default, typename AlwaysVoid, template <typename...> class Op,
          typename... Args>
struct Detector {
    using value_t = std::false_type;
    using type = Default;
};

template <typename Default, template <typename...> class Op, typename... Args>
struct Detector<Default, void_t<Op<Args...>>, Op, Args...> {
    using value_t = std::true_type;
    using type = Op<Args...>;
};

}  // namespace detail

// Detection idiom: `detector<Default, Op, Args...>::type` is `Op<Args...>` when
// that expression is well-formed and `Default` otherwise; `::value_t` is the
// matching bool trait.
template <typename Default, template <typename...> class Op, typename... Args>
using detector = detail::Detector<Default, void, Op, Args...>;

// `isDetected<Op, Args...>` is `std::true_type` when `Op<Args...>` is
// well-formed and `std::false_type` otherwise.
template <template <typename...> class Op, typename... Args>
using isDetected = typename detail::Detector<void, void, Op, Args...>::value_t;

namespace detail {

// Only enums have an underlying type; the primary template keeps the
// static_assert in `toUnderlying` reachable instead of failing on
// `std::underlying_type<T>::type` first.
template <typename E, bool = std::is_enum<E>::value>
struct UnderlyingType {
    using type = typename std::underlying_type<E>::type;
};

template <typename E>
struct UnderlyingType<E, false> {
    using type = void;
};

}  // namespace detail

// Underlying integral type of an enum, as `static_cast` would produce it.
template <typename E>
constexpr typename detail::UnderlyingType<E>::type toUnderlying(E value) noexcept {
    static_assert(std::is_enum<E>::value, "toUnderlying requires an enum type");
    return static_cast<typename detail::UnderlyingType<E>::type>(value);
}

}  // namespace bbcore
