// The storage binding of the private magnitude algorithms.
//
// The algorithms are templates over a traits class that names the allocator
// for every container they make. The production binding uses the standard
// allocator; a test binding substitutes one that fails on demand.
#pragma once

#include <concepts>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace gyldan::bigint::detail {

// One byte of a magnitude.
using Octet = std::uint8_t;

// The zero octet: never the most significant octet of a canonical magnitude.
inline constexpr Octet zero_octet{};

// Bits in one octet.
inline constexpr unsigned octet_bits = std::numeric_limits<Octet>::digits;

// What a storage binding supplies: an allocator for each element type.
template <class Traits>
concept StorageTraits = requires {
    typename Traits::template allocator<Octet>;
    typename Traits::template allocator<char>;
};

// The production binding.
struct StandardTraits {
    template <class T> using allocator = std::allocator<T>;
};

// A magnitude's octets, least significant first.
template <StorageTraits Traits>
using OctetVector = std::vector<Octet, typename Traits::template allocator<Octet>>;

// Decimal text.
template <StorageTraits Traits>
using Text =
    std::basic_string<char, std::char_traits<char>, typename Traits::template allocator<char>>;

} // namespace gyldan::bigint::detail
