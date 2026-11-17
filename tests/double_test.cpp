// Values from doubles (BIGINT-4, BIGINT-5) and exact comparison with doubles
// (BIGINT-10).
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"
#include "support/decimal_reference.h"

namespace {

using gyldan::bigint::BigInt;
using gyldan::bigint::DoubleFault;
using gyldan::bigint::InvalidDouble;
using gyldan::bigint::Sign;
namespace reference = gyldan::bigint::testing;

using Limits = std::numeric_limits<double>;

constexpr double infinity = Limits::infinity();

// Exponents of the powers of two a double holds as finite values.
constexpr int largest_double_exponent = Limits::max_exponent - 1;

// The largest finite double, 2^1024 - 2^971, in decimal by the reference.
std::string largest_double_decimal() {
    return reference::subtract(reference::power_of_two(1024), reference::power_of_two(971));
}

TEST(FromDouble, IntegralValuesAreExact) {
    EXPECT_EQ(BigInt::from_double(1.0).to_string(), "1");
    EXPECT_EQ(BigInt::from_double(-3.0).to_string(), "-3");
    EXPECT_EQ(BigInt::from_double(255.0).to_string(), "255");
    EXPECT_EQ(BigInt::from_double(256.0).to_string(), "256");
    EXPECT_EQ(BigInt::from_double(1e20).to_string(), "100000000000000000000");
    EXPECT_EQ(BigInt::from_double(-1e20).to_string(), "-100000000000000000000");
    EXPECT_EQ(BigInt::from_double(9007199254740991.0).to_string(), "9007199254740991");
    EXPECT_EQ(BigInt::from_double(9007199254740992.0).to_string(), "9007199254740992");
    EXPECT_EQ(BigInt::from_double(9007199254740994.0).to_string(), "9007199254740994");
    EXPECT_EQ(BigInt::from_double(std::ldexp(1.0, 200)).to_string(), reference::power_of_two(200));
    EXPECT_EQ(BigInt::from_double(Limits::max()).to_string(), largest_double_decimal());
    EXPECT_EQ(BigInt::from_double(Limits::lowest()).to_string(),
              reference::negative(largest_double_decimal()));
}

TEST(FromDouble, EveryPowerOfTwo) {
    std::string power = "1";
    std::string power_above = reference::power_of_two(Limits::digits); // power * 2^digits
    for (int exponent = 0; exponent <= largest_double_exponent; ++exponent) {
        SCOPED_TRACE(exponent);
        const double value = std::ldexp(1.0, exponent);
        ASSERT_EQ(BigInt::from_double(value).to_string(), power);
        ASSERT_EQ(BigInt::from_double(-value).to_string(), reference::negative(power));
        // The largest multiple of this power whose significand is all ones.
        const double all_ones = std::ldexp(std::ldexp(1.0, Limits::digits) - 1.0, exponent);
        if (std::isfinite(all_ones)) {
            ASSERT_EQ(BigInt::from_double(all_ones).to_string(),
                      reference::subtract(power_above, power));
        }
        power = reference::add(power, power);
        power_above = reference::add(power_above, power_above);
    }
}

TEST(FromDouble, BothZerosGiveZero) {
    EXPECT_EQ(BigInt::from_double(0.0), BigInt());
    EXPECT_EQ(BigInt::from_double(-0.0), BigInt());
    EXPECT_EQ(BigInt::from_double(-0.0).sign(), Sign::non_negative);
}

void expect_refused(double value, DoubleFault reason) {
    SCOPED_TRACE(::testing::Message() << value);
    try {
        (void)BigInt::from_double(value);
        ADD_FAILURE() << "from_double accepted the value";
    } catch (const InvalidDouble &error) {
        EXPECT_EQ(error.reason(), reason);
    }
    EXPECT_THROW((void)BigInt::from_double(value), std::domain_error);
}

TEST(FromDouble, EveryRefusalHasItsReason) {
    expect_refused(Limits::quiet_NaN(), DoubleFault::not_a_number);
    expect_refused(-Limits::quiet_NaN(), DoubleFault::not_a_number);
    expect_refused(Limits::signaling_NaN(), DoubleFault::not_a_number);
    expect_refused(infinity, DoubleFault::infinite);
    expect_refused(-infinity, DoubleFault::infinite);
    for (const double fractional :
         {0.5, -0.5, 1.5, -2.5, 0.1, 2251799813685248.5, -2251799813685248.5,
          std::nextafter(4503599627370496.0, 0.0), Limits::min(), -Limits::min(),
          Limits::denorm_min(), -Limits::denorm_min(), Limits::epsilon()}) {
        expect_refused(fractional, DoubleFault::fractional);
    }
}

TEST(CompareDouble, NaNIsUnordered) {
    for (const BigInt &value :
         {BigInt(), BigInt::from_int64(1), BigInt::from_int64(-1),
          BigInt::from_magnitude(Sign::negative, std::vector<std::uint8_t>(500, 0xAB))}) {
        EXPECT_EQ(value.compare(Limits::quiet_NaN()), std::partial_ordering::unordered);
        EXPECT_EQ(value.compare(-Limits::quiet_NaN()), std::partial_ordering::unordered);
        EXPECT_EQ(value.compare(Limits::signaling_NaN()), std::partial_ordering::unordered);
    }
}

TEST(CompareDouble, InfinitiesBoundEveryValue) {
    const BigInt huge = BigInt::parse(reference::power_of_two(5000));
    for (const BigInt &value :
         {BigInt(), huge, huge.negated(), BigInt::from_double(Limits::max())}) {
        EXPECT_EQ(value.compare(infinity), std::partial_ordering::less);
        EXPECT_EQ(value.compare(-infinity), std::partial_ordering::greater);
    }
    EXPECT_EQ(huge.compare(Limits::max()), std::partial_ordering::greater);
    EXPECT_EQ(huge.negated().compare(Limits::lowest()), std::partial_ordering::less);
}

TEST(CompareDouble, ZerosAndTheSmallestDoubles) {
    const BigInt zero;
    EXPECT_EQ(zero.compare(0.0), std::partial_ordering::equivalent);
    EXPECT_EQ(zero.compare(-0.0), std::partial_ordering::equivalent);
    EXPECT_EQ(zero.compare(Limits::denorm_min()), std::partial_ordering::less);
    EXPECT_EQ(zero.compare(-Limits::denorm_min()), std::partial_ordering::greater);
    EXPECT_EQ(BigInt::from_int64(1).compare(0.0), std::partial_ordering::greater);
    EXPECT_EQ(BigInt::from_int64(-1).compare(-0.0), std::partial_ordering::less);
    EXPECT_EQ(BigInt::from_int64(1).compare(Limits::denorm_min()), std::partial_ordering::greater);
    EXPECT_EQ(BigInt::from_int64(-1).compare(-Limits::denorm_min()), std::partial_ordering::less);
    EXPECT_EQ(BigInt::from_int64(1).compare(-Limits::denorm_min()), std::partial_ordering::greater);
    EXPECT_EQ(BigInt::from_int64(-1).compare(Limits::denorm_min()), std::partial_ordering::less);
}

TEST(CompareDouble, RationalVectors) {
    const struct {
        std::int64_t integer;
        double other;
        std::partial_ordering expected;
    } cases[] = {
        {1, 1.5, std::partial_ordering::less},
        {2, 1.5, std::partial_ordering::greater},
        {-1, -1.5, std::partial_ordering::greater},
        {-2, -1.5, std::partial_ordering::less},
        {0, 0.5, std::partial_ordering::less},
        {0, -0.5, std::partial_ordering::greater},
        {1, 0.9999999999999999, std::partial_ordering::greater},
        {-1, -0.9999999999999999, std::partial_ordering::less},
        {-3, -3.0, std::partial_ordering::equivalent},
        {-3, -2.5, std::partial_ordering::less},
        {2251799813685248, 2251799813685248.5, std::partial_ordering::less},
        {2251799813685249, 2251799813685248.5, std::partial_ordering::greater},
        {-2251799813685248, -2251799813685248.5, std::partial_ordering::greater},
        {-2251799813685249, -2251799813685248.5, std::partial_ordering::less},
        {5, -5.0, std::partial_ordering::greater},
        {-5, 5.0, std::partial_ordering::less},
    };

    for (const auto &c : cases) {
        SCOPED_TRACE(::testing::Message() << c.integer << " vs " << c.other);
        EXPECT_EQ(BigInt::from_int64(c.integer).compare(c.other), c.expected);
    }
}

TEST(CompareDouble, LargestExactIntegersOfADouble) {
    const BigInt below = BigInt::parse("9007199254740991"); // 2^53 - 1
    const BigInt at = BigInt::parse("9007199254740992");    // 2^53
    const BigInt above = BigInt::parse("9007199254740993"); // 2^53 + 1, which no double holds
    const double two_53 = 9007199254740992.0;
    const double next = 9007199254740994.0;
    EXPECT_EQ(below.compare(two_53), std::partial_ordering::less);
    EXPECT_EQ(at.compare(two_53), std::partial_ordering::equivalent);
    EXPECT_EQ(above.compare(two_53), std::partial_ordering::greater);
    EXPECT_EQ(above.compare(next), std::partial_ordering::less);
    EXPECT_EQ(above.negated().compare(-two_53), std::partial_ordering::less);
    EXPECT_EQ(above.negated().compare(-next), std::partial_ordering::greater);
    EXPECT_EQ(below.compare(9007199254740991.0), std::partial_ordering::equivalent);
    const BigInt largest = BigInt::parse(largest_double_decimal());
    EXPECT_EQ(largest.compare(Limits::max()), std::partial_ordering::equivalent);
    EXPECT_EQ(
        BigInt::parse(reference::subtract(largest_double_decimal(), "1")).compare(Limits::max()),
        std::partial_ordering::less);
    EXPECT_EQ(BigInt::parse(reference::add(largest_double_decimal(), "1")).compare(Limits::max()),
              std::partial_ordering::greater);
    EXPECT_EQ(largest.negated().compare(Limits::lowest()), std::partial_ordering::equivalent);
}

// Around every power of two a double holds: the power itself, the integers
// either side of it, and the doubles either side of it.
TEST(CompareDouble, AroundEveryPowerOfTwo) {
    std::string power = "1";
    for (int exponent = 0; exponent <= largest_double_exponent; ++exponent) {
        SCOPED_TRACE(exponent);
        const double value = std::ldexp(1.0, exponent);
        const double up = std::nextafter(value, infinity);
        const double down = std::nextafter(value, 0.0);
        const BigInt at = BigInt::parse(power);
        const BigInt one_above = BigInt::parse(reference::add(power, "1"));
        const BigInt one_below = BigInt::parse(reference::subtract(power, "1"));
        for (const bool negative : {false, true}) {
            const double sign = negative ? -1.0 : 1.0;
            const auto signed_value = [negative](const BigInt &magnitude) {
                return negative ? magnitude.negated() : magnitude;
            };
            const auto mirrored = [negative](std::partial_ordering order) {
                return negative ? 0 <=> order : order;
            };
            ASSERT_EQ(signed_value(at).compare(sign * value), std::partial_ordering::equivalent);
            ASSERT_EQ(signed_value(at).compare(sign * up), mirrored(std::partial_ordering::less));
            ASSERT_EQ(signed_value(at).compare(sign * down),
                      mirrored(std::partial_ordering::greater));
            ASSERT_EQ(signed_value(one_above).compare(sign * value),
                      mirrored(std::partial_ordering::greater));
            ASSERT_EQ(signed_value(one_below).compare(sign * value),
                      mirrored(std::partial_ordering::less));
        }
        power = reference::add(power, power);
    }
}

TEST(CompareDouble, AgreesWithOrderForIntegralDoubles) {
    const std::vector<double> doubles = {0.0,   1.0,  -1.0,  255.0, 256.0, 1e15,
                                         -1e15, 1e20, -1e20, 1e300, -1e300};
    for (const double left : doubles) {
        const BigInt value = BigInt::from_double(left);
        for (const double right : doubles) {
            SCOPED_TRACE(::testing::Message() << left << " vs " << right);
            EXPECT_EQ(value.compare(right), value <=> BigInt::from_double(right));
            EXPECT_EQ(value.compare(right), left <=> right);
        }
    }
}

} // namespace
