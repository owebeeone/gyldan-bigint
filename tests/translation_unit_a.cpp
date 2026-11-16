// One of two translation units that include the public header, to show it
// links into more than one with no library to link (BIGINT-1).
#include "gyldan/bigint/bigint.h"

#include "translation_units.h"

namespace gyldan::bigint::testing {

BigInt value_from_unit_a() {
    return BigInt::parse("-170141183460469231731687303715884105728");
}

}  // namespace gyldan::bigint::testing
