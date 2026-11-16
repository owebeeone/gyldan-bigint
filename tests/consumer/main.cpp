// A minimal consumer: includes the public header and uses the public type.
// Exits nonzero if any result is not what the requirements say.
#include <gyldan/bigint/bigint.h>

#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    using gyldan::bigint::BigInt;
    using gyldan::bigint::Sign;

    const BigInt value = BigInt::parse("-00042");
    const std::vector<std::uint8_t> stored{0x01, 0x00};
    const bool correct = value.to_string() == "-42" && value.negated().to_int64() == std::int64_t{42} &&
                         BigInt::from_stored_magnitude(Sign::non_negative, stored) == BigInt::from_int64(256) &&
                         value.compare(-41.5) == std::partial_ordering::less;
    if (!correct) {
        std::cerr << "gyldan::bigint gave an unexpected result\n";
        return EXIT_FAILURE;
    }
    std::cout << value.to_string() << "\n";
    return EXIT_SUCCESS;
}
