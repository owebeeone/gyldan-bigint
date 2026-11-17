// Operations on a magnitude: an unsigned integer held as octets, least
// significant first.
//
// A canonical magnitude has no high zero octets, so zero is empty. These are
// the conversion primitives the decimal and double code is built from; they
// are not a general arithmetic interface (BIGINT-11).
#pragma once

#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

#include "gyldan/bigint/detail/traits.h"

namespace gyldan::bigint::detail {

// Octets in a 64-bit unsigned integer.
inline constexpr std::size_t uint64_octets =
    std::numeric_limits<std::uint64_t>::digits / octet_bits;

inline constexpr bool is_zero_octet(Octet octet) noexcept {
    return octet == zero_octet;
}

inline constexpr bool is_nonzero_octet(Octet octet) noexcept {
    return octet != zero_octet;
}

// Removes high zero octets.
template <class Octets> void trim(Octets &octets) noexcept {
    while (!octets.empty() && is_zero_octet(octets.back())) {
        octets.pop_back();
    }
}

// The canonical magnitude of a 64-bit unsigned integer.
template <StorageTraits Traits> OctetVector<Traits> octets_of(std::uint64_t value) {
    OctetVector<Traits> octets;
    for (; value != std::uint64_t{}; value >>= octet_bits) {
        octets.push_back(static_cast<Octet>(value));
    }
    return octets;
}

// The canonical magnitude of octets given least significant first, which may
// have high zero octets.
template <StorageTraits Traits>
OctetVector<Traits> canonical_from_least_first(std::span<const Octet> least_first) {
    const auto end =
        std::find_if(least_first.rbegin(), least_first.rend(), is_nonzero_octet).base();
    return OctetVector<Traits>(least_first.begin(), end);
}

// The canonical magnitude of octets given most significant first, which may
// have leading zero octets. The octets are reversed here, once.
template <StorageTraits Traits>
OctetVector<Traits> canonical_from_most_first(std::span<const Octet> most_first) {
    const auto first = std::find_if(most_first.begin(), most_first.end(), is_nonzero_octet);
    return OctetVector<Traits>(std::make_reverse_iterator(most_first.end()),
                               std::make_reverse_iterator(first));
}

// The value of a canonical magnitude, if it fits in 64 bits.
inline std::optional<std::uint64_t> to_uint64(std::span<const Octet> magnitude) noexcept {
    if (magnitude.size() > uint64_octets) {
        return std::nullopt;
    }
    std::uint64_t value{};
    for (auto octet = magnitude.rbegin(); octet != magnitude.rend(); ++octet) {
        value = (value << octet_bits) | *octet;
    }
    return value;
}

// The opposite order: how two negative values compare when their magnitudes
// compare as given. An ordering compares only with the literal 0, so this is
// the one place that idiom appears.
inline constexpr std::strong_ordering reversed(std::strong_ordering order) noexcept {
    return 0 <=> order;
}

// Orders two canonical magnitudes.
inline std::strong_ordering compare_magnitudes(std::span<const Octet> left,
                                               std::span<const Octet> right) noexcept {
    if (left.size() != right.size()) {
        return left.size() <=> right.size();
    }
    return std::lexicographical_compare_three_way(left.rbegin(), left.rend(), right.rbegin(),
                                                  right.rend());
}

// magnitude = magnitude * factor + addend.
//
// The caller keeps factor and addend small enough that one octet times the
// factor plus the carry fits in 64 bits. Used only on a private candidate:
// if an allocation fails part way, the candidate is discarded.
template <StorageTraits Traits>
void multiply_add(OctetVector<Traits> &magnitude, std::uint64_t factor, std::uint64_t addend) {
    std::uint64_t carry = addend;
    for (Octet &octet : magnitude) {
        const std::uint64_t current = octet * factor + carry;
        octet = static_cast<Octet>(current);
        carry = current >> octet_bits;
    }
    for (; carry != std::uint64_t{}; carry >>= octet_bits) {
        magnitude.push_back(static_cast<Octet>(carry));
    }
}

// magnitude = magnitude / divisor; returns the remainder.
//
// The caller keeps the divisor small enough that the remainder shifted up by
// one octet fits in 64 bits.
template <StorageTraits Traits>
std::uint64_t divide_small(OctetVector<Traits> &magnitude, std::uint64_t divisor) noexcept {
    std::uint64_t remainder{};
    for (auto octet = magnitude.rbegin(); octet != magnitude.rend(); ++octet) {
        const std::uint64_t current = (remainder << octet_bits) | *octet;
        *octet = static_cast<Octet>(current / divisor);
        remainder = current % divisor;
    }
    trim(magnitude);
    return remainder;
}

// A non-negative binary exponent split into whole octets and the bits left
// over within one octet.
struct OctetShift {
    std::size_t whole_octets;
    unsigned within_octet;

    static constexpr OctetShift of(unsigned bits) noexcept {
        return OctetShift{bits / octet_bits, bits % octet_bits};
    }
};

} // namespace gyldan::bigint::detail
