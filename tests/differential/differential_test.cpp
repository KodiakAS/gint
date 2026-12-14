#include "oracle.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

namespace
{
class deterministic_rng
{
public:
    explicit deterministic_rng(uint64_t seed)
        : state_(seed)
    {
    }

    uint64_t next()
    {
        uint64_t value = state_;
        value ^= value << 7;
        value ^= value >> 9;
        value ^= value << 8;
        state_ = value;
        return value;
    }

    gint_differential::uint128_t next128()
    {
        const gint_differential::uint128_t high = next();
        return (high << 64) | next();
    }

private:
    uint64_t state_;
};

size_t parse_iterations(const char * text)
{
    errno = 0;
    char * end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value == 0 || std::strchr(text, '-'))
        throw std::invalid_argument("iterations must be a positive integer");
    return static_cast<size_t>(value);
}

void print_input(const std::vector<uint8_t> & input)
{
    std::cerr << "input=";
    for (size_t i = 0; i < input.size(); ++i)
        std::cerr << std::hex << std::setw(2) << std::setfill('0') << static_cast<unsigned>(input[i]);
    std::cerr << std::dec << '\n';
}

void verify_arithmetic_oracles_against_native()
{
    deterministic_rng rng(0x6a09e667f3bcc909ULL);
    for (unsigned iteration = 0; iteration < 512; ++iteration)
    {
        const gint_differential::uint128_t dividend = rng.next128();
        gint_differential::uint128_t divisor = rng.next128();
        if (divisor == 0)
            divisor = 1;

        gint_differential::uint256_reference ref_dividend;
        ref_dividend.limbs[0] = static_cast<uint64_t>(dividend);
        ref_dividend.limbs[1] = static_cast<uint64_t>(dividend >> 64);
        gint_differential::uint256_reference ref_divisor;
        ref_divisor.limbs[0] = static_cast<uint64_t>(divisor);
        ref_divisor.limbs[1] = static_cast<uint64_t>(divisor >> 64);
        const gint_differential::reference_divmod_result result = gint_differential::wide_reference_divmod(ref_dividend, ref_divisor);

        const gint_differential::uint128_t quotient
            = (static_cast<gint_differential::uint128_t>(result.quotient.limbs[1]) << 64) | result.quotient.limbs[0];
        const gint_differential::uint128_t remainder
            = (static_cast<gint_differential::uint128_t>(result.remainder.limbs[1]) << 64) | result.remainder.limbs[0];
        gint_differential::require(
            result.quotient.limbs[2] == 0 && result.quotient.limbs[3] == 0 && quotient == dividend / divisor,
            "bitwise division oracle disagrees with native UInt128 quotient");
        gint_differential::require(
            result.remainder.limbs[2] == 0 && result.remainder.limbs[3] == 0 && remainder == dividend % divisor,
            "bitwise division oracle disagrees with native UInt128 remainder");

        gint_differential::reference_uint<2> wide_ref_dividend;
        wide_ref_dividend.limbs[0] = static_cast<uint64_t>(dividend);
        wide_ref_dividend.limbs[1] = static_cast<uint64_t>(dividend >> 64);
        gint_differential::reference_uint<2> wide_ref_divisor;
        wide_ref_divisor.limbs[0] = static_cast<uint64_t>(divisor);
        wide_ref_divisor.limbs[1] = static_cast<uint64_t>(divisor >> 64);
        const auto product = gint_differential::reference_product(wide_ref_dividend, wide_ref_divisor);
        const gint_differential::uint128_t native_product = dividend * divisor;
        gint_differential::require(
            product.limbs[0] == static_cast<uint64_t>(native_product) && product.limbs[1] == static_cast<uint64_t>(native_product >> 64),
            "bitwise product oracle disagrees with native UInt128");
        const gint_differential::wide_reference_divmod_result<2> wide_result
            = gint_differential::wide_reference_divmod(wide_ref_dividend, wide_ref_divisor);
        const gint_differential::uint128_t wide_quotient
            = (static_cast<gint_differential::uint128_t>(wide_result.quotient.limbs[1]) << 64) | wide_result.quotient.limbs[0];
        const gint_differential::uint128_t wide_remainder
            = (static_cast<gint_differential::uint128_t>(wide_result.remainder.limbs[1]) << 64) | wide_result.remainder.limbs[0];
        gint_differential::require(wide_quotient == dividend / divisor, "wide division oracle disagrees with native UInt128 quotient");
        gint_differential::require(wide_remainder == dividend % divisor, "wide division oracle disagrees with native UInt128 remainder");
    }
}

template <size_t Bits>
size_t verify_equality()
{
    using namespace gint_differential;
    using UInt = gint::integer<Bits, unsigned>;
    constexpr uint64_t seed = 0xa66b0;
    deterministic_rng rng(seed);
    reference_uint<Bits / 64> initial;
    for (auto & word : initial.limbs)
        word = rng.next();
    const UInt lhs = gint_from_reference<UInt>(initial);
    for (size_t i = 0; i <= UInt::limbs; ++i)
    {
        auto other = initial;
        if (i < UInt::limbs)
            other.limbs[i] ^= uint64_t(1) << (rng.next() % 64);
        const UInt rhs = gint_from_reference<UInt>(other);
        const bool equal = wide_reference_compare(initial, other) == 0;
        if ((lhs == rhs) != equal || (lhs != rhs) == equal)
        {
            std::cerr << "equality failure: bits=" << Bits << ", seed=" << seed << ", index=" << i << '\n';
            throw std::runtime_error("single-limb comparison differs");
        }
    }
    return UInt::limbs + 1;
}

template <size_t Bits>
size_t verify_scalar_chains()
{
    using namespace gint_differential;
    using UInt = gint::integer<Bits, unsigned>;
    constexpr size_t limbs = Bits / 64;
    using Reference = reference_uint<limbs>;
    constexpr uint64_t seed = 0xa66b0;
    deterministic_rng rng(seed);
    const uint64_t max = std::numeric_limits<uint64_t>::max();
    const uint64_t scalars[] = {0, 1, max, rng.next() | 1};
    size_t checks = 0;
    for (size_t length = 0; length <= limbs; ++length)
    {
        Reference initial;
        for (auto & word : initial.limbs)
            word = rng.next();
        for (uint64_t scalar : scalars)
        {
            Reference addend = initial;
            Reference minuend = initial;
            if (scalar != 0)
            {
                addend.limbs[0] = length == 0 ? max - scalar : uint64_t(0) - scalar;
                minuend.limbs[0] = length == 0 ? scalar : scalar - 1;
                for (size_t i = 1; i < length; ++i)
                {
                    addend.limbs[i] = max;
                    minuend.limbs[i] = 0;
                }
                if (length > 0 && length < limbs)
                {
                    addend.limbs[length] &= max - 1;
                    minuend.limbs[length] |= 1;
                }
            }

            Reference operand;
            operand.limbs[0] = scalar;
            const Reference difference = wide_reference_subtract(minuend, operand);
            wide_reference_negate(operand);
            const Reference sum = wide_reference_subtract(addend, operand);
            const UInt for_add = gint_from_reference<UInt>(addend);
            const UInt for_subtract = gint_from_reference<UInt>(minuend);
            try
            {
                require(equal_wide_unsigned_bits(for_add + scalar, sum), "wide + u64 differs from oracle");
                require(equal_wide_unsigned_bits(scalar + for_add, sum), "u64 + wide differs from oracle");
                require(equal_wide_unsigned_bits(for_subtract - scalar, difference), "wide - u64 differs from oracle");
            }
            catch (const std::exception &)
            {
                std::cerr << "scalar chain failure: bits=" << Bits << ", seed=" << seed << ", length=" << length << ", scalar=" << scalar
                          << '\n';
                throw;
            }
            ++checks;
        }
    }
    return checks;
}

template <size_t Bits>
size_t verify_unsigned_division_normalization()
{
    using namespace gint_differential;
    using UInt = gint::integer<Bits, unsigned>;
    constexpr size_t limb_count = Bits / 64;
    const uint64_t seed = 0xd170d;
    std::mt19937_64 rng(seed);
    reference_uint<limb_count> one;
    one.limbs[0] = 1;
    size_t total = 0;
    const auto started = std::chrono::steady_clock::now();
    for (size_t top = 0; top < limb_count; ++top)
        for (unsigned shift = 0; shift < 64; ++shift)
        {
            reference_uint<limb_count> dividend;
            for (size_t limb = 0; limb < limb_count; ++limb)
                dividend.limbs[limb] = rng();
            reference_uint<limb_count> divisor;
            divisor.limbs[top] = uint64_t(1) << (63 - shift);
            for (unsigned shape = 0; shape < 2; ++shape)
            {
                if (shape == 1)
                {
                    if (top == 0 && shift == 63)
                        continue; // The only divisor with this length and shift is 1.
                    for (size_t limb = 0; limb < top; ++limb)
                        divisor.limbs[limb] = rng();
                    divisor.limbs[top] |= rng() & (divisor.limbs[top] - 1);
                    divisor.limbs[0] |= 1u;
                }
                const UInt actual_divisor = gint_from_reference<UInt>(divisor);
                const auto verify = [&](const reference_uint<limb_count> & value, const char * boundary)
                {
                    const UInt actual_dividend = gint_from_reference<UInt>(value);
                    try
                    {
                        verify_unsigned_division(actual_dividend, actual_divisor, value, divisor);
                    }
                    catch (const std::exception & error)
                    {
                        std::cerr << "division normalization failure: bits=" << Bits << ", seed=0x" << std::hex << seed << std::dec
                                  << ", divisor_limbs=" << top + 1 << ", shift=" << shift
                                  << ", shape=" << (shape == 0 ? "power-of-two" : "mixed") << ", boundary=" << boundary
                                  << ", dividend=" << gint::to_string(actual_dividend) << ", divisor=" << gint::to_string(actual_divisor)
                                  << ", reason=" << error.what() << '\n';
                        throw;
                    }
                    ++total;
                };
                verify(dividend, "random");

                if (shape == 0 || top == 0)
                    continue;

                // Keep the same effective length and enter the kernel with a greater dividend.
                if (top + 1 < limb_count && divisor.limbs[0] != std::numeric_limits<uint64_t>::max())
                {
                    reference_uint<limb_count> equal_length_dividend = divisor;
                    ++equal_length_dividend.limbs[0];
                    verify(equal_length_dividend, "partial equal length");
                }

                // Fit two quotient digits where possible. For odd divisors,
                // subtracting 1 from the normalized product changes only its
                // lowest limb, which can leave the top-limb estimate too big.
                // Full-width divisors with bit Bits-1 set overflow 3*d, so fall
                // back to q = 1 to still test the 0 -> 1 quotient transition.
                const bool two_quotient_limbs = top + 1 < limb_count;
                reference_uint<limb_count> exact;
                uint128_t carry = 0;
                for (size_t limb = 0; limb < limb_count; ++limb)
                {
                    // q = 2^64 + 1 for shorter divisors, or 3 at full width.
                    const uint128_t product = uint128_t(divisor.limbs[limb]) * (two_quotient_limbs ? 1u : 3u);
                    const uint128_t shifted = two_quotient_limbs && limb > 0 ? divisor.limbs[limb - 1] : 0;
                    const uint128_t sum = product + shifted + carry;
                    exact.limbs[limb] = static_cast<uint64_t>(sum);
                    carry = sum >> 64;
                }
                if (carry != 0)
                {
                    if (two_quotient_limbs)
                        continue;
                    exact = divisor;
                }
                verify(wide_reference_subtract(exact, one), "q*d - 1");
                verify(exact, "q*d");
                reference_uint<limb_count> above;
                uint128_t add_carry = 1;
                for (size_t limb = 0; limb < limb_count; ++limb)
                {
                    const uint128_t sum = uint128_t(exact.limbs[limb]) + add_carry;
                    above.limbs[limb] = static_cast<uint64_t>(sum);
                    add_carry = sum >> 64;
                }
                if (add_carry == 0)
                    verify(above, "q*d + 1");
            }
        }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - started;
    std::cout << "division normalization: bits=" << Bits << ", cases=" << total << ", seconds=" << elapsed.count() << '\n';
    return total;
}

constexpr gint_differential::uint128_t max_finite_float_u128
    = ~gint_differential::uint128_t(0) - ((gint_differential::uint128_t(1) << 104) - 1);

gint_differential::uint256_reference reference_from_uint128(gint_differential::uint128_t value)
{
    gint_differential::uint256_reference result;
    result.limbs[0] = static_cast<uint64_t>(value);
    result.limbs[1] = static_cast<uint64_t>(value >> 64);
    return result;
}

gint_differential::uint128_t signed_magnitude(gint_differential::int128_t value)
{
    if (value >= 0)
        return static_cast<gint_differential::uint128_t>(value);
    return static_cast<gint_differential::uint128_t>(-(value + 1)) + 1;
}

template <typename Float>
void verify_unsigned_native_float(gint_differential::uint128_t value, const char * message)
{
    volatile gint_differential::uint128_t runtime_value = value;
    const Float native = static_cast<Float>(runtime_value);
    const gint::UInt128 actual(value);
    const gint_differential::uint256_reference reference = reference_from_uint128(value);
    gint_differential::require(
        gint_differential::equal_float(gint_differential::reference_binary_float<Float>(reference, false), native), message);
    gint_differential::require(gint_differential::equal_float(static_cast<Float>(actual), native), message);
}

template <typename Float>
void verify_signed_native_float(gint_differential::int128_t value, const char * message)
{
    volatile gint_differential::int128_t runtime_value = value;
    const Float native = static_cast<Float>(runtime_value);
    const gint::Int128 actual(value);
    const bool negative = value < 0;
    const gint_differential::uint256_reference reference = reference_from_uint128(signed_magnitude(value));
    gint_differential::require(
        gint_differential::equal_float(gint_differential::reference_binary_float<Float>(reference, negative), native), message);
    gint_differential::require(gint_differential::equal_float(static_cast<Float>(actual), native), message);
}

void verify_float_oracle_against_native()
{
    gint_differential::rounding_guard guard;
    gint_differential::require(std::fesetround(FE_TONEAREST) == 0, "fesetround failed for native float calibration");

    const gint_differential::uint128_t unsigned_values[] = {
        0,
        1,
        (gint_differential::uint128_t(1) << 24) + 1,
        (gint_differential::uint128_t(1) << 53) + 3,
        gint_differential::uint128_t(1) << 127,
        max_finite_float_u128 - (gint_differential::uint128_t(1) << 104),
        max_finite_float_u128 - 1,
        max_finite_float_u128,
        ~gint_differential::uint128_t(0),
    };
    for (size_t i = 0; i < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++i)
    {
        if (unsigned_values[i] <= max_finite_float_u128)
            verify_unsigned_native_float<float>(unsigned_values[i], "float oracle disagrees with native unsigned __int128");
        verify_unsigned_native_float<double>(unsigned_values[i], "double oracle disagrees with native unsigned __int128");
        verify_unsigned_native_float<long double>(unsigned_values[i], "long double oracle disagrees with native unsigned __int128");
    }

    const gint_differential::int128_t signed_max = static_cast<gint_differential::int128_t>((gint_differential::uint128_t(1) << 127) - 1);
    const gint_differential::int128_t signed_min = -signed_max - 1;
    const gint_differential::int128_t signed_values[] = {
        0,
        1,
        -1,
        static_cast<gint_differential::int128_t>((gint_differential::uint128_t(1) << 54) + 3),
        -static_cast<gint_differential::int128_t>((gint_differential::uint128_t(1) << 54) + 3),
        signed_max,
        signed_min,
    };
    for (size_t i = 0; i < sizeof(signed_values) / sizeof(signed_values[0]); ++i)
    {
        verify_signed_native_float<float>(signed_values[i], "float oracle disagrees with native signed __int128");
        verify_signed_native_float<double>(signed_values[i], "double oracle disagrees with native signed __int128");
        verify_signed_native_float<long double>(signed_values[i], "long double oracle disagrees with native signed __int128");
    }

    deterministic_rng rng(0xbb67ae8584caa73bULL);
    for (unsigned iteration = 0; iteration < 256; ++iteration)
    {
        const gint_differential::uint128_t unsigned_value = rng.next128();
        const gint_differential::int128_t signed_value = static_cast<gint_differential::int128_t>(unsigned_value);
        if (unsigned_value <= max_finite_float_u128)
            verify_unsigned_native_float<float>(unsigned_value, "float oracle random unsigned __int128 calibration failed");
        verify_unsigned_native_float<double>(unsigned_value, "double oracle random unsigned __int128 calibration failed");
        verify_unsigned_native_float<long double>(unsigned_value, "long double oracle random unsigned __int128 calibration failed");
        verify_signed_native_float<float>(signed_value, "float oracle random signed __int128 calibration failed");
        verify_signed_native_float<double>(signed_value, "double oracle random signed __int128 calibration failed");
        verify_signed_native_float<long double>(signed_value, "long double oracle random signed __int128 calibration failed");
    }
}

template <typename Float>
void verify_rounding_boundaries(int rounding_mode)
{
    const unsigned precision = static_cast<unsigned>(std::numeric_limits<Float>::digits);
    const gint_differential::uint128_t lower_value = gint_differential::uint128_t(1) << (precision + 1);
    const Float lower = std::ldexp(Float(1), static_cast<int>(precision + 1));
    const Float upper = lower + Float(4);

    for (unsigned offset = 1; offset <= 3; ++offset)
    {
        const gint_differential::uint128_t value = lower_value + offset;
        const gint::UInt128 positive(value);
        const gint::Int128 negative = -gint::Int128(value);
        const bool nearest_rounds_up = offset == 3;
        const Float positive_expected = rounding_mode == FE_UPWARD || (rounding_mode == FE_TONEAREST && nearest_rounds_up) ? upper : lower;
        const Float negative_expected
            = rounding_mode == FE_DOWNWARD || (rounding_mode == FE_TONEAREST && nearest_rounds_up) ? -upper : -lower;
        const gint_differential::uint256_reference reference = reference_from_uint128(value);

        gint_differential::require(
            gint_differential::equal_float(static_cast<Float>(positive), positive_expected), "positive rounding boundary differs");
        gint_differential::require(
            gint_differential::equal_float(static_cast<Float>(negative), negative_expected), "negative rounding boundary differs");
        gint_differential::require(
            gint_differential::equal_float(gint_differential::reference_binary_float<Float>(reference, false), positive_expected),
            "positive rounding oracle boundary differs");
        gint_differential::require(
            gint_differential::equal_float(gint_differential::reference_binary_float<Float>(reference, true), negative_expected),
            "negative rounding oracle boundary differs");
    }
}

template <typename Float>
Float expected_above_max(bool negative, int rounding_mode, bool nearest_overflows)
{
    const bool to_infinity = (rounding_mode == FE_TONEAREST && nearest_overflows) || (rounding_mode == FE_UPWARD && !negative)
        || (rounding_mode == FE_DOWNWARD && negative);
    const Float magnitude = to_infinity ? std::numeric_limits<Float>::infinity() : std::numeric_limits<Float>::max();
    return negative ? -magnitude : magnitude;
}

template <typename Float, typename UInt, typename Int>
void verify_overflow_case(const UInt & magnitude, int rounding_mode, bool nearest_overflows, const char * message)
{
    const Int negative = -Int(magnitude);
    const Float positive_expected = expected_above_max<Float>(false, rounding_mode, nearest_overflows);
    const Float negative_expected = expected_above_max<Float>(true, rounding_mode, nearest_overflows);
    gint_differential::require(gint_differential::equal_float(static_cast<Float>(magnitude), positive_expected), message);
    gint_differential::require(gint_differential::equal_float(static_cast<Float>(negative), negative_expected), message);
}

template <typename Float, typename UInt>
void verify_unsigned_overflow_case(const UInt & value, int rounding_mode, bool nearest_overflows, const char * message)
{
    const Float expected = expected_above_max<Float>(false, rounding_mode, nearest_overflows);
    gint_differential::require(gint_differential::equal_float(static_cast<Float>(value), expected), message);
}

void verify_float_overflow_boundaries(int rounding_mode)
{
    using namespace gint_differential;
    const uint128_t half_ulp_u128 = uint128_t(1) << 103;
    const uint128_t midpoint_u128 = max_finite_float_u128 + half_ulp_u128;
    const struct
    {
        uint128_t input;
        float expected;
        const char * boundary;
    } uint128_cases[] = {
        {max_finite_float_u128, std::numeric_limits<float>::max(), "max_finite"},
        {midpoint_u128 - 1, expected_above_max<float>(false, rounding_mode, false), "below_midpoint"},
        {midpoint_u128, expected_above_max<float>(false, rounding_mode, true), "midpoint"},
        {~uint128_t(0), expected_above_max<float>(false, rounding_mode, true), "uint128_max"},
    };
    for (const auto & test : uint128_cases)
    {
        const float actual = static_cast<float>(gint::UInt128(test.input));
        const float reference = reference_binary_float<float>(reference_from_uint128(test.input), false);
        if (!equal_float(actual, test.expected) || !equal_float(reference, test.expected))
        {
            std::cerr << "UInt128 to float overflow failure: boundary=" << test.boundary << ", rounding_mode=" << rounding_mode
                      << ", input=" << gint::to_string(gint::UInt128(test.input)) << ", expected=" << test.expected << ", actual=" << actual
                      << ", reference=" << reference << '\n';
            throw std::runtime_error("UInt128 to float overflow boundary differs");
        }
    }

    const gint::UInt256 one = 1;
    const gint::UInt256 max_finite_integer = (one << 128) - (one << 104);
    const gint::UInt256 half_ulp = one << 103;
    const gint::UInt256 below_midpoint = max_finite_integer + half_ulp - one;
    const gint::UInt256 midpoint = max_finite_integer + half_ulp;
    const gint::UInt256 huge = one << 200;

    gint_differential::require(
        gint_differential::equal_float(static_cast<float>(max_finite_integer), std::numeric_limits<float>::max()),
        "float maximum finite integer conversion differs");
    gint_differential::require(
        gint_differential::equal_float(static_cast<float>(-gint::Int256(max_finite_integer)), -std::numeric_limits<float>::max()),
        "negative float maximum finite integer conversion differs");
    verify_overflow_case<float, gint::UInt256, gint::Int256>(
        below_midpoint, rounding_mode, false, "float overflow value below nearest midpoint differs");
    verify_overflow_case<float, gint::UInt256, gint::Int256>(midpoint, rounding_mode, true, "float overflow midpoint differs");
    verify_overflow_case<float, gint::UInt256, gint::Int256>(huge, rounding_mode, true, "float far-overflow conversion differs");
}

void verify_double_overflow_boundaries(int rounding_mode)
{
    using UInt1024 = gint::integer<1024, unsigned>;
    const UInt1024 one = 1;
    const UInt1024 max_finite_integer = std::numeric_limits<UInt1024>::max() - ((one << 971) - one);
    const UInt1024 half_ulp = one << 970;
    const UInt1024 below_midpoint = max_finite_integer + half_ulp - one;
    const UInt1024 midpoint = max_finite_integer + half_ulp;
    const UInt1024 huge = std::numeric_limits<UInt1024>::max();

    gint_differential::require(
        gint_differential::equal_float(static_cast<double>(max_finite_integer), std::numeric_limits<double>::max()),
        "double maximum finite integer conversion differs");
    verify_unsigned_overflow_case<double, UInt1024>(
        below_midpoint, rounding_mode, false, "double overflow value below nearest midpoint differs");
    verify_unsigned_overflow_case<double, UInt1024>(midpoint, rounding_mode, true, "double overflow midpoint differs");
    verify_unsigned_overflow_case<double, UInt1024>(huge, rounding_mode, true, "double far-overflow conversion differs");
}

void verify_signed_min_float_conversion()
{
    gint_differential::uint256_reference min_magnitude;
    min_magnitude.limbs[3] = uint64_t(1) << 63;
    const gint::Int256 value = std::numeric_limits<gint::Int256>::min();
    gint_differential::require(
        gint_differential::equal_float(static_cast<float>(value), gint_differential::reference_binary_float<float>(min_magnitude, true)),
        "Int256 minimum to float differs from exact oracle");
    gint_differential::require(
        gint_differential::equal_float(static_cast<double>(value), gint_differential::reference_binary_float<double>(min_magnitude, true)),
        "Int256 minimum to double differs from exact oracle");
    gint_differential::require(
        gint_differential::equal_float(
            static_cast<long double>(value), gint_differential::reference_binary_float<long double>(min_magnitude, true)),
        "Int256 minimum to long double differs from exact oracle");
}

template <size_t Bits, typename Float>
void verify_float_integer_boundaries()
{
    using namespace gint_differential;
    using Reference = reference_uint<Bits / 64>;
    const Reference zero;
    Reference min_bits;
    wide_reference_set_bit(min_bits, Bits - 1);
    const Float infinity = std::numeric_limits<Float>::infinity();
    const Float denorm = std::numeric_limits<Float>::denorm_min();
    const Float specials[] = {
        Float(0),
        -Float(0),
        denorm,
        -denorm,
        infinity,
        -infinity,
        std::numeric_limits<Float>::quiet_NaN(),
        std::numeric_limits<Float>::max(),
        -std::numeric_limits<Float>::max(),
    };
    for (Float value : specials)
    {
        verify_float_integer<Bits>(zero, value);
        verify_float_integer<Bits>(min_bits, value);
    }

    Reference three;
    three.limbs[0] = 3;
    verify_float_integer<Bits>(three, Float(3.75));
    wide_reference_negate(three);
    verify_float_integer<Bits>(three, -Float(3.75));

    const int max_exponent = std::numeric_limits<Float>::max_exponent;
    const size_t positions[] = {63, 64, 65, Bits - 2, Bits - 1};
    for (size_t position : positions)
    {
        if (position >= static_cast<size_t>(max_exponent))
            continue;
        const Float power = std::ldexp(Float(1), static_cast<int>(position));
        Reference bits;
        wide_reference_set_bit(bits, position);
        verify_float_integer<Bits>(bits, power);
        bits.limbs[0] |= 1;
        verify_float_integer<Bits>(bits, power);
        if (position != Bits - 1)
        {
            wide_reference_negate(bits);
            verify_float_integer<Bits>(bits, -power);
        }
        else
            verify_float_integer<Bits>(min_bits, -power);
    }

    // 1.5 * 2^Bits discards its leading bit and leaves a nonzero residue.
    if (Bits < static_cast<size_t>(max_exponent))
    {
        const Float wrapping = std::ldexp(Float(1.5), static_cast<int>(Bits));
        verify_float_integer<Bits>(min_bits, wrapping);
        verify_float_integer<Bits>(min_bits, -wrapping);
    }
    if (Bits + 1 < static_cast<size_t>(max_exponent))
        verify_float_integer<Bits>(zero, std::ldexp(Float(1.5), static_cast<int>(Bits + 1)));
}

template <size_t Bits>
void verify_float_integer_boundaries()
{
    verify_float_integer_boundaries<Bits, float>();
    verify_float_integer_boundaries<Bits, double>();
    verify_float_integer_boundaries<Bits, long double>();
}

void verify_deterministic_float_boundaries()
{
    static const int rounding_modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    gint_differential::rounding_guard guard;
    for (size_t i = 0; i < sizeof(rounding_modes) / sizeof(rounding_modes[0]); ++i)
    {
        const int rounding_mode = rounding_modes[i];
        gint_differential::require(std::fesetround(rounding_mode) == 0, "fesetround failed for deterministic float boundaries");
        verify_rounding_boundaries<float>(rounding_mode);
        verify_rounding_boundaries<double>(rounding_mode);
        verify_float_overflow_boundaries(rounding_mode);
        verify_double_overflow_boundaries(rounding_mode);
        verify_signed_min_float_conversion();
        verify_float_integer_boundaries<128>();
        verify_float_integer_boundaries<256>();
        verify_float_integer_boundaries<512>();
        verify_float_integer_boundaries<1024>();
    }
}

gint_differential::reference_uint<2> reference_words(gint_differential::uint128_t value)
{
    gint_differential::reference_uint<2> words;
    words.limbs[0] = static_cast<uint64_t>(value);
    words.limbs[1] = static_cast<uint64_t>(value >> 64);
    return words;
}

void verify_int128_high_divisor_transitions()
{
    using namespace gint_differential;
    constexpr uint64_t seed = 0x5ec10d;
    deterministic_rng rng(seed);
    const uint128_t top_bit = uint128_t(1) << 127;
    const uint128_t band_bit = top_bit >> 1;

    for (unsigned sample = 0; sample < 96; ++sample)
    {
        const uint64_t low = rng.next();
        const uint64_t high = rng.next();
        const uint128_t raw = (uint128_t(high) << 64) | low;
        const uint128_t divisor = sample % 2 ? top_bit | raw : band_bit | (raw & (band_bit - 1));
        const auto divisor_words = reference_words(divisor);
        const gint::UInt128 u_divisor(divisor);
        for (unsigned quotient = 1; quotient <= 3 && divisor <= ~uint128_t(0) / quotient; ++quotient)
        {
            const uint128_t product = quotient * divisor;
            for (int offset : {-1, 0, 1})
            {
                if (product == ~uint128_t(0) && offset == 1)
                    continue;
                const uint128_t dividend = product + offset;
                try
                {
                    const auto dividend_words = reference_words(dividend);
                    verify_unsigned_division(gint::UInt128(dividend), u_divisor, dividend_words, divisor_words);
                    if (divisor >= top_bit)
                    {
                        const gint::Int128 min(top_bit);
                        const auto min_words = reference_words(top_bit);
                        const auto large_divided_by_min = wide_reference_divmod(divisor_words, min_words);
                        const auto min_divided_by_large = wide_reference_divmod(min_words, divisor_words);
                        require(
                            equal_wide_signed_bits(divisor / min, make_wide_signed_reference<128>(large_divided_by_min.quotient, true)),
                            "unsigned scalar / signed minimum differs from oracle");
                        require(
                            equal_wide_signed_bits(divisor % min, make_wide_signed_reference<128>(large_divided_by_min.remainder, false)),
                            "unsigned scalar % signed minimum differs from oracle");
                        require(
                            equal_wide_signed_bits(min / divisor, make_wide_signed_reference<128>(min_divided_by_large.quotient, true)),
                            "signed minimum / unsigned scalar differs from oracle");
                        require(
                            equal_wide_signed_bits(min % divisor, make_wide_signed_reference<128>(min_divided_by_large.remainder, true)),
                            "signed minimum % unsigned scalar differs from oracle");
                    }
                    if (divisor < top_bit && dividend < top_bit)
                    {
                        for (bool lhs_negative : {false, true})
                            for (bool rhs_negative : {false, true})
                                verify_wide_signed_division(
                                    gint::Int128(lhs_negative ? -dividend : dividend),
                                    gint::Int128(rhs_negative ? -divisor : divisor),
                                    make_wide_signed_reference<128>(dividend_words, lhs_negative),
                                    make_wide_signed_reference<128>(divisor_words, rhs_negative));
                    }
                }
                catch (const std::exception &)
                {
                    std::cerr << "128-bit quotient transition: seed=" << seed << ", sample=" << sample << ", q=" << quotient
                              << ", offset=" << offset << ", divisor=" << u_divisor << '\n';
                    throw;
                }
            }
        }
    }
}

template <size_t Bits, typename Float>
void verify_ieee_truncation(const gint_differential::reference_float_parts<Float> & parts, Float input)
{
    using namespace gint_differential;
    verify_float_integer<Bits>(reference_float_to_integer<Bits>(parts, false), input);
}

template <typename Float, typename Word>
void verify_ieee_input_words(int exponent_bits)
{
    using namespace gint_differential;
    if (!std::numeric_limits<Float>::is_iec559 || sizeof(Float) != sizeof(Word))
        return;
    constexpr uint64_t seed = 0xc2c427;
    deterministic_rng rng(seed);
    const int fraction_bits = std::numeric_limits<Float>::digits - 1;
    const Word fraction_mask = (Word(1) << fraction_bits) - 1;
    const Word exponent_mask = (Word(1) << exponent_bits) - 1;
    for (unsigned exponent = 0; exponent <= exponent_mask; ++exponent)
        for (unsigned shape = 0; shape < 4; ++shape)
        {
            const Word fraction = shape == 0 ? 0 : shape == 1 ? 1 : shape == 2 ? fraction_mask : Word(rng.next()) & fraction_mask;
            const Word raw = (Word(exponent) << fraction_bits) | fraction;
            const uint64_t low = rng.next();
            const uint64_t high = rng.next();
            const uint128_t integer = (uint128_t(high) << 64) | low;
            for (Word sign : {Word(0), Word(1) << (fraction_bits + exponent_bits)})
            {
                const Word bits = raw | sign;
                Float input;
                std::memcpy(&input, &bits, sizeof(input));
                try
                {
                    verify_float_integer<128>(reference_words(integer), input);
                    // Use the independent oracle's truncation to exercise equality
                    // and fractional tails, as well as comparisons to random integers.
                    const reference_float_parts<Float> parts(input);
                    verify_ieee_truncation<64>(parts, input);
                    verify_ieee_truncation<128>(parts, input);
                    verify_ieee_truncation<256>(parts, input);
                    verify_ieee_truncation<512>(parts, input);
                    verify_ieee_truncation<1024>(parts, input);
                }
                catch (const std::exception &)
                {
                    std::cerr << "IEEE input: seed=" << seed << ", precision=" << fraction_bits + 1 << ", raw=0x" << std::hex << bits
                              << std::dec << ", shape=" << shape << '\n';
                    throw;
                }
            }
        }
}

std::string patterned_digits(size_t length, unsigned base)
{
    std::string result(length, '0');
    for (size_t i = 0; i < length; ++i)
        result[i] = gint_differential::reference_digit_character(static_cast<unsigned>((i * 13u + 5u) % base), (i & 1u) != 0);
    result[0] = '1';
    return result;
}

void verify_uint1024_parser_boundaries()
{
    struct ParserBoundary
    {
        unsigned base;
        size_t multi_limb_digits;
        size_t over_width_digits;
        char invalid_digit;
    };
    const ParserBoundary boundaries[] = {
        {2, 769, 2051, '2'},
        {8, 257, 701, '8'},
        {16, 193, 513, 'g'},
    };

    for (size_t i = 0; i < sizeof(boundaries) / sizeof(boundaries[0]); ++i)
    {
        const ParserBoundary & boundary = boundaries[i];
        const std::string multi_limb = patterned_digits(boundary.multi_limb_digits, boundary.base);
        const std::string over_width = patterned_digits(boundary.over_width_digits, boundary.base);
        gint_differential::verify_parser_1024_power_of_two_api(multi_limb, boundary.base);
        gint_differential::verify_parser_1024_power_of_two_api(over_width, boundary.base);
        gint_differential::verify_parser_1024_power_of_two_api("-" + over_width, boundary.base);

        std::string invalid = multi_limb;
        invalid[invalid.size() / 2] = boundary.invalid_digit;
        gint_differential::verify_parser_1024_power_of_two_api(invalid, boundary.base);
        invalid[invalid.size() / 2] = '@';
        gint_differential::verify_parser_1024_power_of_two_api(invalid, boundary.base);
        invalid[invalid.size() / 2] = '`';
        gint_differential::verify_parser_1024_power_of_two_api(invalid, boundary.base);
    }
}
} // namespace

int main(int argc, char ** argv)
{
    try
    {
        const size_t iterations_per_seed = argc > 1 ? parse_iterations(argv[1]) : 512;
        verify_arithmetic_oracles_against_native();
        const size_t equality_cases
            = verify_equality<64>() + verify_equality<128>() + verify_equality<256>() + verify_equality<512>() + verify_equality<1024>();
        const size_t scalar_cases = verify_scalar_chains<64>() + verify_scalar_chains<128>() + verify_scalar_chains<256>()
            + verify_scalar_chains<512>() + verify_scalar_chains<1024>();
        size_t division_cases = verify_unsigned_division_normalization<64>();
        division_cases += verify_unsigned_division_normalization<128>();
        division_cases += verify_unsigned_division_normalization<256>();
        division_cases += verify_unsigned_division_normalization<512>();
        division_cases += verify_unsigned_division_normalization<1024>();
        verify_float_oracle_against_native();
        verify_deterministic_float_boundaries();
        verify_ieee_input_words<float, uint32_t>(8);
        verify_ieee_input_words<double, uint64_t>(11);
        verify_int128_high_divisor_transitions();
        verify_uint1024_parser_boundaries();
        // Punctuation immediately before 'a' in ASCII used to underflow in the
        // power-of-two parser's case-folding arithmetic and become digit 9.
        gint_differential::verify_parser_api("123@456", 16);
        gint_differential::verify_parser_api("123`456", 16);

        const uint8_t wide_512_division[] = {0x00, 0x0f, 0xff, 0x01, 0x7f, 0x80, 0x55, 0xaa};
        const uint8_t wide_1024_division[] = {0x00, 0x4c, 0x13, 0x37, 0xfe, 0x80, 0x5a, 0xa5};
        gint_differential::exercise_input(wide_512_division, sizeof(wide_512_division));
        gint_differential::exercise_input(wide_1024_division, sizeof(wide_1024_division));

        std::vector<uint8_t> signed_min_division(66, 0);
        signed_min_division[1] = 0xffu;
        gint_differential::exercise_input(signed_min_division.data(), signed_min_division.size());

        const uint64_t seeds[] = {
            0x243f6a8885a308d3ULL,
            0x9e3779b97f4a7c15ULL,
            0xa4093822299f31d0ULL,
            0x13198a2e03707344ULL,
        };

        size_t total = 0;
        for (size_t seed_index = 0; seed_index < sizeof(seeds) / sizeof(seeds[0]); ++seed_index)
        {
            deterministic_rng rng(seeds[seed_index]);
            for (size_t iteration = 0; iteration < iterations_per_seed; ++iteration)
            {
                const size_t size = 4 + static_cast<size_t>(rng.next() % 509u);
                std::vector<uint8_t> input(size);
                for (size_t i = 0; i < size; ++i)
                    input[i] = static_cast<uint8_t>(rng.next());

                input[0] = static_cast<uint8_t>(iteration % 3u);
                if (input[0] == 1)
                    input[2] = static_cast<uint8_t>((input[2] & ~3u) | ((iteration / 3u) & 3u));

                try
                {
                    gint_differential::exercise_input(input.data(), input.size());
                }
                catch (const std::exception & error)
                {
                    std::cerr << "differential failure: seed=0x" << std::hex << seeds[seed_index] << std::dec << ", iteration=" << iteration
                              << ", reason=" << error.what() << '\n';
                    print_input(input);
                    return 1;
                }
                ++total;
            }
        }

        std::cout << "differential checks passed: " << total << " deterministic cases, " << division_cases
                  << " division normalization cases, " << scalar_cases << " scalar add/sub cases, " << equality_cases
                  << " equality cases\n";
        return 0;
    }
    catch (const std::exception & error)
    {
        std::cerr << "differential runner error: " << error.what() << '\n';
        return 2;
    }
}
