#define GINT_TEST_ACCESS
#include <gint/gint.h>
#undef GINT_TEST_ACCESS

#include <cstdint>
#include <utility>

#if defined(__GNUC__) || defined(__clang__)
#    define GINT_PERF_NOINLINE __attribute__((noinline))
#else
#    error "The code-generation contract supports GCC and Clang only"
#endif

using UInt64 = gint::integer<64, unsigned>;
using gint::UInt128;
using gint::UInt256;
using UInt512 = gint::integer<512, unsigned>;
using UInt1024 = gint::integer<1024, unsigned>;

extern "C" {

GINT_PERF_NOINLINE void gint_perf_add256(gint::UInt256 * out, const gint::UInt256 * lhs, const gint::UInt256 * rhs)
{
    *out = *lhs + *rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub256(gint::UInt256 * out, const gint::UInt256 * lhs, const gint::UInt256 * rhs)
{
    *out = *lhs - *rhs;
}

GINT_PERF_NOINLINE void gint_perf_add_u64(gint::UInt256 * out, const gint::UInt256 * lhs, std::uint64_t rhs)
{
    *out = *lhs + rhs;
}

GINT_PERF_NOINLINE void gint_perf_u64_add(gint::UInt256 * out, std::uint64_t lhs, const gint::UInt256 * rhs)
{
    *out = lhs + *rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub_u64(gint::UInt256 * out, const gint::UInt256 * lhs, std::uint64_t rhs)
{
    *out = *lhs - rhs;
}

// Keep fixed symbol names while exercising the C++ indirect return ABI.
#if defined(__clang__)
#    pragma clang diagnostic push
#    pragma clang diagnostic ignored "-Wreturn-type-c-linkage"
#endif

GINT_PERF_NOINLINE UInt256 gint_perf_add_u64_256_value(const UInt256 * lhs, std::uint64_t rhs)
{
    return *lhs + rhs;
}

GINT_PERF_NOINLINE UInt256 gint_perf_u64_add_256_value(std::uint64_t lhs, const UInt256 * rhs)
{
    return lhs + *rhs;
}

GINT_PERF_NOINLINE UInt256 gint_perf_sub_u64_256_value(const UInt256 * lhs, std::uint64_t rhs)
{
    return *lhs - rhs;
}

GINT_PERF_NOINLINE void gint_perf_add_assign_u64_256(UInt256 * value, std::uint64_t rhs)
{
    *value += rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub_assign_u64_256(UInt256 * value, std::uint64_t rhs)
{
    *value -= rhs;
}

GINT_PERF_NOINLINE void gint_perf_add_assign_u64_512(UInt512 * value, std::uint64_t rhs)
{
    *value += rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub_assign_u64_512(UInt512 * value, std::uint64_t rhs)
{
    *value -= rhs;
}

GINT_PERF_NOINLINE std::uint64_t gint_perf_add_u64_512_low(const UInt512 * lhs, std::uint64_t rhs)
{
    return static_cast<std::uint64_t>(*lhs + rhs);
}

GINT_PERF_NOINLINE std::uint64_t gint_perf_sub_u64_512_low(const UInt512 * lhs, std::uint64_t rhs)
{
    return static_cast<std::uint64_t>(*lhs - rhs);
}

GINT_PERF_NOINLINE void gint_perf_add_u64_512_accumulate(UInt512 * total, const UInt512 * lhs, std::uint64_t rhs)
{
    *total += *lhs + rhs;
}

GINT_PERF_NOINLINE void gint_perf_add_u64_512(UInt512 * out, const UInt512 * lhs, std::uint64_t rhs)
{
    *out = *lhs + rhs;
}

GINT_PERF_NOINLINE UInt512 gint_perf_add_u64_512_value(const UInt512 * lhs, std::uint64_t rhs)
{
    return *lhs + rhs;
}

GINT_PERF_NOINLINE void gint_perf_u64_add_512(UInt512 * out, std::uint64_t lhs, const UInt512 * rhs)
{
    *out = lhs + *rhs;
}

GINT_PERF_NOINLINE UInt512 gint_perf_u64_add_512_value(std::uint64_t lhs, const UInt512 * rhs)
{
    return lhs + *rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub_u64_512(UInt512 * out, const UInt512 * lhs, std::uint64_t rhs)
{
    *out = *lhs - rhs;
}

GINT_PERF_NOINLINE UInt512 gint_perf_sub_u64_512_value(const UInt512 * lhs, std::uint64_t rhs)
{
    return *lhs - rhs;
}

GINT_PERF_NOINLINE void gint_perf_add_u64_1024(UInt1024 * out, const UInt1024 * lhs, std::uint64_t rhs)
{
    *out = *lhs + rhs;
}

GINT_PERF_NOINLINE UInt1024 gint_perf_add_u64_1024_value(const UInt1024 * lhs, std::uint64_t rhs)
{
    return *lhs + rhs;
}

GINT_PERF_NOINLINE void gint_perf_u64_add_1024(UInt1024 * out, std::uint64_t lhs, const UInt1024 * rhs)
{
    *out = lhs + *rhs;
}

GINT_PERF_NOINLINE UInt1024 gint_perf_u64_add_1024_value(std::uint64_t lhs, const UInt1024 * rhs)
{
    return lhs + *rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub_u64_1024(UInt1024 * out, const UInt1024 * lhs, std::uint64_t rhs)
{
    *out = *lhs - rhs;
}

GINT_PERF_NOINLINE UInt1024 gint_perf_sub_u64_1024_value(const UInt1024 * lhs, std::uint64_t rhs)
{
    return *lhs - rhs;
}

#if defined(__clang__)
#    pragma clang diagnostic pop
#endif

GINT_PERF_NOINLINE void gint_perf_div256_billion(UInt256 * out, const UInt256 * value)
{
    *out = *value / UINT64_C(1000000000);
}

GINT_PERF_NOINLINE std::uint64_t gint_perf_mod256_billion(const UInt256 * value)
{
    return static_cast<std::uint64_t>(*value % UINT64_C(1000000000));
}

GINT_PERF_NOINLINE double gint_perf_u256_to_double(const UInt256 * value)
{
    return static_cast<double>(*value);
}

GINT_PERF_NOINLINE void gint_perf_mul256(gint::UInt256 * out, const gint::UInt256 * lhs, const gint::UInt256 * rhs)
{
    *out = *lhs * *rhs;
}

GINT_PERF_NOINLINE void gint_perf_mul_assign256(UInt256 * value, const UInt256 * rhs)
{
    *value *= *rhs;
}

GINT_PERF_NOINLINE void gint_perf_or128_u64(gint::UInt128 * out, const gint::UInt128 * lhs, std::uint64_t rhs)
{
    *out = *lhs | rhs;
}

GINT_PERF_NOINLINE void gint_perf_div128_u32(gint::UInt128 * out, const gint::UInt128 * lhs, std::uint32_t rhs)
{
    *out = *lhs / rhs;
}

GINT_PERF_NOINLINE void gint_perf_mul_u32(gint::UInt256 * out, const gint::UInt256 * lhs, std::uint32_t rhs)
{
    *out = *lhs * rhs;
}

GINT_PERF_NOINLINE void gint_perf_u32_mul(gint::UInt256 * out, std::uint32_t lhs, const gint::UInt256 * rhs)
{
    *out = lhs * *rhs;
}

GINT_PERF_NOINLINE void gint_perf_xor256(gint::UInt256 * out, const gint::UInt256 * lhs, const gint::UInt256 * rhs)
{
    *out = *lhs ^ *rhs;
}

GINT_PERF_NOINLINE void gint_perf_shift_left256(gint::UInt256 * out, const gint::UInt256 * value, unsigned int shift)
{
    *out = *value << shift;
}

GINT_PERF_NOINLINE void gint_perf_shift_right256(gint::UInt256 * out, const gint::UInt256 * value, unsigned int shift)
{
    *out = *value >> shift;
}

GINT_PERF_NOINLINE void gint_perf_shift_left512(UInt512 * out, const UInt512 * value, unsigned int shift)
{
    *out = *value << shift;
}

GINT_PERF_NOINLINE void gint_perf_shift_right512(UInt512 * out, const UInt512 * value, unsigned int shift)
{
    *out = *value >> shift;
}

GINT_PERF_NOINLINE void gint_perf_shift_left1024(UInt1024 * out, const UInt1024 * value, unsigned int shift)
{
    *out = *value << shift;
}

GINT_PERF_NOINLINE void gint_perf_shift_right1024(UInt1024 * out, const UInt1024 * value, unsigned int shift)
{
    *out = *value >> shift;
}

GINT_PERF_NOINLINE bool gint_perf_equal64(const UInt64 * lhs, const UInt64 * rhs)
{
    return *lhs == *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_not_equal64(const UInt64 * lhs, const UInt64 * rhs)
{
    return *lhs != *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_equal128(const UInt128 * lhs, const UInt128 * rhs)
{
    return *lhs == *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_not_equal128(const UInt128 * lhs, const UInt128 * rhs)
{
    return *lhs != *rhs;
}

// Indexed pairs expose load combining that the two-pointer probe misses.
GINT_PERF_NOINLINE bool gint_perf_equal128_indexed(const std::pair<UInt128, UInt128> * pairs, std::size_t index)
{
    const auto & pair = pairs[index & 255];
    return pair.first == pair.second;
}

GINT_PERF_NOINLINE bool gint_perf_equal256(const UInt256 * lhs, const UInt256 * rhs)
{
    return *lhs == *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_not_equal256(const UInt256 * lhs, const UInt256 * rhs)
{
    return *lhs != *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_equal512(const UInt512 * lhs, const UInt512 * rhs)
{
    return *lhs == *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_not_equal512(const UInt512 * lhs, const UInt512 * rhs)
{
    return *lhs != *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_equal1024(const UInt1024 * lhs, const UInt1024 * rhs)
{
    return *lhs == *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_not_equal1024(const UInt1024 * lhs, const UInt1024 * rhs)
{
    return *lhs != *rhs;
}

GINT_PERF_NOINLINE void gint_perf_div_u32(gint::UInt256 * quotient, const gint::UInt256 * dividend, std::uint32_t divisor)
{
    *quotient = *dividend / divisor;
}

GINT_PERF_NOINLINE std::uint32_t gint_perf_mod_u32(const gint::UInt256 * dividend, std::uint32_t divisor)
{
    return static_cast<std::uint32_t>(*dividend % divisor);
}

GINT_PERF_NOINLINE void gint_perf_div_u64(gint::UInt256 * quotient, const gint::UInt256 * dividend, std::uint64_t divisor)
{
    // Keep the non-power-of-two divisor in the positive signed-limb range.
    divisor = (divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL;
    *quotient = *dividend / divisor;
}

GINT_PERF_NOINLINE std::uint64_t gint_perf_mod_u64(const gint::UInt256 * dividend, std::uint64_t divisor)
{
    divisor = (divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL;
    return static_cast<std::uint64_t>(*dividend % divisor);
}

GINT_PERF_NOINLINE unsigned gint_perf_hex_digit(unsigned char value)
{
    return gint::detail::string_digit_value(static_cast<char>(value));
}

GINT_PERF_NOINLINE void gint_perf_u128_from_double(gint::UInt128 * out, double value)
{
    *out = value;
}

GINT_PERF_NOINLINE void gint_perf_i128_from_float(gint::Int128 * out, float value)
{
    *out = value;
}

GINT_PERF_NOINLINE bool gint_perf_i128_less_double(const gint::Int128 * lhs, double rhs)
{
    return *lhs < rhs;
}

GINT_PERF_NOINLINE bool gint_perf_u128_less_float(const gint::UInt128 * lhs, float rhs)
{
    return *lhs < rhs;
}

GINT_PERF_NOINLINE float gint_perf_u128_to_float(const gint::UInt128 * value)
{
    return static_cast<float>(*value);
}

GINT_PERF_NOINLINE double gint_perf_i128_to_double(const gint::Int128 * value)
{
    return static_cast<double>(*value);
}

GINT_PERF_NOINLINE bool gint_perf_i128_less(const gint::Int128 * lhs, const gint::Int128 * rhs)
{
    return *lhs < *rhs;
}

GINT_PERF_NOINLINE bool gint_perf_u128_less_u64(const gint::UInt128 * lhs, std::uint64_t rhs)
{
    return *lhs < rhs;
}

GINT_PERF_NOINLINE void gint_perf_div128_narrow_constant(gint::UInt128 * out, std::uint64_t dividend)
{
    *out = gint::UInt128(dividend) / gint::UInt128((static_cast<unsigned __int128>(1) << 100) + 9);
}

GINT_PERF_NOINLINE void gint_perf_mod128_narrow_constant(gint::UInt128 * out, std::uint64_t dividend)
{
    *out = gint::UInt128(dividend) % gint::UInt128((static_cast<unsigned __int128>(1) << 100) + 9);
}

GINT_PERF_NOINLINE void gint_perf_div128_negative_power_of_two(gint::Int128 * out, const gint::Int128 * dividend)
{
    *out = *dividend / -64;
}

GINT_PERF_NOINLINE void gint_perf_mod128_power_of_two(gint::Int128 * out, const gint::Int128 * dividend)
{
    *out = *dividend % gint::Int128(64);
}

GINT_PERF_NOINLINE void gint_perf_div128_signed_decimal(gint::Int128 * out, const gint::Int128 * dividend)
{
    *out = *dividend / 10;
}

GINT_PERF_NOINLINE void gint_perf_div128_unsigned_decimal(gint::UInt128 * out, const gint::UInt128 * dividend)
{
    *out = *dividend / 10u;
}

GINT_PERF_NOINLINE void gint_perf_div_assign128_constant(gint::UInt128 * out, const gint::UInt128 * values)
{
    for (unsigned i = 0; i < 256; ++i)
    {
        auto value = values[i];
        value /= gint::UInt128(10);
        out[i] = value;
    }
}

GINT_PERF_NOINLINE void gint_perf_mod_assign128_constant(gint::UInt128 * out, const gint::UInt128 * values)
{
    for (unsigned i = 0; i < 256; ++i)
    {
        auto value = values[i];
        value %= gint::UInt128(10);
        out[i] = value;
    }
}

GINT_PERF_NOINLINE void gint_perf_div128_narrow_constant_batch(gint::UInt128 * out, const std::uint64_t * values)
{
    const gint::UInt128 divisor((static_cast<unsigned __int128>(1) << 80) + 3);
    for (unsigned i = 0; i < 256; ++i)
        out[i] = gint::UInt128(values[i]) / divisor;
}

GINT_PERF_NOINLINE void gint_perf_mod128_narrow_constant_batch(gint::UInt128 * out, const std::uint64_t * values)
{
    const gint::UInt128 divisor((static_cast<unsigned __int128>(1) << 80) + 3);
    for (unsigned i = 0; i < 256; ++i)
        out[i] = gint::UInt128(values[i]) % divisor;
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_not_batch(gint::Int128 * out, const gint::Int128 * values)
{
    for (unsigned i = 0; i < 256; ++i)
        out[i] = ~values[i];
}

GINT_PERF_NOINLINE void gint_perf_u128_shift_left37_batch(gint::UInt128 * out, const gint::UInt128 * values)
{
    for (unsigned i = 0; i < 256; ++i)
        out[i] = values[i] << 37u;
}

GINT_PERF_NOINLINE void gint_perf_i128_mod_decimal(gint::Int128 * out, const gint::Int128 * values)
{
    *out = *values % 10;
}

GINT_PERF_NOINLINE void gint_perf_u128_mod_billion(gint::UInt128 * out, const gint::UInt128 * values)
{
    *out = *values % 1000000000u;
}

GINT_PERF_NOINLINE void gint_perf_u128_dot(gint::UInt128 * out, const gint::UInt128 * lhs, const gint::UInt128 * rhs)
{
    gint::UInt128 result;
    for (unsigned i = 0; i < 256; ++i)
        result += lhs[i] * rhs[i];
    *out = result;
}

GINT_PERF_NOINLINE void gint_perf_u128_add_chain(gint::UInt128 * out, const gint::UInt128 * values)
{
    gint::UInt128 result = values[0];
    for (unsigned i = 1; i < 256; ++i)
        result += values[i];
    *out = result;
}

GINT_PERF_NOINLINE void gint_perf_u128_mul_chain(gint::UInt128 * out, const gint::UInt128 * values)
{
    gint::UInt128 result = values[0];
    for (unsigned i = 1; i < 256; ++i)
        result *= values[i];
    *out = result;
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_and_batch(gint::Int128 * out, const gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        out[i] = lhs[i] & rhs[i];
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_and_assign_batch(gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        lhs[i] &= rhs[i];
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_or_batch(gint::Int128 * out, const gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        out[i] = lhs[i] | rhs[i];
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_or_assign_batch(gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        lhs[i] |= rhs[i];
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_xor_batch(gint::Int128 * out, const gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        out[i] = lhs[i] ^ rhs[i];
}

GINT_PERF_NOINLINE void gint_perf_i128_bit_xor_assign_batch(gint::Int128 * lhs, const gint::Int128 * rhs)
{
    for (unsigned i = 0; i < 256; ++i)
        lhs[i] ^= rhs[i];
}

// Expose the [2^126, 2^127) kernel after propagation of the divisor range.
// Ordinary calls to gint::divmod can keep the generic dispatch out of line.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod128_band126_127(
    gint::divmod_result<gint::UInt128> * out, const gint::UInt128 * dividend, std::uint64_t high, std::uint64_t low)
{
    using u128 = unsigned __int128;
    high = (high & ((UINT64_C(1) << 62) - 1)) | (UINT64_C(1) << 62);
    const gint::UInt128 divisor((u128(high) << 64) | (low | 1));
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *out = gint::divmod(*dividend, divisor);
    }
}

GINT_PERF_NOINLINE void gint_perf_u128_increment(gint::UInt128 * value)
{
    ++*value;
}

GINT_PERF_NOINLINE void gint_perf_i128_reduce_min_update(gint::Int128 * out, const gint::Int128 * values)
{
    gint::Int128 result = values[0];
    for (unsigned i = 1; i < 256; ++i)
        if (values[i] < result)
            result = values[i];
    *out = result;
}

GINT_PERF_NOINLINE void gint_perf_u128_reduce_min_update(gint::UInt128 * out, const gint::UInt128 * values)
{
    gint::UInt128 result = values[0];
    for (unsigned i = 1; i < 256; ++i)
        if (values[i] < result)
            result = values[i];
    *out = result;
}

GINT_PERF_NOINLINE void gint_perf_u128_reduce_sum(gint::UInt128 * out, const gint::UInt128 * values)
{
    gint::UInt128 sum;
    for (unsigned i = 0; i < 256; ++i)
        sum += values[i];
    *out = sum;
}

// Keep the divisor dynamic and in the two-limb estimate range [2^64, 2^126).
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod128_two_limbs(
    gint::divmod_result<gint::UInt128> * result, const gint::UInt128 * dividend, std::uint64_t high, std::uint64_t low)
{
    using u128 = unsigned __int128;
    high = (high & ((UINT64_C(1) << 62) - 1)) | 1;
    const gint::UInt128 divisor((u128(high) << 64) | (low | 1));
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *result = gint::divmod(*dividend, divisor);
    }
}

// A divisor in [2^96, 2^126) needs no wide runtime division, even on AArch64.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod128_high_estimate(gint::divmod_result<gint::UInt128> * out, const gint::UInt128 * dividend, unsigned __int128 bits)
{
    using u128 = unsigned __int128;
    const gint::UInt128 divisor((bits & ((u128(1) << 126) - 1)) | (u128(1) << 96) | 1);
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *out = gint::divmod(*dividend, divisor);
    }
}

// Inline the public dispatcher here so its proven single-limb divisor prunes the other kernels.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod256_u64(gint::divmod_result<gint::UInt256> * result, const gint::UInt256 * dividend, std::uint64_t divisor)
{
    divisor = (divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL;
    const gint::UInt256 wide_divisor(divisor);
    const gint::UInt256 full_width_dividend = *dividend | (gint::UInt256(1) << 255u);
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *result = gint::divmod(full_width_dividend, wide_divisor);
    }
}

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod512_u64(gint::divmod_result<UInt512> * result, const UInt512 * dividend, std::uint64_t divisor)
{
    const UInt512 wide_divisor((divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL);
    // Set the operand shape directly. GCC's out-of-line wide shift hides the
    // known top bit from the dispatcher and leaves unrelated kernels reachable.
    UInt512 full_width_dividend = *dividend;
    using DividendAccess = gint::detail::integer_test_access<512, unsigned>;
    DividendAccess::set_limb(
        full_width_dividend, UInt512::limbs - 1, DividendAccess::limb(full_width_dividend, UInt512::limbs - 1) | (UINT64_C(1) << 63));
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *result = gint::divmod(full_width_dividend, wide_divisor);
    }
}

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod1024_u64(gint::divmod_result<UInt1024> * result, const UInt1024 * dividend, std::uint64_t divisor)
{
    const UInt1024 wide_divisor((divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL);
    UInt1024 full_width_dividend = *dividend;
    using Access = gint::detail::integer_test_access<1024, unsigned>;
    Access::set_limb(
        full_width_dividend, UInt1024::limbs - 1, Access::limb(full_width_dividend, UInt1024::limbs - 1) | (UINT64_C(1) << 63));
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *result = gint::divmod(full_width_dividend, wide_divisor);
    }
}

GINT_PERF_NOINLINE std::uint64_t gint_perf_div_const10e19_1024(UInt1024 * quotient, const UInt1024 * value)
{
    return gint::detail::division_ops<1024, unsigned>::div_mod_small_constant<10000000000000000000ULL>(*value, *quotient);
}

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((flatten))
#endif
GINT_PERF_NOINLINE void
gint_perf_divmod512_dense4(gint::divmod_result<UInt512> * result, const UInt512 * dividend, const gint::UInt256 * divisor)
{
    using Access = gint::detail::integer_test_access<512, unsigned>;
    UInt512 wide_divisor(*divisor);
    Access::set_limb(
        wide_divisor, gint::UInt256::limbs - 1, Access::limb(wide_divisor, gint::UInt256::limbs - 1) | ((UINT64_C(1) << 63) | 1));
    UInt512 full_width_dividend = *dividend;
    Access::set_limb(full_width_dividend, UInt512::limbs - 1, Access::limb(full_width_dividend, UInt512::limbs - 1) | (UINT64_C(1) << 63));
#if defined(__clang__)
    [[clang::always_inline]]
#endif
    {
        *result = gint::divmod(full_width_dividend, wide_divisor);
    }
}

GINT_PERF_NOINLINE void gint_perf_add512(UInt512 * out, const UInt512 * lhs, const UInt512 * rhs)
{
    *out = *lhs + *rhs;
}

GINT_PERF_NOINLINE void gint_perf_sub512(UInt512 * out, const UInt512 * lhs, const UInt512 * rhs)
{
    *out = *lhs - *rhs;
}

GINT_PERF_NOINLINE void gint_perf_div_u64_512(UInt512 * quotient, const UInt512 * dividend, std::uint64_t divisor)
{
    divisor = (divisor & 0x7FFFFFFFFFFFFFFFULL) | 0x100000001ULL;
    *quotient = *dividend / divisor;
}

} // extern "C"
