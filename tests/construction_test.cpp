// Construction, one form per value, 64-bit limits, negation and the value
// lifecycle (BIGINT-3, BIGINT-4, BIGINT-7, BIGINT-11).
#include <concepts>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"

namespace {

using gyldan::bigint::BigInt;
using gyldan::bigint::Sign;

using Bytes = std::vector<std::uint8_t>;

constexpr std::int64_t int64_min = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t int64_max = std::numeric_limits<std::int64_t>::max();
constexpr std::uint64_t uint64_max = std::numeric_limits<std::uint64_t>::max();

// The public type has negation and nothing else of arithmetic (BIGINT-11),
// and converts to and from nothing implicitly.
template<class T>
concept has_arithmetic = requires(T a, T b) { a + b; } || requires(T a, T b) { a - b; } ||
                         requires(T a, T b) { a * b; } || requires(T a, T b) { a / b; } ||
                         requires(T a, T b) { a % b; } || requires(T a) { -a; } || requires(T a) { ++a; } ||
                         requires(T a) { --a; } || requires(T a, T b) { a += b; } || requires(T a, T b) { a -= b; };
static_assert(!has_arithmetic<BigInt>);
static_assert(!std::is_convertible_v<BigInt, bool>);
static_assert(!std::is_constructible_v<bool, BigInt>);
static_assert(!std::is_convertible_v<double, BigInt>);
static_assert(!std::is_convertible_v<std::int64_t, BigInt>);
static_assert(!std::is_constructible_v<BigInt, double>);
static_assert(!std::is_constructible_v<BigInt, std::int64_t>);
static_assert(std::regular<BigInt>);
static_assert(std::totally_ordered<BigInt>);
static_assert(std::is_nothrow_default_constructible_v<BigInt>);
static_assert(std::is_nothrow_move_constructible_v<BigInt>);
static_assert(std::is_nothrow_move_assignable_v<BigInt>);
static_assert(noexcept(std::declval<const BigInt&>().to_int64()));
static_assert(noexcept(std::declval<const BigInt&>().sign()));
static_assert(noexcept(std::declval<const BigInt&>().is_zero()));
static_assert(std::same_as<decltype(std::declval<const BigInt&>() <=> std::declval<const BigInt&>()),
                           std::strong_ordering>);
static_assert(std::same_as<decltype(std::declval<const BigInt&>().compare(0.0)), std::partial_ordering>);

void expect_canonical_zero(const BigInt& value) {
    EXPECT_TRUE(value.is_zero());
    EXPECT_EQ(value.sign(), Sign::non_negative);
    EXPECT_EQ(value, BigInt());
    EXPECT_TRUE(value.magnitude().empty());
    EXPECT_TRUE(value.stored_magnitude().empty());
    EXPECT_EQ(value.to_string(), "0");
    EXPECT_EQ(value.to_int64(), std::int64_t{0});
}

TEST(Construction, ZeroMadeEveryWayHasOneForm) {
    const Bytes zeros{0, 0, 0};
    const Bytes empty;
    for (const BigInt& zero : {
             BigInt(),
             BigInt::from_int64(0),
             BigInt::from_uint64(0),
             BigInt::parse("0"),
             BigInt::parse("-0"),
             BigInt::parse("+0"),
             BigInt::parse("-000"),
             BigInt::from_double(0.0),
             BigInt::from_double(-0.0),
             BigInt::from_magnitude(Sign::negative, empty),
             BigInt::from_magnitude(Sign::negative, zeros),
             BigInt::from_stored_magnitude(Sign::negative, empty),
             BigInt::from_stored_magnitude(Sign::negative, zeros),
             BigInt().negated(),
         }) {
        expect_canonical_zero(zero);
    }
}

TEST(Construction, SignedLimitsRoundTrip) {
    for (const std::int64_t value : {int64_min, int64_min + 1, std::int64_t{-4294967297}, std::int64_t{-256},
                                     std::int64_t{-255}, std::int64_t{-1}, std::int64_t{0}, std::int64_t{1},
                                     std::int64_t{255}, std::int64_t{256}, std::int64_t{4294967296}, int64_max - 1,
                                     int64_max}) {
        const BigInt made = BigInt::from_int64(value);
        EXPECT_EQ(made.to_int64(), value);
        EXPECT_EQ(made.to_string(), std::to_string(value));
        EXPECT_EQ(BigInt::parse(std::to_string(value)), made);
        EXPECT_EQ(made.sign(), value < 0 ? Sign::negative : Sign::non_negative);
    }
}

TEST(Construction, ValuesOneBeyondTheSignedLimitsDoNotFit) {
    EXPECT_EQ(BigInt::parse("9223372036854775807").to_int64(), int64_max);
    EXPECT_EQ(BigInt::parse("9223372036854775808").to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::parse("-9223372036854775808").to_int64(), int64_min);
    EXPECT_EQ(BigInt::parse("-9223372036854775809").to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::from_uint64(static_cast<std::uint64_t>(int64_max) + 1).to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::from_int64(int64_min).negated().to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::parse("18446744073709551616").to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::parse("-18446744073709551616").to_int64(), std::nullopt);
}

TEST(Construction, UnsignedMaximumGivesItsExactText) {
    const BigInt largest = BigInt::from_uint64(uint64_max);
    EXPECT_EQ(largest.to_string(), "18446744073709551615");
    EXPECT_EQ(largest.magnitude(), Bytes(8, 0xFF));
    EXPECT_EQ(largest.to_int64(), std::nullopt);
    EXPECT_EQ(BigInt::from_uint64(0x0102030405060708).magnitude(), (Bytes{8, 7, 6, 5, 4, 3, 2, 1}));
}

TEST(Construction, NegationIsTheOnlyArithmetic) {
    const BigInt big = BigInt::parse("123456789012345678901234567890");
    EXPECT_EQ(big.negated().to_string(), "-123456789012345678901234567890");
    EXPECT_EQ(big.negated().negated(), big);
    EXPECT_EQ(big.negated().magnitude(), big.magnitude());
    EXPECT_EQ(big.negated().sign(), Sign::negative);
    EXPECT_EQ(big.to_string(), "123456789012345678901234567890");
    EXPECT_EQ(BigInt::from_int64(int64_min).negated().to_string(), "9223372036854775808");
}

TEST(Lifecycle, CopiesAreIndependent) {
    BigInt original = BigInt::parse("-98765432109876543210");
    const BigInt copy = original;
    original = BigInt::from_int64(7);
    EXPECT_EQ(copy.to_string(), "-98765432109876543210");
    EXPECT_EQ(original.to_string(), "7");
}

TEST(Lifecycle, MovedFromValueIsCanonicalZero) {
    BigInt source = BigInt::parse("-98765432109876543210");
    const BigInt moved(std::move(source));
    EXPECT_EQ(moved.to_string(), "-98765432109876543210");
    expect_canonical_zero(source);  // NOLINT(bugprone-use-after-move): the state after a move is specified

    BigInt assigned_from = BigInt::parse("-5");
    BigInt target = BigInt::parse("12345678901234567890123");
    target = std::move(assigned_from);
    EXPECT_EQ(target.to_string(), "-5");
    expect_canonical_zero(assigned_from);  // NOLINT(bugprone-use-after-move)
}

TEST(Lifecycle, SelfAssignmentKeepsTheValue) {
    BigInt value = BigInt::parse("-340282366920938463463374607431768211456");
    BigInt& alias = value;
    value = alias;
    EXPECT_EQ(value.to_string(), "-340282366920938463463374607431768211456");
    value = std::move(alias);
    EXPECT_EQ(value.to_string(), "-340282366920938463463374607431768211456");
}

}  // namespace
