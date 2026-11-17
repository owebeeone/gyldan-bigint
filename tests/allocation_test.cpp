// Allocation failure in every allocating path of the value, with the
// production algorithms over a binding whose allocator fails on demand.
//
// Each operation is run with its first allocation failing, then its second,
// and so on until it succeeds. After every failure the inputs are unchanged,
// nothing has leaked, and any surviving value is still canonical.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/detail/value.h"
#include "support/failing_allocator.h"

namespace {

using gyldan::bigint::Sign;
using gyldan::bigint::testing::AllocationFaults;
using gyldan::bigint::testing::FailingTraits;
using Value = gyldan::bigint::detail::BasicValue<FailingTraits>;

// The decimal text of a value, read with failures disarmed.
std::string text_of(const Value &value) {
    AllocationFaults::current().disarm();
    const auto text = value.to_text();
    return std::string(text.begin(), text.end());
}

void expect_canonical(const Value &value) {
    AllocationFaults::current().disarm();
    const auto octets = value.least_first();
    if (octets.empty()) {
        EXPECT_EQ(value.sign(), Sign::non_negative);
    } else {
        EXPECT_NE(octets.back(), 0);
    }
}

// Runs `operation` with each successive allocation failing until it
// succeeds; returns how many failures were injected.
std::size_t fail_each_allocation(const std::function<void()> &operation,
                                 const std::function<void()> &after_failure) {
    AllocationFaults &faults = AllocationFaults::current();
    const std::ptrdiff_t baseline = faults.live();
    for (std::size_t successes = 0;; ++successes) {
        faults.fail_after(successes);
        try {
            operation();
            faults.disarm();
            EXPECT_EQ(faults.live(), baseline) << "leak after success";
            return successes;
        } catch (const std::bad_alloc &) {
            faults.disarm();
            EXPECT_EQ(faults.live(), baseline) << "leak after failing allocation " << successes;
            after_failure();
        }
    }
}

const std::string big_text = "-123456789012345678901234567890123456789012345678901234567890";

Value big_value() {
    AllocationFaults::current().disarm();
    return Value::parse(big_text);
}

TEST(AllocationFailure, Parse) {
    const std::size_t failures =
        fail_each_allocation([] { EXPECT_EQ(text_of(Value::parse(big_text)), big_text); }, [] {});
    EXPECT_GT(failures, 0U);
}

TEST(AllocationFailure, Format) {
    const Value value = big_value();
    const std::size_t failures = fail_each_allocation([&] { (void)value.to_text(); },
                                                      [&] { EXPECT_EQ(text_of(value), big_text); });
    EXPECT_GT(failures, 0U);
}

TEST(AllocationFailure, MagnitudeImportsAndExports) {
    const std::vector<std::uint8_t> bytes(40, 0x5A);
    const Value value = big_value();
    EXPECT_GT(
        fail_each_allocation([&] { (void)Value::from_least_first(Sign::negative, bytes); }, [] {}),
        0U);
    EXPECT_GT(
        fail_each_allocation([&] { (void)Value::from_most_first(Sign::negative, bytes); }, [] {}),
        0U);
    EXPECT_GT(fail_each_allocation([&] { (void)value.least_first(); },
                                   [&] { EXPECT_EQ(text_of(value), big_text); }),
              0U);
    EXPECT_GT(fail_each_allocation([&] { (void)value.most_first(); },
                                   [&] { EXPECT_EQ(text_of(value), big_text); }),
              0U);
}

TEST(AllocationFailure, IntegersAndDoubles) {
    EXPECT_GT(fail_each_allocation([] { (void)Value::from_signed(-1234567890123); }, [] {}), 0U);
    EXPECT_GT(fail_each_allocation([] { (void)Value::from_unsigned(1234567890123); }, [] {}), 0U);
    EXPECT_GT(fail_each_allocation([] { (void)Value::from_double(-1e300); }, [] {}), 0U);
}

TEST(AllocationFailure, CopyAndNegation) {
    const Value source = big_value();
    EXPECT_GT(fail_each_allocation([&] { const Value copy(source); },
                                   [&] { EXPECT_EQ(text_of(source), big_text); }),
              0U);
    EXPECT_GT(fail_each_allocation([&] { (void)source.negated(); },
                                   [&] { EXPECT_EQ(text_of(source), big_text); }),
              0U);
}

TEST(AllocationFailure, CopyAssignmentLeavesTheTargetUnchanged) {
    const Value source = big_value();
    AllocationFaults::current().disarm();
    Value target = Value::parse("987654321");
    const std::size_t failures = fail_each_allocation([&] { target = source; },
                                                      [&] {
                                                          EXPECT_EQ(text_of(target), "987654321");
                                                          expect_canonical(target);
                                                          EXPECT_EQ(text_of(source), big_text);
                                                      });
    EXPECT_GT(failures, 0U);
    EXPECT_EQ(text_of(target), big_text);
}

TEST(AllocationFailure, MovesDoNotAllocate) {
    Value source = big_value();
    AllocationFaults::current().fail_after(0);
    Value moved(std::move(source));
    Value assigned;
    assigned = std::move(moved);
    AllocationFaults::current().disarm();
    EXPECT_EQ(text_of(assigned), big_text);
    expect_canonical(source); // NOLINT(bugprone-use-after-move)
    expect_canonical(moved);  // NOLINT(bugprone-use-after-move)
}

} // namespace
