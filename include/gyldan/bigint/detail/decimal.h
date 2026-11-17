// Decimal text: strict validation, parsing and formatting over magnitudes.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

#include "gyldan/bigint/detail/magnitude.h"
#include "gyldan/bigint/detail/traits.h"
#include "gyldan/bigint/errors.h"
#include "gyldan/bigint/sign.h"

namespace gyldan::bigint::detail {

inline constexpr std::uint64_t decimal_radix = 10;

// Decimal digits converted per step. Ten to this power, times one octet's
// range, fits in 64 bits with room for the carry.
inline constexpr std::size_t decimal_chunk_digits = 9;

inline constexpr char zero_digit = '0';
inline constexpr char nine_digit = '9';
inline constexpr char plus_sign = '+';
inline constexpr char minus_sign = '-';

// powers_of_ten[n] is ten to the power n, for n up to one chunk.
inline constexpr std::array<std::uint64_t, decimal_chunk_digits + 1> powers_of_ten = [] {
    std::array<std::uint64_t, decimal_chunk_digits + 1> powers{};
    std::uint64_t power = 1;
    for (std::uint64_t &entry : powers) {
        entry = power;
        power *= decimal_radix;
    }
    return powers;
}();

static_assert(powers_of_ten.back() <= std::numeric_limits<std::uint64_t>::max() >> (2 * octet_bits),
              "a decimal chunk times an octet, plus its carry, must fit in 64 bits");

// An ASCII digit. Not locale-sensitive.
inline constexpr bool is_decimal_digit(char character) noexcept {
    return character >= zero_digit && character <= nine_digit;
}

inline constexpr std::uint64_t digit_value(char digit) noexcept {
    return static_cast<std::uint64_t>(digit - zero_digit);
}

inline constexpr char digit_character(std::uint64_t value) noexcept {
    return static_cast<char>(zero_digit + static_cast<char>(value));
}

// Text that passed validation: its sign, and one or more ASCII digits.
struct DecimalInput {
    Sign sign;
    std::string_view digits;
};

// Validates the whole text before any conversion (BIGINT-6). The optional
// sign is consumed first; then nothing left is missing_digits, and any
// non-digit left is invalid_character.
inline DecimalInput validate_decimal(std::string_view text) {
    Sign sign = Sign::non_negative;
    if (text.starts_with(minus_sign)) {
        sign = Sign::negative;
        text.remove_prefix(sizeof(minus_sign));
    } else if (text.starts_with(plus_sign)) {
        text.remove_prefix(sizeof(plus_sign));
    }
    if (text.empty()) {
        throw InvalidDecimal(DecimalFault::missing_digits);
    }
    if (!std::ranges::all_of(text, is_decimal_digit)) {
        throw InvalidDecimal(DecimalFault::invalid_character);
    }
    return DecimalInput{sign, text};
}

// The magnitude of validated digits. Leading zeros are accepted.
template <StorageTraits Traits> OctetVector<Traits> parse_digits(std::string_view digits) {
    OctetVector<Traits> magnitude;
    while (!digits.empty()) {
        const std::size_t length = std::min(decimal_chunk_digits, digits.size());
        std::uint64_t chunk{};
        for (const char digit : digits.substr(0, length)) {
            chunk = chunk * decimal_radix + digit_value(digit);
        }
        multiply_add<Traits>(magnitude, powers_of_ten[length], chunk);
        digits.remove_prefix(length);
    }
    trim(magnitude);
    return magnitude;
}

// The one decimal form of a value (BIGINT-12): a leading '-' only when
// negative and nonzero, no leading zeros, and "0" for zero.
template <StorageTraits Traits>
Text<Traits> format_decimal(Sign sign, std::span<const Octet> magnitude) {
    Text<Traits> text;
    if (magnitude.empty()) {
        text.push_back(zero_digit);
        return text;
    }
    OctetVector<Traits> remaining(magnitude.begin(), magnitude.end());
    // Digits are collected least significant first, then reversed.
    while (!remaining.empty()) {
        std::uint64_t chunk = divide_small<Traits>(remaining, powers_of_ten[decimal_chunk_digits]);
        for (std::size_t written = 0; written < decimal_chunk_digits; ++written) {
            text.push_back(digit_character(chunk % decimal_radix));
            chunk /= decimal_radix;
            if (remaining.empty() && chunk == std::uint64_t{}) {
                break;
            }
        }
    }
    if (sign == Sign::negative) {
        text.push_back(minus_sign);
    }
    std::ranges::reverse(text);
    return text;
}

} // namespace gyldan::bigint::detail
