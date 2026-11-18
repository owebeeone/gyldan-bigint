// Allocation failure in every allocating path of the value, with the
// production algorithms over a binding whose allocator fails on demand.
//
// Each operation is run with its first allocation failing, then its second,
// and so on until it succeeds. After every failure the inputs are unchanged,
// nothing has leaked, and any surviving value is still canonical.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory_resource>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "gyldan/bigint/bigint.h"
#include "gyldan/bigint/detail/value.h"
#include "support/failing_allocator.h"

namespace {

using gyldan::bigint::AllocatorFault;
using gyldan::bigint::BigInt;
using gyldan::bigint::InvalidAllocator;
using gyldan::bigint::Sign;
using gyldan::bigint::testing::AllocationFaults;
using gyldan::bigint::testing::FailingTraits;
using Value = gyldan::bigint::detail::BasicValue<FailingTraits>;

struct PoolTraits {
    template <class T> using allocator = std::pmr::polymorphic_allocator<T>;
};

using PooledValue = gyldan::bigint::detail::BasicValue<PoolTraits>;

static_assert(std::is_nothrow_move_assignable_v<BigInt>);
static_assert(std::is_nothrow_swappable_v<BigInt>);
static_assert(std::is_nothrow_move_assignable_v<Value>);
static_assert(std::is_nothrow_swappable_v<Value>);
static_assert(!std::is_nothrow_move_assignable_v<PooledValue>);
static_assert(!std::is_nothrow_swappable_v<PooledValue>);

class ScopedDefaultPool {
  public:
    explicit ScopedDefaultPool(std::pmr::memory_resource &pool) noexcept
        : previous_(std::pmr::set_default_resource(&pool)) {}

    ScopedDefaultPool(const ScopedDefaultPool &) = delete;
    ScopedDefaultPool &operator=(const ScopedDefaultPool &) = delete;

    ~ScopedDefaultPool() {
        std::pmr::set_default_resource(previous_);
    }

  private:
    std::pmr::memory_resource *previous_;
};

PooledValue value_in_pool(std::pmr::memory_resource &pool, std::int64_t number) {
    const ScopedDefaultPool use_pool(pool);
    return PooledValue::from_signed(number);
}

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

TEST(AllocatorPools, UnequalPoolsRejectAssignmentAndSwapBeforeChangingValues) {
    std::pmr::unsynchronized_pool_resource first;
    std::pmr::unsynchronized_pool_resource second;
    auto destination = value_in_pool(first, -17);
    auto source = value_in_pool(second, 1024);
    const auto expect_refusal = [&](auto operation) {
        try {
            operation();
            ADD_FAILURE() << "expected an allocator mismatch";
        } catch (const InvalidAllocator &error) {
            EXPECT_EQ(error.reason(), AllocatorFault::unequal);
        }
        EXPECT_EQ(destination.to_int64(), -17);
        EXPECT_EQ(source.to_int64(), 1024);
    };

    expect_refusal([&] { destination = source; });
    expect_refusal([&] { destination = std::move(source); });
    expect_refusal([&] { destination.swap(source); });
    expect_refusal([&] {
        using std::swap;
        swap(destination, source);
    });
}

TEST(AllocatorPools, EqualPoolsAssignAndSwapEvenWithAnotherDefaultPool) {
    std::pmr::unsynchronized_pool_resource pool;
    std::pmr::unsynchronized_pool_resource other;
    auto destination = value_in_pool(pool, 2);
    auto source = value_in_pool(pool, -4096);
    auto moved = value_in_pool(pool, 7);
    const ScopedDefaultPool use_other_pool(other);

    destination = source;
    EXPECT_EQ(destination.to_int64(), -4096);
    EXPECT_EQ(source.to_int64(), -4096);

    moved = std::move(source);
    EXPECT_EQ(moved.to_int64(), -4096);
    EXPECT_EQ(source.to_int64(), 0);              // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(source.sign(), Sign::non_negative); // NOLINT(bugprone-use-after-move)

    using std::swap;
    swap(source, destination);
    EXPECT_EQ(destination.to_int64(), 0);
    EXPECT_EQ(source.to_int64(), -4096);
}

} // namespace
