// Exact decomposition of a double and exact comparison of a magnitude with it.
//
// A finite nonzero double is significand * 2^exponent with an odd integer
// significand. Everything here follows from that form; no double is rounded
// and no object bytes are reinterpreted.
#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <limits>
#include <span>

#include "gyldan/bigint/detail/magnitude.h"
#include "gyldan/bigint/sign.h"

namespace gyldan::bigint::detail {

static_assert(std::numeric_limits<double>::is_iec559, "double must be binary floating point");
static_assert(std::numeric_limits<double>::radix == 2, "double must have a binary radix");

// Significand bits in a double.
inline constexpr int double_digits = std::numeric_limits<double>::digits;

static_assert(double_digits + static_cast<int>(octet_bits) <=
                  std::numeric_limits<std::uint64_t>::digits,
              "a significand shifted within one octet must fit in 64 bits");

// What kind of double a value is.
enum class DoubleKind { not_a_number, infinite, zero, nonzero };

inline DoubleKind classify(double value) noexcept {
    if (std::isnan(value)) {
        return DoubleKind::not_a_number;
    }
    if (std::isinf(value)) {
        return DoubleKind::infinite;
    }
    if (std::fpclassify(value) == FP_ZERO) {
        return DoubleKind::zero;
    }
    return DoubleKind::nonzero;
}

// |value| == significand * 2^exponent, with significand odd.
struct DecomposedDouble {
    Sign sign;
    std::uint64_t significand;
    int exponent;

    // Whether the value has a nonzero fractional part. With an odd
    // significand that is exactly a negative exponent.
    constexpr bool is_fractional() const noexcept {
        return exponent < int{};
    }
};

// Decomposes a finite nonzero double, subnormals included.
inline DecomposedDouble decompose(double value) noexcept {
    int exponent{};
    const double fraction = std::frexp(std::fabs(value), &exponent);
    // fraction is in [0.5, 1) with at most double_digits significant bits, so
    // scaling it by 2^double_digits gives an exact integer.
    auto significand = static_cast<std::uint64_t>(std::ldexp(fraction, double_digits));
    exponent -= double_digits;
    const int trailing_zeros = std::countr_zero(significand);
    significand >>= trailing_zeros;
    exponent += trailing_zeros;
    return DecomposedDouble{std::signbit(value) ? Sign::negative : Sign::non_negative, significand,
                            exponent};
}

// Orders a canonical magnitude against |value| of a decomposed double,
// exactly and without allocating.
inline std::strong_ordering compare_magnitude_with(std::span<const Octet> magnitude,
                                                   const DecomposedDouble &value) noexcept {
    if (value.is_fractional()) {
        // |value| is whole + f with 0 < f < 1, so the magnitude is greater
        // exactly when it exceeds whole.
        const auto right_shift = static_cast<unsigned>(-value.exponent);
        const std::uint64_t whole =
            right_shift < static_cast<unsigned>(std::numeric_limits<std::uint64_t>::digits)
                ? value.significand >> right_shift
                : std::uint64_t{};
        const auto small = to_uint64(magnitude);
        return small.has_value() && *small <= whole ? std::strong_ordering::less
                                                    : std::strong_ordering::greater;
    }
    // |value| is top * 256^whole_octets, with top nonzero.
    const OctetShift shift = OctetShift::of(static_cast<unsigned>(value.exponent));
    const std::uint64_t top = value.significand << shift.within_octet;
    if (magnitude.size() <= shift.whole_octets) {
        return std::strong_ordering::less;
    }
    const auto high = to_uint64(magnitude.subspan(shift.whole_octets));
    if (!high.has_value()) {
        return std::strong_ordering::greater;
    }
    if (*high != top) {
        return *high <=> top;
    }
    const auto low = magnitude.first(shift.whole_octets);
    return std::ranges::all_of(low, is_zero_octet) ? std::strong_ordering::equal
                                                   : std::strong_ordering::greater;
}

} // namespace gyldan::bigint::detail
