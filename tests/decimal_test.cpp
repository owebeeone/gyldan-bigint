// Decimal text in and out (BIGINT-2, BIGINT-6, BIGINT-12).
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"
#include "support/decimal_reference.h"

namespace {

using gyldan::bigint::BigInt;
using gyldan::bigint::DecimalFault;
using gyldan::bigint::InvalidDecimal;
using gyldan::bigint::Sign;
namespace reference = gyldan::bigint::testing;

// Bits covered by the power-of-two sweeps: "several thousand".
constexpr std::size_t sweep_bits = 4096;

// The magnitude of 2^n, least significant byte first, written independently.
std::vector<std::uint8_t> power_of_two_bytes(std::size_t n) {
    std::vector<std::uint8_t> bytes(n / 8 + 1, 0);
    bytes.back() = static_cast<std::uint8_t>(1U << (n % 8));
    return bytes;
}

TEST(Decimal, IndependentVectors) {
    EXPECT_EQ(BigInt::from_magnitude(Sign::non_negative, power_of_two_bytes(64)).to_string(),
              "18446744073709551616");
    EXPECT_EQ(BigInt::from_magnitude(Sign::non_negative, power_of_two_bytes(200)).to_string(),
              "1606938044258990275541962092341162602522202993782792835301376");
    EXPECT_EQ(
        BigInt::parse("1606938044258990275541962092341162602522202993782792835301376").magnitude(),
        power_of_two_bytes(200));
    EXPECT_EQ(BigInt::parse("1000000000").to_string(), "1000000000");
    EXPECT_EQ(BigInt::parse("999999999").to_string(), "999999999");
    EXPECT_EQ(BigInt::parse("1000000000000000000000000000").to_string(),
              "1000000000000000000000000000");
    EXPECT_EQ(BigInt::parse("100000000010000000001").to_string(), "100000000010000000001");
}

TEST(Decimal, PowersOfTwoAndTheirNeighboursRoundTrip) {
    std::string power = "1";
    for (std::size_t n = 0; n <= sweep_bits; ++n) {
        SCOPED_TRACE(n);
        const BigInt value = BigInt::from_magnitude(Sign::non_negative, power_of_two_bytes(n));
        ASSERT_EQ(value.to_string(), power);
        ASSERT_EQ(BigInt::parse(power), value);
        ASSERT_EQ(value.negated().to_string(), "-" + power);
        ASSERT_EQ(BigInt::parse("-" + power), value.negated());

        const std::string above = reference::add(power, "1");
        const std::string below = reference::subtract(power, "1");
        ASSERT_EQ(BigInt::parse(above).to_string(), above);
        ASSERT_EQ(BigInt::parse(below).to_string(), below);
        ASSERT_EQ(BigInt::parse(reference::negative(below)).to_string(),
                  reference::negative(below));
        ASSERT_LT(BigInt::parse(below), value);
        ASSERT_GT(BigInt::parse(above), value);

        power = reference::add(power, power);
    }
}

TEST(Decimal, ReadTextGivesTheOneForm) {
    const struct {
        std::string_view text;
        std::string_view canonical;
    } cases[] = {
        {"0", "0"},
        {"+0", "0"},
        {"-0", "0"},
        {"000", "0"},
        {"-000", "0"},
        {"+000", "0"},
        {"7", "7"},
        {"+7", "7"},
        {"-7", "-7"},
        {"0007", "7"},
        {"+0007", "7"},
        {"-0007", "-7"},
        {"00000000000000000000000000000000001", "1"},
        {"-0000000000000000000000000000000000123456789012345678901234567890",
         "-123456789012345678901234567890"},
    };

    for (const auto &c : cases) {
        SCOPED_TRACE(c.text);
        const BigInt value = BigInt::parse(c.text);
        EXPECT_EQ(value.to_string(), c.canonical);
        EXPECT_EQ(BigInt::parse(value.to_string()), value);
    }
}

void expect_refused(std::string_view text, DecimalFault reason) {
    SCOPED_TRACE(::testing::Message()
                 << "text of " << text.size() << " bytes: \"" << std::string(text) << "\"");
    try {
        (void)BigInt::parse(text);
        ADD_FAILURE() << "parse accepted the text";
    } catch (const InvalidDecimal &error) {
        EXPECT_EQ(error.reason(), reason);
    }
    EXPECT_THROW((void)BigInt::parse(text), std::invalid_argument);
}

TEST(Decimal, EveryRefusalHasItsReason) {
    using namespace std::string_view_literals;
    for (const std::string_view text : {""sv, "+"sv, "-"sv}) {
        expect_refused(text, DecimalFault::missing_digits);
    }
    for (const std::string_view text : {
             " 1"sv,
             "1 "sv,
             "1 2"sv,
             " "sv,
             "\t1"sv,
             "1\n"sv, // whitespace anywhere
             "+-1"sv,
             "-+1"sv,
             "--1"sv,
             "++1"sv,
             "1-"sv,
             "1+"sv,
             "1-2"sv, // misplaced signs
             "- 1"sv,
             "+ 1"sv, // a sign then a space
             "a"sv,
             "12a"sv,
             "a12"sv,
             "0x10"sv,
             "1.0"sv,
             "1e3"sv,
             "1,000"sv,
             "1_000"sv,
             "/"sv,
             ":"sv,
             "1\0"sv,
             "\0"sv,
             "1\0"
             "2"sv, // NUL
             "\xd9\xa1"sv,
             "1\xef\xbc\x91"sv,
             "\x80"sv // non-ASCII, including Unicode digits
         }) {
        expect_refused(text, DecimalFault::invalid_character);
    }
}

TEST(Decimal, ErrorsAreCaughtAsTheStandardBase) {
    EXPECT_THROW((void)BigInt::parse("x"), std::invalid_argument);
    EXPECT_THROW((void)BigInt::parse(""), std::invalid_argument);
    try {
        (void)BigInt::parse("x");
    } catch (const std::invalid_argument &error) {
        EXPECT_NE(std::string_view(error.what()), "");
    }
}

} // namespace
