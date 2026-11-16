// The sign of a gyldan::bigint::BigInt.
#pragma once

namespace gyldan::bigint {

// The sign of a value. Zero is non-negative (BIGINT-3).
enum class Sign { non_negative, negative };

// The other sign.
constexpr Sign opposite(Sign sign) noexcept {
    return sign == Sign::negative ? Sign::non_negative : Sign::negative;
}

}  // namespace gyldan::bigint
