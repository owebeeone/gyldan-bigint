// A slow, independent decimal reference for the tests.
//
// Arithmetic and ordering on decimal strings, written without any of the
// library's code, so that a matching bug in the library and its tests cannot
// hide. Strings are canonical: an optional '-', no leading zeros, "0" for zero.
#pragma once

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <string>
#include <string_view>

namespace gyldan::bigint::testing {

namespace reference_detail {

inline int digit(char character) {
    return character - '0';
}

inline char character(int value) {
    return static_cast<char>('0' + value);
}

inline std::string strip_leading_zeros(std::string digits) {
    const auto first = digits.find_first_not_of('0');
    if (first == std::string::npos) {
        return "0";
    }
    return digits.substr(first);
}

// Sum of two unsigned digit strings.
inline std::string add_unsigned(std::string_view left, std::string_view right) {
    std::string sum;
    int carry = 0;
    auto l = left.rbegin();
    auto r = right.rbegin();
    while (l != left.rend() || r != right.rend() || carry != 0) {
        int total = carry;
        if (l != left.rend()) {
            total += digit(*l);
            ++l;
        }
        if (r != right.rend()) {
            total += digit(*r);
            ++r;
        }
        sum.push_back(character(total % 10));
        carry = total / 10;
    }
    std::reverse(sum.begin(), sum.end());
    return strip_leading_zeros(sum);
}

// Difference of two unsigned digit strings, larger minus smaller.
inline std::string subtract_unsigned(std::string_view larger, std::string_view smaller) {
    std::string difference;
    int borrow = 0;
    auto s = smaller.rbegin();
    for (auto l = larger.rbegin(); l != larger.rend(); ++l) {
        int total = digit(*l) - borrow;
        if (s != smaller.rend()) {
            total -= digit(*s);
            ++s;
        }
        borrow = total < 0 ? 1 : 0;
        difference.push_back(character(total + 10 * borrow));
    }
    std::reverse(difference.begin(), difference.end());
    return strip_leading_zeros(difference);
}

inline std::strong_ordering compare_unsigned(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
        return left.size() <=> right.size();
    }
    return left.compare(right) <=> 0;
}

}  // namespace reference_detail

// Orders two canonical decimal strings.
inline std::strong_ordering compare_decimal(std::string_view left, std::string_view right) {
    const bool left_negative = left.starts_with('-');
    const bool right_negative = right.starts_with('-');
    if (left_negative != right_negative) {
        return left_negative ? std::strong_ordering::less : std::strong_ordering::greater;
    }
    if (left_negative) {
        return reference_detail::compare_unsigned(right.substr(1), left.substr(1));
    }
    return reference_detail::compare_unsigned(left, right);
}

// 2 to the power n, in decimal.
inline std::string power_of_two(std::size_t n) {
    std::string value = "1";
    for (std::size_t step = 0; step < n; ++step) {
        value = reference_detail::add_unsigned(value, value);
    }
    return value;
}

// Sum of two non-negative decimal strings.
inline std::string add(std::string_view left, std::string_view right) {
    return reference_detail::add_unsigned(left, right);
}

// Difference of two non-negative decimal strings, the first not smaller.
inline std::string subtract(std::string_view larger, std::string_view smaller) {
    assert(reference_detail::compare_unsigned(larger, smaller) != std::strong_ordering::less);
    return reference_detail::subtract_unsigned(larger, smaller);
}

inline std::string negative(std::string_view magnitude) {
    if (magnitude == "0") {
        return "0";
    }
    return "-" + std::string(magnitude);
}

}  // namespace gyldan::bigint::testing
