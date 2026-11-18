// The value behind gyldan::bigint::BigInt, over a storage binding.
//
// BigInt is this with the standard binding. Tests instantiate it with a
// binding whose allocator fails on demand, so every conversion path is
// exercised under allocation failure with the production algorithms.
#pragma once

#include <compare>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "gyldan/bigint/detail/binary_float.h"
#include "gyldan/bigint/detail/decimal.h"
#include "gyldan/bigint/detail/magnitude.h"
#include "gyldan/bigint/detail/traits.h"
#include "gyldan/bigint/errors.h"
#include "gyldan/bigint/sign.h"

namespace gyldan::bigint::detail {

// A sign and a canonical magnitude. Every value satisfies, after every
// operation including a move away from it: no high zero octets, and an
// empty magnitude is non-negative (BIGINT-3).
template <StorageTraits Traits> class BasicValue {
    using Allocator = typename OctetVector<Traits>::allocator_type;
    static constexpr bool always_equal = std::allocator_traits<Allocator>::is_always_equal::value;

  public:
    using octets_type = OctetVector<Traits>;
    using text_type = Text<Traits>;

    BasicValue() noexcept = default;

    BasicValue(const BasicValue &) = default;

    BasicValue(BasicValue &&other) noexcept
        : sign_(std::exchange(other.sign_, Sign::non_negative)), octets_(std::move(other.octets_)) {
        other.octets_.clear();
    }

    // Builds the copy before changing anything: if it fails, this is unchanged.
    BasicValue &operator=(const BasicValue &other) {
        if (this != &other) {
            require_equal_allocator(other);
            octets_type copy(other.octets_, octets_.get_allocator());
            octets_.swap(copy);
            sign_ = other.sign_;
        }
        return *this;
    }

    BasicValue &operator=(BasicValue &&other) noexcept(always_equal) {
        if (this != &other) {
            require_equal_allocator(other);
            octets_ = std::move(other.octets_);
            sign_ = std::exchange(other.sign_, Sign::non_negative);
            other.octets_.clear();
        }
        return *this;
    }

    ~BasicValue() = default;

    void swap(BasicValue &other) noexcept(always_equal) {
        require_equal_allocator(other);
        std::swap(sign_, other.sign_);
        octets_.swap(other.octets_);
    }

    friend void swap(BasicValue &left, BasicValue &right) noexcept(always_equal) {
        left.swap(right);
    }

    static BasicValue from_signed(std::int64_t value) {
        const auto bits = static_cast<std::uint64_t>(value);
        if (value < std::int64_t{}) {
            // Unsigned negation: no signed overflow at the minimum.
            return BasicValue(Sign::negative, octets_of<Traits>(std::uint64_t{} - bits));
        }
        return BasicValue(Sign::non_negative, octets_of<Traits>(bits));
    }

    static BasicValue from_unsigned(std::uint64_t value) {
        return BasicValue(Sign::non_negative, octets_of<Traits>(value));
    }

    static BasicValue from_least_first(Sign sign, std::span<const Octet> least_first) {
        return BasicValue(sign, canonical_from_least_first<Traits>(least_first));
    }

    static BasicValue from_most_first(Sign sign, std::span<const Octet> most_first) {
        return BasicValue(sign, canonical_from_most_first<Traits>(most_first));
    }

    static BasicValue from_double(double value) {
        switch (classify(value)) {
        case DoubleKind::not_a_number: {
            throw InvalidDouble(DoubleFault::not_a_number);
        }
        case DoubleKind::infinite: {
            throw InvalidDouble(DoubleFault::infinite);
        }
        case DoubleKind::zero: {
            return BasicValue();
        }
        case DoubleKind::nonzero: {
            break;
        }
        }
        const DecomposedDouble decomposed = decompose(value);
        if (decomposed.is_fractional()) {
            throw InvalidDouble(DoubleFault::fractional);
        }
        const OctetShift shift = OctetShift::of(static_cast<unsigned>(decomposed.exponent));
        octets_type octets = octets_of<Traits>(decomposed.significand << shift.within_octet);
        octets.insert(octets.begin(), shift.whole_octets, zero_octet);
        return BasicValue(decomposed.sign, std::move(octets));
    }

    static BasicValue parse(std::string_view text) {
        const DecimalInput input = validate_decimal(text);
        return BasicValue(input.sign, parse_digits<Traits>(input.digits));
    }

    Sign sign() const noexcept {
        return sign_;
    }

    bool is_zero() const noexcept {
        return octets_.empty();
    }

    octets_type least_first() const {
        return octets_;
    }

    octets_type most_first() const {
        return octets_type(octets_.rbegin(), octets_.rend());
    }

    std::optional<std::int64_t> to_int64() const noexcept {
        const std::optional<std::uint64_t> magnitude = to_uint64(octets_);
        if (!magnitude.has_value()) {
            return std::nullopt;
        }
        constexpr auto largest =
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        constexpr std::uint64_t smallest_magnitude = largest + std::uint64_t{1};
        if (*magnitude <= largest) {
            const auto fitted = static_cast<std::int64_t>(*magnitude);
            return sign_ == Sign::negative ? -fitted : fitted;
        }
        if (sign_ == Sign::negative && *magnitude == smallest_magnitude) {
            return std::numeric_limits<std::int64_t>::min();
        }
        return std::nullopt;
    }

    text_type to_text() const {
        return format_decimal<Traits>(sign_, octets_);
    }

    BasicValue negated() const {
        BasicValue result(*this);
        if (!result.is_zero()) {
            result.sign_ = opposite(sign_);
        }
        return result;
    }

    std::partial_ordering compare(double other) const noexcept {
        switch (classify(other)) {
        case DoubleKind::not_a_number: {
            return std::partial_ordering::unordered;
        }
        case DoubleKind::infinite: {
            return std::signbit(other) ? std::partial_ordering::greater
                                       : std::partial_ordering::less;
        }
        case DoubleKind::zero: {
            return sign_ == Sign::negative ? std::partial_ordering::less
                   : is_zero()             ? std::partial_ordering::equivalent
                                           : std::partial_ordering::greater;
        }
        case DoubleKind::nonzero: {
            break;
        }
        }
        const DecomposedDouble decomposed = decompose(other);
        if (sign_ != decomposed.sign) {
            return sign_ == Sign::negative ? std::partial_ordering::less
                                           : std::partial_ordering::greater;
        }
        const std::strong_ordering magnitude = compare_magnitude_with(octets_, decomposed);
        return sign_ == Sign::negative ? reversed(magnitude) : magnitude;
    }

    friend bool operator==(const BasicValue &left, const BasicValue &right) noexcept {
        return left.sign_ == right.sign_ && left.octets_ == right.octets_;
    }

    friend std::strong_ordering operator<=>(const BasicValue &left,
                                            const BasicValue &right) noexcept {
        if (left.sign_ != right.sign_) {
            return left.sign_ == Sign::negative ? std::strong_ordering::less
                                                : std::strong_ordering::greater;
        }
        const std::strong_ordering magnitude = compare_magnitudes(left.octets_, right.octets_);
        return left.sign_ == Sign::negative ? reversed(magnitude) : magnitude;
    }

  private:
    void require_equal_allocator(const BasicValue &other) const noexcept(always_equal) {
        if constexpr (!always_equal) {
            if (octets_.get_allocator() != other.octets_.get_allocator()) {
                throw InvalidAllocator(AllocatorFault::unequal);
            }
        }
    }

    // Every construction ends here: the magnitude is made canonical and a
    // zero magnitude takes the non-negative sign.
    BasicValue(Sign sign, octets_type octets) noexcept : sign_(sign), octets_(std::move(octets)) {
        trim(octets_);
        if (octets_.empty()) {
            sign_ = Sign::non_negative;
        }
    }

    Sign sign_ = Sign::non_negative;
    octets_type octets_;
};

} // namespace gyldan::bigint::detail
