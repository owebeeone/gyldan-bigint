# gyldan-bigint: requirements

Status: 16 November 2026. Requirements, with the interface. This repository's
interface is small and is not expected to change.

## Purpose

gyldan-bigint is one type: a signed integer of any size, held exactly. A
property of type `bigint` holds one, and an integer key of any size is one.

## Where it sits

- **Uses:** the C++ standard library only.
- **Used by:** [gyldan-core](../../gyldan-core/dev-docs/REQUIREMENTS.md). See
  [the repository map](../../dev-docs/repo-map.md).
- **Rules for the code:**
  [C++ coding standards](../../dev-docs/CPP_CODING_STANDARDS.md).

## Requirements

- **BIGINT-1.** It depends on nothing but the C++ standard library, and is
  header-only.
- **BIGINT-2.** A value is held exactly, whatever its size.
- **BIGINT-3.** Each value has one form. Zero is non-negative, and a magnitude
  has no leading zeros, so two equal values are equal as stored.
- **BIGINT-4.** A value is made from a signed or unsigned 64-bit integer, from
  decimal text, from a sign and magnitude bytes, and from a double that holds
  an integer.
- **BIGINT-5.** Making a value from a double refuses NaN, an infinity and any
  value with a fractional part.
- **BIGINT-6.** Decimal text is an optional sign and one or more digits.
  Anything else is refused.
- **BIGINT-7.** A value gives back its sign, its magnitude as bytes, its
  decimal text, and its value as a 64-bit integer when it fits.
- **BIGINT-8.** The magnitude bytes are least significant first, with no
  leading zero bytes, and empty for zero. This is the form in which a value
  crosses into another language or into a file.
- **BIGINT-9.** Two values compare exactly, with a total order.
- **BIGINT-10.** A value compares with a double exactly, with no rounding of
  either. Against NaN the result is unordered.
- **BIGINT-11.** The only arithmetic is negation.

## Interface

Namespace `gyldan::bigint`.

```cpp
enum class Sign { non_negative, negative };

class BigInt {
public:
    BigInt();                                                    // zero
    static BigInt from_int64(std::int64_t value);
    static BigInt from_uint64(std::uint64_t value);
    static BigInt from_magnitude(Sign sign, std::span<const std::uint8_t> least_significant_first);
    static BigInt from_double(double value);                     // throws std::domain_error
    static BigInt parse(std::string_view decimal);               // throws std::invalid_argument

    Sign sign() const noexcept;
    bool is_zero() const noexcept;
    std::vector<std::uint8_t> magnitude() const;                 // least significant first
    std::optional<std::int64_t> to_int64() const noexcept;
    std::string to_string() const;
    BigInt negated() const;

    friend bool operator==(const BigInt&, const BigInt&);
    friend std::strong_ordering operator<=>(const BigInt&, const BigInt&);
    std::partial_ordering compare(double other) const;
};
```

## Tests required

- Text out and in, for values around every power of two up to several
  thousand bits.
- One form per value: zero made each way, and magnitudes given with leading
  zero bytes.
- Order against a slow reference comparison, for random values of mixed size
  and sign.
- Comparison with doubles at the edges: the largest exact integers a double
  holds, values just either side of a double, infinities and NaN.
- Every refusal of BIGINT-5 and BIGINT-6.

## Out of scope

- Addition, multiplication and division.
- A byte form whose order is the values' order:
  [gyldan-key-encoding](../../gyldan-key-encoding/dev-docs/REQUIREMENTS.md).

## Open decisions

None.
