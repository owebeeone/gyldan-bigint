# gyldan-bigint design

Status: 16 November 2026. Implementation design for
[REQUIREMENTS.md](REQUIREMENTS.md). Requirement semantics and its small public
interface are the baseline; module names and private representation choices
below are design choices. No production implementation or runtime verification
is claimed by this document.

## Responsibility and scope

This repository owns exact signed integers of arbitrary finite size, their
canonical sign/magnitude interchange form, decimal conversion, total integer
ordering, exact comparison with a double, and negation. It supplies one
header-only public value type, `gyldan::bigint::BigInt`.

Production dependencies are the C++ standard library only. There is no
dependency on gyldan-base, storage, the model, Python, a file format, or a
third-party arithmetic package. Tests use GoogleTest and may use
gyldan-testing's generic harness; these are test dependencies, not public-header
requirements. The implementing agent may add this repository's headers, tests,
build/package metadata and documentation when implementation is authorized.
Changes to other repositories remain outside its ownership.

Addition, subtraction, multiplication and division are not public operations.
Private bounded arithmetic used for conversion does not create a general
arithmetic API. Ordered index encoding belongs to gyldan-key-encoding, and
model value/key distinctions and journal record framing belong to gyldan-core.
There are no deferred bigint requirements in the first build.

## Public contract and integration

Implement the complete interface in [the requirements](REQUIREMENTS.md#interface),
including its standard exception types. Do not add narrowing conversions,
implicit construction from a double, operator arithmetic, or an implicit
conversion to `bool`.

| Boundary | Contract and owner |
| --- | --- |
| Construction | Signed/unsigned 64-bit input, strict decimal text, sign plus magnitude bytes, and integral finite double. Factories produce a fully normalized value or throw. |
| Observation | `sign`, `is_zero`, an owning copy from `magnitude`, canonical decimal text, and optional signed 64-bit extraction. |
| Comparison | Integer equality and total order; `compare(double)` returns partial order because NaN is unordered. No integer is rounded to a double. |
| Negation | Returns an independent value with opposite sign, except canonical zero stays non-negative. |
| Core | Core owns use of BigInt inside tagged values and canonical integer keys. BigInt itself does not decide whether a model integer, bigint property and float are equal. |
| Language/file interchange | `Sign::non_negative` or `Sign::negative`, plus least-significant-first magnitude bytes with no trailing high zero bytes; zero is an empty magnitude and non-negative sign. Enclosing sign tags, lengths and record versions are the caller's format. |
| Ordered keys | The engine adapts BigInt's sign/magnitude to the key encoder's independently defined input. In particular, it maps zero explicitly and reverses a copied little-endian magnitude for a most-significant-first encoder. Neither library includes the other's headers. |

The magnitude interchange is an explicitly specified exception to the general
big-endian stored-field convention: BIGINT-8 defines a byte sequence, not an
untyped machine word. A core record can use big-endian tags/lengths around this
little-endian byte sequence. A byte sequence of `00 01` means magnitude 256;
it must not be reinterpreted as a native integer or silently reversed by the
record codec.

Input spans and string views are borrowed only for the duration of a call;
successful construction copies their contents. `magnitude()` and `to_string()`
return owning values, so no output view is invalidated by later moves or
destruction. The type has ordinary independent value-copy semantics. All const
operations can run concurrently on the same value when no thread mutates that
value through assignment. It has no global mutable state, cache, lock or file.

## Modules and representation

Proposed layout, entirely in headers:

| Header | Responsibility |
| --- | --- |
| `gyldan/bigint/bigint.h` | Public `Sign` and `BigInt` facade; inline definitions, value ownership and required API. |
| `gyldan/bigint/detail/magnitude.h` | Canonical magnitude storage, sign normalization, comparison, bounded conversion arithmetic and shifts. |
| `gyldan/bigint/detail/decimal.h` | Decimal validation, parse and formatting over magnitude primitives. |
| `gyldan/bigint/detail/binary_float.h` | Exact finite-double decomposition and comparison, independent of object-layout bit casts. |

The first implementation stores a sign and a vector of unsigned octets in
least-significant-first order. A zero vector is empty; otherwise its final
octet is nonzero. There is no small-integer alternative representation in the
public value: a single normalized form makes equality and interchange simple.
Private vector capacity is not part of value identity or serialization, and
raw object bytes are never serialized.

Private magnitude operations are templates over a storage traits type. The
production traits use standard containers; test traits provide allocation
failure and instrumentation. Keep the concrete public facade header-only and
the conversion algorithms shared between these bindings. Traits carry private
semantic quantities such as magnitude length, byte position and binary shift;
they do not import gyldan-base merely to obtain type wrappers. Public `Sign`
names the sign state; byte radix, decimal radix and conversion bounds are named
private constants.

Every construction path ends at the same normalization routine: remove high
zero octets and replace a negative empty magnitude with non-negative zero.
Factories assemble a private candidate and return it only after it satisfies
these invariants. Copy assignment constructs the replacement before swapping;
an allocation failure leaves the destination unchanged. Move construction and
assignment explicitly leave the source as canonical zero, so every valid object
continues to satisfy the invariant. Self-copy and self-move remain valid.

## Conversion algorithms

### Integer and magnitude construction

For unsigned input, repeatedly extract the low octet and shift the unsigned
value until none remains. For signed input, obtain an unsigned magnitude
without negating a signed minimum: convert to the matching unsigned type, then
use unsigned subtraction from zero when the input is negative. The sign is
normalized after extraction. No signed overflow or shift by the word width is
allowed.

`from_magnitude` accepts redundant high zero octets, copies the span, and
normalizes it. This constructor intentionally accepts a noncanonical input
representation and produces the canonical value. A journal decoder that must
reject noncanonical records validates its input before constructing BigInt;
BigInt does not invent a stricter file-format policy.

`to_int64` first compares the magnitude against the appropriate positive or
negative limit. Out-of-range values return `std::nullopt`; they never wrap.
Only after that check is an unsigned accumulator built. The magnitude equal
to the absolute signed minimum returns `INT64_MIN` directly rather than
performing a signed negation that could overflow.

### Decimal text

Validate the complete input before conversion: the grammar is an optional
ASCII `+` or `-`, followed by one or more ASCII digits. Empty input, sign-only
input, whitespace, embedded NULs, separators, decimal points, exponent syntax
and non-ASCII digits are invalid. Use explicit character-range tests, not
locale-sensitive classification. Leading decimal zeros are accepted, then
normalized; `-000` becomes zero.

Parse digits left to right using private magnitude multiply-by-ten and
add-digit operations. Carry arithmetic uses an unsigned type wide enough for
one octet times ten plus carry. All length/capacity growth is checked before
allocation. This is conversion machinery, not an exposed arithmetic feature.

Formatting copies the magnitude into temporary workspace, repeatedly divides
that copy by ten, collects remainders, then reverses the decimal digits. Prefix
`-` only for a negative nonzero value. Zero formats as exactly `0`; a positive
value has no `+` or redundant zeros. Small-radix division uses a wide enough
unsigned intermediate. The original value is never modified.

### Integral doubles and exact comparison

The supported macOS, Linux and Windows builds use binary floating point. Make
the binary radix assumption explicit in a compile-time check; use
`std::numeric_limits<double>::digits` rather than assuming a mantissa width in
algorithm code. No compiler-specific integer width or double memory layout is
needed.

Classify NaN, infinity and zero before other operations. A finite nonzero double
is decomposed with `frexp` into an exact binary fraction and exponent. Extract
the finite significand bits by repeated exact multiplication by two, producing
an unsigned integer magnitude `M` and a signed exponent `e` such that the
absolute value is exactly `M * 2^e`. Extraction is bounded by the double's
precision, including for subnormal inputs.

For `from_double`, reject NaN, either infinity and any value for which
`trunc(value) != value` with `std::domain_error`. Both floating zeros produce
canonical zero. Shift `M` by `e`: a left shift appends the required binary
zeros, and a right shift is permitted only when the discarded bits are zero.
The integral test and discarded-bit invariant independently protect exactness.
The result is normalized and receives the input's sign.

For `compare(double)`:

1. NaN is unordered. Every BigInt is less than positive infinity and greater
   than negative infinity. Treat either floating zero as numerical zero.
2. Resolve differing signs and zeros first.
3. For nonzero values of matching sign, compare unsigned magnitudes exactly.
   If `e` is non-negative, compare BigInt's magnitude with a virtual left shift
   of `M`. If `e` is negative, compare a virtual left shift of BigInt by `-e`
   with `M`. Compare significant bit lengths first, then bits/octets from most
   significant to least significant. Virtual shifts avoid an allocation or a
   temporary the size of an enormous BigInt.
4. Reverse the magnitude result for two negative operands.

This works for fractional doubles too. For example, comparing 1 with 1.5
compares exact scaled integers, not rounded conversions. Values just above
`2^53` distinguish neighboring integers even when conversion to double would
collapse them. Exact comparison here does not prescribe the model's cross-kind
equality policy.

## Ordering, failure and costs

Integer comparison first compares signs, then magnitude lengths, then octets
from most significant to least significant. Reverse magnitude order for two
negative values. Equality compares normalized signs and octet contents.
Comparison does not allocate and never consult locale or process state.

| Operation / failure | Behavior |
| --- | --- |
| Invalid decimal grammar | `std::invalid_argument`; no partially constructed public value. |
| Invalid double conversion | `std::domain_error`; no rounding or saturation. |
| Signed extraction outside range | Empty optional; no exception. |
| Storage exhaustion / impossible container size | Standard allocation/length exception; no arbitrary mathematical precision cap or changed existing value. |
| Negation / copying / formatting | Allocation may fail; inputs remain unchanged. |
| NaN comparison | `std::partial_ordering::unordered`, not an exception. |

For `n` magnitude octets, construction/export, negation and worst-case integer
comparison are O(n). Signed extraction rejects oversize magnitudes after the
length check, then inspects at most eight octets. The simple decimal algorithms
take O(d*n) elementary work for `d` digits and O(n+d) temporary space. Exact
double comparison uses constant-size floating metadata and a linear magnitude
comparison at worst, without allocating. Optimization of decimal conversion
is optional and must preserve the same contract; no benchmark result is a
requirement here.

All output depends only on the value or input bytes, never machine byte order,
addresses or hash order. There is no persistence or transaction state in this
component. A BigInt owns dynamic runtime storage and is not a `StoreObject`;
database structures store its serialized sign/magnitude through their own
fixed-byte objects.

## Requirement coverage and acceptance tests

These tests belong to this repository. GoogleTest exercises the public type;
typed internal tests exercise production and failure-injecting storage traits.
Core and Python integration suites add their own boundary tests rather than
becoming prerequisites for the standalone library.

| Requirement | Design coverage | Acceptance evidence to implement |
| --- | --- | --- |
| BIGINT-1 | Responsibility; modules | Compile and link multiple translation units including the public header with only standard-library production dependencies; inspect exported include/target dependencies. |
| BIGINT-2 | Representation; conversion | Round-trip magnitudes and decimal values spanning zero through several thousand bits and beyond machine-word boundaries; no fixed numeric upper limit. |
| BIGINT-3 | Normalization and value lifecycle | All constructors of zero, negative zero, redundant high zero octets and leading decimal zeros agree; copies, moves and assignments preserve the invariant. |
| BIGINT-4 | Conversion algorithms | Signed minimum/maximum, unsigned maximum, explicit sign/magnitude, decimal and finite integral double construct exact expected bytes. |
| BIGINT-5 | Integral doubles | Reject both infinities, quiet NaN and positive/negative fractional values including subnormals; accept both zeros and the largest finite integral doubles. |
| BIGINT-6 | Decimal grammar | Exhaust valid optional signs and digit-only forms; refuse every listed invalid category and errors at the beginning, middle and end. |
| BIGINT-7 | Public contract; extraction | Sign, magnitude, decimal and in-range signed extraction agree; test limits and immediately adjacent values on both signs. |
| BIGINT-8 | Interchange boundary | Fixed vectors for 0, 1, 255, 256, 257 and multiword magnitudes; zero exports an empty sequence and high zero octets never appear. |
| BIGINT-9 | Ordering | Seeded random mixed-size/sign values compare against an independent decimal-string reference ordering; verify antisymmetry, equality consistency and transitivity. |
| BIGINT-10 | Exact double algorithm | Check values around powers of two, `nextafter` neighbors, `2^53-1/2^53/2^53+1`, negative mirrors, fractions, subnormals, both zeros, infinities and unordered NaN; use independently specified rational test vectors. |
| BIGINT-11 | Responsibility; negation | Zero is unchanged; double negation restores value and magnitude; public-header checks find no general arithmetic operators or methods. |

The slow reference for order uses canonical decimal strings and sign/length/
lexical rules, not the same byte comparator or the database model. Decimal
round trips alone are insufficient: retain independently written expected
strings and magnitude vectors so two matching conversion bugs cannot pass.
Random tests have fixed seeds and log a reproducer. Allocation fault tests
fail each allocation in normalization, parse, format, copy and negation, then
check source/destination invariants and absence of leaks.

Source checks inspect every library and test header, including any future
unselected platform files, with syntax-aware tooling. Enforce braced control
flow and reject preprocessor conditional directives in project code. There
should be no platform variants in this library's first implementation. Run the
standalone suite on macOS, Linux and Windows; a successful host build does not
establish the other two targets.

## Implementation sequence and completion

1. Agree the public numeric-boundary wording described below with the
   coordinator and core owner; preserve all required operations and the
   standard-library-only dependency.
2. Add the header-only target, private traits and canonical magnitude/value
   lifecycle. Implement integer/magnitude construction, extraction and total
   order with vectors and allocation-failure tests.
3. Add strict decimal parse/format with an independent reference and several
   thousand-bit round trips.
4. Add exact binary-double decomposition, construction and comparison;
   exercise every special classification and precision boundary.
5. Run standalone multi-translation-unit, dependency and syntax checks and the
   three-platform suite. Core then verifies model keys and record round trips;
   the Python wrapper verifies arbitrary Python integers preserve the same
   sign/magnitude and never pass through a double.

Completion means BIGINT-1 through BIGINT-11 have passing isolated acceptance
tests, public operations match the agreed interface, outputs are canonical,
all three target platforms pass, and the consumer boundary is demonstrated.
No database, journaling, key encoder or arithmetic expansion is required to
finish this repository.

## Remaining coordination

The [shared design rationale](../../dev-docs/DESIGN_RATIONALE.md) explains the
component-boundary policy; the public contract above defines bigint's exact
numeric and interchange responsibilities.

One requirement-level wording issue needs a recorded integration decision:
the stated C++ standard forbids bare integer interfaces, while this member's
authoritative interface explicitly takes and returns standard 64-bit numeric
values and octet sequences. This design preserves those specified numeric
conversion boundaries, uses semantic types for private lengths/positions, and
does not claim a general exception has been approved. The coordinator and core
owner must record whether the prescribed conversion methods are the intended
boundary or whether repository-local numeric wrapper signatures are needed.
That decision affects API spelling, not the algorithms, and does not justify
adding a gyldan-base dependency. Internal algorithms and tests can proceed
while it is resolved; final public-header acceptance must make the resolution
explicit.

Other remaining handshakes are validation, not new requirements: core owns
enclosing record tags/lengths and malformed-record rejection, and engine owns
the independent key encoder adaptation. See the workspace
[dependency contracts](../../dev-docs/DEPENDENCY_CONTRACTS.md).
