// The second of two translation units that include the public header.
#include "gyldan/bigint/bigint.h"

#include <gtest/gtest.h>

#include "translation_units.h"

namespace gyldan::bigint::testing {
namespace {

TEST(HeaderOnly, ValuesCrossTranslationUnits) {
    const BigInt here = BigInt::from_stored_magnitude(
        Sign::negative,
        std::vector<std::uint8_t>{0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    EXPECT_EQ(value_from_unit_a(), here);
    EXPECT_EQ(value_from_unit_a().to_string(), here.to_string());
}

} // namespace
} // namespace gyldan::bigint::testing
