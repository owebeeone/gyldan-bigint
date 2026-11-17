// Exact total order of values (BIGINT-9), against a slow reference.
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"
#include "support/decimal_reference.h"

namespace {

using gyldan::bigint::BigInt;
using gyldan::bigint::Sign;
namespace reference = gyldan::bigint::testing;

constexpr std::uint64_t seed = 0x6779'6c64'616e'0001;

// A random canonical decimal string of mixed size and sign, made without
// the library.
std::string random_decimal(std::mt19937_64 &random) {
    std::uniform_int_distribution<int> length_of(1, 60);
    std::uniform_int_distribution<int> digit_of(0, 9);
    std::uniform_int_distribution<int> leading_of(1, 9);
    const int length = length_of(random);
    std::string digits(1, static_cast<char>('0' + leading_of(random)));
    for (int index = 1; index < length; ++index) {
        digits.push_back(static_cast<char>('0' + digit_of(random)));
    }
    if (length == 1 && random() % 8 == 0) {
        digits = "0";
    }
    return random() % 2 == 0 ? digits : reference::negative(digits);
}

std::strong_ordering reference_order_of_indices(std::size_t left, std::size_t right) {
    return left <=> right;
}

TEST(Order, RandomValuesAgreeWithTheReference) {
    SCOPED_TRACE(::testing::Message() << "seed " << seed);
    std::mt19937_64 random(seed);
    std::vector<std::string> texts;
    std::vector<BigInt> values;
    for (int count = 0; count < 400; ++count) {
        texts.push_back(random_decimal(random));
        values.push_back(BigInt::parse(texts.back()));
    }
    for (std::size_t i = 0; i < values.size(); ++i) {
        for (std::size_t j = 0; j < values.size(); ++j) {
            const std::strong_ordering expected = reference::compare_decimal(texts[i], texts[j]);
            ASSERT_EQ(values[i] <=> values[j], expected) << texts[i] << " vs " << texts[j];
            ASSERT_EQ(values[i] == values[j], expected == std::strong_ordering::equal)
                << texts[i] << " vs " << texts[j];
            ASSERT_EQ(values[j] <=> values[i], 0 <=> expected) << texts[i] << " vs " << texts[j];
        }
    }
}

// A signed magnitude as given, for a reference order written without the
// library: trim the high zeros, then sign, length and bytes from the top.
struct GivenValue {
    Sign sign;
    std::vector<std::uint8_t> least_first;
};

std::strong_ordering reference_order(GivenValue left, GivenValue right) {
    for (GivenValue *value : {&left, &right}) {
        while (!value->least_first.empty() && value->least_first.back() == 0) {
            value->least_first.pop_back();
        }
        if (value->least_first.empty()) {
            value->sign = Sign::non_negative;
        }
    }
    if (left.sign != right.sign) {
        return left.sign == Sign::negative ? std::strong_ordering::less
                                           : std::strong_ordering::greater;
    }
    std::strong_ordering magnitude = left.least_first.size() <=> right.least_first.size();
    for (std::size_t index = left.least_first.size(); magnitude == 0 && index > 0; --index) {
        magnitude = left.least_first[index - 1] <=> right.least_first[index - 1];
    }
    return left.sign == Sign::negative ? 0 <=> magnitude : magnitude;
}

TEST(Order, RandomMagnitudesAgreeWithTheReference) {
    SCOPED_TRACE(::testing::Message() << "seed " << seed + 1);
    std::mt19937_64 random(seed + 1);
    std::uniform_int_distribution<int> length_of(0, 24);
    std::uniform_int_distribution<int> byte_of(0, 255);
    std::vector<GivenValue> given;
    std::vector<BigInt> values;
    for (int count = 0; count < 300; ++count) {
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length_of(random)));
        for (auto &byte : bytes) {
            // Zero bytes often, so redundant high zeros and zero values occur.
            byte = static_cast<std::uint8_t>(random() % 4 == 0 ? 0 : byte_of(random));
        }
        const Sign sign = random() % 2 == 0 ? Sign::negative : Sign::non_negative;
        given.push_back(GivenValue{sign, bytes});
        values.push_back(BigInt::from_magnitude(sign, bytes));
    }
    for (std::size_t i = 0; i < values.size(); ++i) {
        for (std::size_t j = 0; j < values.size(); ++j) {
            ASSERT_EQ(values[i] <=> values[j], reference_order(given[i], given[j]))
                << values[i].to_string() << " vs " << values[j].to_string();
        }
    }
}

TEST(Order, KnownAscendingSequence) {
    const BigInt big =
        BigInt::parse("1606938044258990275541962092341162602522202993782792835301376");
    const std::vector<BigInt> ascending = {
        big.negated(),
        BigInt::parse("-18446744073709551617"),
        BigInt::parse("-18446744073709551616"),
        BigInt::from_int64(std::numeric_limits<std::int64_t>::min()),
        BigInt::from_int64(-256),
        BigInt::from_int64(-255),
        BigInt::from_int64(-1),
        BigInt(),
        BigInt::from_int64(1),
        BigInt::from_int64(255),
        BigInt::from_int64(256),
        BigInt::from_uint64(std::numeric_limits<std::uint64_t>::max()),
        BigInt::parse("18446744073709551616"),
        big,
    };
    for (std::size_t i = 0; i < ascending.size(); ++i) {
        for (std::size_t j = 0; j < ascending.size(); ++j) {
            EXPECT_EQ(ascending[i] <=> ascending[j], reference_order_of_indices(i, j))
                << i << " vs " << j;
        }
    }
}

} // namespace
