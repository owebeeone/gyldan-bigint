// A storage binding whose allocator fails on demand, and counts what is live.
//
// The allocator is stateless and always equal, so containers using it move
// and swap without allocating, as they do with the standard allocator. The
// failure budget and the live count are per thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>

namespace gyldan::bigint::testing {

class AllocationFaults {
  public:
    static AllocationFaults &current() noexcept {
        thread_local AllocationFaults faults;
        return faults;
    }

    // The next `successes` allocations succeed and the one after fails.
    void fail_after(std::size_t successes) noexcept {
        remaining_ = successes;
    }

    void disarm() noexcept {
        remaining_.reset();
    }

    // Allocations made and not yet freed.
    std::ptrdiff_t live() const noexcept {
        return live_;
    }

    void before_allocation() {
        if (!remaining_.has_value()) {
            return;
        }
        if (*remaining_ == 0) {
            throw std::bad_alloc();
        }
        --*remaining_;
    }

    void allocated() noexcept {
        ++live_;
    }

    void freed() noexcept {
        --live_;
    }

  private:
    std::optional<std::size_t> remaining_;
    std::ptrdiff_t live_ = 0;
};

template <class T> class FailingAllocator {
  public:
    using value_type = T;
    using is_always_equal = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;

    FailingAllocator() noexcept = default;

    template <class U> FailingAllocator(const FailingAllocator<U> &) noexcept {}

    T *allocate(std::size_t count) {
        // Faults are injected only into element storage. A debug standard
        // library may also allocate its own bookkeeping through a rebound
        // allocator (MSVC's iterator-debugging proxy, even in a default
        // constructor or a move); that is counted but never failed.
        if constexpr (is_element_type) {
            AllocationFaults::current().before_allocation();
        }
        T *block = std::allocator<T>{}.allocate(count);
        AllocationFaults::current().allocated();
        return block;
    }

    void deallocate(T *block, std::size_t count) noexcept {
        std::allocator<T>{}.deallocate(block, count);
        AllocationFaults::current().freed();
    }

    friend bool operator==(const FailingAllocator &, const FailingAllocator &) noexcept {
        return true;
    }

  private:
    static constexpr bool is_element_type =
        std::is_same_v<T, std::uint8_t> || std::is_same_v<T, char>;
};

// The storage binding the allocation tests instantiate the value with.
struct FailingTraits {
    template <class T> using allocator = FailingAllocator<T>;
};

} // namespace gyldan::bigint::testing
