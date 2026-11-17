// Magnitude bytes in both orders (BIGINT-4, BIGINT-7, BIGINT-8, BIGINT-13).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"

namespace {

using gyldan::bigint::BigInt;
using gyldan::bigint::Sign;

using Bytes = std::vector<std::uint8_t>;

Bytes reversed(Bytes bytes) {
    std::reverse(bytes.begin(), bytes.end());
    return bytes;
}

struct Vector {
    const char *decimal;
    Bytes least_first; // written out by hand, independent of the library
};

// Values on either side of byte boundaries, and one far beyond 64 bits.
const Vector vectors[] = {
    {"1", {0x01}},
    {"127", {0x7F}},
    {"128", {0x80}},
    {"255", {0xFF}},
    {"256", {0x00, 0x01}},
    {"257", {0x01, 0x01}},
    {"65535", {0xFF, 0xFF}},
    {"65536", {0x00, 0x00, 0x01}},
    {"16777215", {0xFF, 0xFF, 0xFF}},
    {"16777216", {0x00, 0x00, 0x00, 0x01}},
    {"4294967295", {0xFF, 0xFF, 0xFF, 0xFF}},
    {"4294967296", {0x00, 0x00, 0x00, 0x00, 0x01}},
    {"18446744073709551615", {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}},
    {"18446744073709551616", {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}},
    {"18446744073709551617", {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}},
    // 0x0123456789ABCDEF_FEDCBA9876543210_00112233445566778899
    {"1828338397023562267376131676730297923817736365203171688548505",
     {0x99, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x00, 0x10, 0x32, 0x54,
      0x76, 0x98, 0xBA, 0xDC, 0xFE, 0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23, 0x01}},
};

TEST(Magnitude, VectorsInBothOrders) {
    for (const Vector &v : vectors) {
        SCOPED_TRACE(v.decimal);
        for (const Sign sign : {Sign::non_negative, Sign::negative}) {
            const BigInt value = sign == Sign::negative ? BigInt::parse(v.decimal).negated()
                                                        : BigInt::parse(v.decimal);
            EXPECT_EQ(value.sign(), sign);
            EXPECT_EQ(value.magnitude(), v.least_first);
            EXPECT_EQ(value.stored_magnitude(), reversed(v.least_first));
            EXPECT_EQ(BigInt::from_magnitude(sign, v.least_first), value);
            EXPECT_EQ(BigInt::from_stored_magnitude(sign, reversed(v.least_first)), value);
        }
    }
}

TEST(Magnitude, OneOrderIsTheOtherReversed) {
    BigInt value = BigInt::parse("1");
    std::string text = "1";
    for (int digits = 0; digits < 300; ++digits) {
        text += static_cast<char>('0' + digits % 10);
        value = BigInt::parse(text);
        const Bytes least = value.magnitude();
        const Bytes most = value.stored_magnitude();
        ASSERT_EQ(most, reversed(least)) << text;
        // Guarded in one expression: GCC 14 at -O2 otherwise reports a false
        // -Warray-bounds on back() of a vector it cannot prove nonempty.
        ASSERT_TRUE(!least.empty() && least.back() != 0) << text;
        ASSERT_TRUE(!most.empty() && most.front() != 0) << text;
    }
}

TEST(Magnitude, RedundantZeroBytesGiveTheOneForm) {
    const BigInt value = BigInt::from_int64(258); // 0x0102
    EXPECT_EQ(BigInt::from_magnitude(Sign::non_negative, Bytes{0x02, 0x01, 0x00, 0x00, 0x00}),
              value);
    EXPECT_EQ(
        BigInt::from_stored_magnitude(Sign::non_negative, Bytes{0x00, 0x00, 0x00, 0x01, 0x02}),
        value);
    EXPECT_EQ(BigInt::from_magnitude(Sign::non_negative, Bytes{0x02, 0x01, 0x00}).magnitude(),
              (Bytes{0x02, 0x01}));
    EXPECT_EQ(BigInt::from_stored_magnitude(Sign::non_negative, Bytes{0x00, 0x01, 0x02})
                  .stored_magnitude(),
              (Bytes{0x01, 0x02}));
    EXPECT_EQ(
        BigInt::from_stored_magnitude(Sign::negative, Bytes{0x00, 0x00, 0x01, 0x02}).to_string(),
        "-258");
    // Interior zero bytes are kept.
    EXPECT_EQ(BigInt::from_stored_magnitude(Sign::non_negative, Bytes{0x00, 0x01, 0x00, 0x00, 0x02})
                  .magnitude(),
              (Bytes{0x02, 0x00, 0x00, 0x01}));
}

TEST(Magnitude, FarBeyondSixtyFourBits) {
    Bytes least_first(1000);
    for (std::size_t index = 0; index < least_first.size(); ++index) {
        least_first[index] = static_cast<std::uint8_t>(index * 37 + 11);
    }
    least_first.back() = 0x80;
    for (const Sign sign : {Sign::non_negative, Sign::negative}) {
        const BigInt value = BigInt::from_magnitude(sign, least_first);
        EXPECT_EQ(value.sign(), sign);
        EXPECT_EQ(value.magnitude(), least_first);
        EXPECT_EQ(value.stored_magnitude(), reversed(least_first));
        EXPECT_EQ(BigInt::from_stored_magnitude(sign, reversed(least_first)), value);
        EXPECT_EQ(BigInt::parse(value.to_string()), value);
        EXPECT_EQ(value.to_int64(), std::nullopt);
    }
}

TEST(Magnitude, InputIsCopied) {
    Bytes input{0x01, 0x02, 0x03};
    const BigInt least = BigInt::from_magnitude(Sign::non_negative, input);
    const BigInt most = BigInt::from_stored_magnitude(Sign::non_negative, input);
    input.assign({0xFF, 0xFF, 0xFF});
    EXPECT_EQ(least.magnitude(), (Bytes{0x01, 0x02, 0x03}));
    EXPECT_EQ(most.stored_magnitude(), (Bytes{0x01, 0x02, 0x03}));
}

} // namespace
