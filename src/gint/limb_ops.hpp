#pragma once

#include "configuration.hpp"

// Integer forward declarations, type traits, and fixed-size limb operations.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

//=== Forward declarations & type aliases ====================================
template <size_t Bits, typename Signed>
class integer;

template <typename Integer>
struct divmod_result;

template <size_t Bits, typename Signed>
divmod_result<integer<Bits, Signed>> divmod(const integer<Bits, Signed> &, const integer<Bits, Signed> &);

using Int128 = integer<128, signed>;
using UInt128 = integer<128, unsigned>;
using Int256 = integer<256, signed>;
using UInt256 = integer<256, unsigned>;

//=== Internal helper utilities ==============================================
namespace detail
{
#ifdef GINT_TEST_ACCESS
template <size_t Bits, typename Signed>
struct integer_test_access;
#endif

template <size_t Bits, typename Signed>
integer<Bits, Signed> parse_string_range(const char * begin, const char * end, unsigned base);

template <unsigned BitsPerDigit, size_t Bits, typename Signed>
integer<Bits, Signed> parse_power_of_two_range(const char * begin, const char * end, bool negative);

template <size_t Bits>
struct storage_count
{
    static_assert(Bits >= 64, "Bits must be at least 64");
    static_assert(Bits <= 1024, "Bits must be at most 1024");
    static_assert((Bits & (Bits - 1)) == 0, "Bits must be a power of two");
    static constexpr size_t value = Bits / 64;
};

template <size_t... I>
struct index_sequence
{
};

template <size_t N, size_t... I>
struct make_index_sequence : make_index_sequence<N - 1, N - 1, I...>
{
};

template <size_t... I>
struct make_index_sequence<0, I...>
{
    using type = index_sequence<I...>;
};

// Some standard libraries exclude native 128-bit integers in strict C++11 mode.
template <typename T>
using is_signed = std::integral_constant<bool, std::is_signed<T>::value || std::is_same<T, __int128>::value>;

template <typename T>
using is_unsigned = std::integral_constant<bool, std::is_unsigned<T>::value || std::is_same<T, unsigned __int128>::value>;

template <typename T>
using is_native_128 = std::integral_constant<bool, std::is_same<T, __int128>::value || std::is_same<T, unsigned __int128>::value>;

template <typename T>
using is_integral = std::integral_constant<bool, std::is_integral<T>::value || is_native_128<T>::value>;

template <typename T>
using enable_integral = typename std::enable_if<is_integral<T>::value, int>::type;
template <typename T>
using enable_float = typename std::enable_if<std::is_floating_point<T>::value, int>::type;
template <typename T>
using enable_scalar = typename std::enable_if<is_integral<T>::value || std::is_floating_point<T>::value, int>::type;

GINT_CONSTEXPR14 GINT_FORCE_INLINE void store_u128(uint64_t * data, unsigned __int128 value) noexcept
{
    data[0] = static_cast<uint64_t>(value);
    data[1] = static_cast<uint64_t>(value >> 64);
}

template <size_t L, size_t First>
struct limb_difference
{
    template <typename Storage>
    static constexpr uint64_t eval(const Storage & lhs, const Storage & rhs) noexcept
    {
        return (lhs.words[L - 1] ^ rhs.words[L - 1]) | limb_difference<L - 1, First>::eval(lhs, rhs);
    }
};

template <size_t First>
struct limb_difference<First, First>
{
    template <typename Storage>
    static constexpr uint64_t eval(const Storage &, const Storage &) noexcept
    {
        return 0;
    }
};

// Compute the high 128 bits of a 128x128->256 multiplication using
// 64x64 partial products. Inlines well on GCC/Clang and maps to umulh
// on AArch64 and efficient MUL+SHRD sequences on x86_64.
GINT_FORCE_INLINE unsigned __int128
mulhi_u128(unsigned __int128 a, unsigned __int128 b, uint64_t * low = nullptr, unsigned __int128 upper = 0) noexcept
{
    const unsigned __int128 a0 = static_cast<uint64_t>(a);
    const unsigned __int128 a1 = a >> 64;
    const unsigned __int128 b0 = static_cast<uint64_t>(b);
    const unsigned __int128 b1 = b >> 64;
    const unsigned __int128 high = upper + a1 * b1;
    const unsigned __int128 t0 = a0 * b0;
    const unsigned __int128 t1 = a0 * b1 + (t0 >> 64);
    const unsigned __int128 t2 = a1 * b0 + static_cast<uint64_t>(t1);
    if (low)
    {
        low[0] = static_cast<uint64_t>(t0);
        low[1] = static_cast<uint64_t>(t2);
    }
    return high + (t1 >> 64) + (t2 >> 64);
}

// Fast high-half multiply for division reciprocal paths where the middle
// accumulation is proven not to wrap modulo 2^128. Use mulhi_u128 for the
// general 128x128->256 high-half contract.
inline unsigned __int128 mulhi_u128_no_middle_wrap(unsigned __int128 a, unsigned __int128 b, bool narrow = false) noexcept
{
    const unsigned __int128 a0 = static_cast<uint64_t>(a);
    const unsigned __int128 a1 = a >> 64;
    const unsigned __int128 b0 = static_cast<uint64_t>(b);
    const unsigned __int128 b1 = b >> 64;
    const unsigned __int128 t0 = narrow ? 0 : a0 * b0;
    const unsigned __int128 t1 = a0 * b1;
    const unsigned __int128 t2 = a1 * b0;
    const unsigned __int128 t3 = a1 * b1;
    const unsigned __int128 s = (t0 >> 64) + t1 + t2;
    return t3 + (s >> 64);
}

#if GINT_ARCH_X86_64
GINT_FORCE_INLINE uint64_t divrem_u128_u64(uint64_t low, uint64_t divisor, uint64_t & remainder) noexcept
{
    // The high limb on entry must be below the nonzero divisor so the
    // quotient fits in one limb. The returned remainder preserves that bound.
    // A register operand supplies the size in Intel syntax and avoids a spill.
#    if GINT_DETAIL_X86_64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ >= 8
    unsigned __int128 pair;
    __asm__("div{q %[divisor]| %[divisor]}" : "=A"(pair) : "a"(low), "d"(remainder), [divisor] "r"(divisor) : "cc");
    remainder = static_cast<uint64_t>(pair >> 64);
    return static_cast<uint64_t>(pair);
#    else
    __asm__("div{q %[divisor]| %[divisor]}" : "+a"(low), "+d"(remainder) : [divisor] "r"(divisor) : "cc");
    return low;
#    endif
}
#endif

// Older GCC can identify a known integral argument during constant evaluation.
GINT_FORCE_INLINE constexpr bool use_constexpr_limb_path(uint64_t word) noexcept
{
#if __cplusplus < 201402L
    return (void)word, false;
#elif GINT_HAS_IS_CONSTANT_EVALUATED
    return (void)word, __builtin_is_constant_evaluated();
#else
    return __builtin_constant_p(word);
#endif
}

#if GINT_DETAIL_X86_64_CARRY_INTRINSICS
using limb_carry_type = unsigned char;

GINT_FORCE_INLINE uint64_t add_with_carry(uint64_t lhs, uint64_t rhs, limb_carry_type & carry) noexcept
{
    unsigned long long result;
    carry = _addcarry_u64(carry, lhs, rhs, &result);
    return result;
}

GINT_FORCE_INLINE uint64_t sub_with_borrow(uint64_t lhs, uint64_t rhs, limb_carry_type & borrow) noexcept
{
    unsigned long long result;
    borrow = _subborrow_u64(borrow, lhs, rhs, &result);
    return result;
}
#elif GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
using limb_carry_type = unsigned long long;

GINT_FORCE_INLINE uint64_t add_with_carry(uint64_t lhs, uint64_t rhs, limb_carry_type & carry) noexcept
{
    return __builtin_addcll(lhs, rhs, carry, &carry);
}

GINT_FORCE_INLINE uint64_t sub_with_borrow(uint64_t lhs, uint64_t rhs, limb_carry_type & borrow) noexcept
{
    return __builtin_subcll(lhs, rhs, borrow, &borrow);
}
#else
using limb_carry_type = unsigned __int128;

GINT_FORCE_INLINE uint64_t add_with_carry(uint64_t lhs, uint64_t rhs, limb_carry_type & carry) noexcept
{
    const unsigned __int128 sum = static_cast<unsigned __int128>(lhs) + rhs + carry;
    carry = sum >> 64;
    return static_cast<uint64_t>(sum);
}

GINT_FORCE_INLINE uint64_t sub_with_borrow(uint64_t lhs, uint64_t rhs, limb_carry_type & borrow) noexcept
{
    const unsigned __int128 subtrahend = static_cast<unsigned __int128>(rhs) + borrow;
    borrow = lhs < subtrahend;
    return static_cast<uint64_t>(lhs - subtrahend);
}
#endif

template <size_t L, bool Subtract>
GINT_FORCE_INLINE void add_sub_runtime(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
#if GINT_DETAIL_AARCH64_GCC && GINT_ENABLE_AARCH64_LIMB_ASM
    if (L >= 4)
    {
        uint64_t bit = 0;
        for (size_t i = 0; i < L; i += 4)
        {
            if (!Subtract)
                __asm__("cmp %[bit], #1\n\t"
                        "adcs %0, %5, %x9\n\t"
                        "adcs %1, %6, %x10\n\t"
                        "adcs %2, %7, %x11\n\t"
                        "adcs %3, %8, %x12\n\t"
                        "cset %[bit], cs"
                        : "=&r"(dst[i + 0]), "=&r"(dst[i + 1]), "=&r"(dst[i + 2]), "=&r"(dst[i + 3]), [bit] "+r"(bit)
                        : "r"(lhs[i + 0]),
                          "r"(lhs[i + 1]),
                          "r"(lhs[i + 2]),
                          "r"(lhs[i + 3]),
                          "rZ"(rhs[i + 0]),
                          "rZ"(rhs[i + 1]),
                          "rZ"(rhs[i + 2]),
                          "rZ"(rhs[i + 3])
                        : "cc");
            else
                __asm__("cmp xzr, %[bit]\n\t"
                        "sbcs %0, %5, %x9\n\t"
                        "sbcs %1, %6, %x10\n\t"
                        "sbcs %2, %7, %x11\n\t"
                        "sbcs %3, %8, %x12\n\t"
                        "cset %[bit], cc"
                        : "=&r"(dst[i + 0]), "=&r"(dst[i + 1]), "=&r"(dst[i + 2]), "=&r"(dst[i + 3]), [bit] "+r"(bit)
                        : "r"(lhs[i + 0]),
                          "r"(lhs[i + 1]),
                          "r"(lhs[i + 2]),
                          "r"(lhs[i + 3]),
                          "rZ"(rhs[i + 0]),
                          "rZ"(rhs[i + 1]),
                          "rZ"(rhs[i + 2]),
                          "rZ"(rhs[i + 3])
                        : "cc");
        }
        return;
    }
#elif GINT_DETAIL_X86_64_GCC && GINT_DETAIL_X86_64_CARRY_INTRINSICS
    if (L == 4)
    {
        uint64_t x0 = lhs[0], x1 = lhs[1], x2 = lhs[2], x3 = lhs[3];
        if (!Subtract)
            __asm__("{addq %4, %0|add %0, %4}\n\t"
                    "{adcq %5, %1|adc %1, %5}\n\t"
                    "{adcq %6, %2|adc %2, %6}\n\t"
                    "{adcq %7, %3|adc %3, %7}"
                    : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+r"(x3)
                    : "rm"(rhs[0]), "rm"(rhs[1]), "rm"(rhs[2]), "rm"(rhs[3])
                    : "cc");
        else
            __asm__("{subq %4, %0|sub %0, %4}\n\t"
                    "{sbbq %5, %1|sbb %1, %5}\n\t"
                    "{sbbq %6, %2|sbb %2, %6}\n\t"
                    "{sbbq %7, %3|sbb %3, %7}"
                    : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+r"(x3)
                    : "rm"(rhs[0]), "rm"(rhs[1]), "rm"(rhs[2]), "rm"(rhs[3])
                    : "cc");
        dst[0] = x0;
        dst[1] = x1;
        dst[2] = x2;
        dst[3] = x3;
        return;
    }
#endif
    limb_carry_type carry = 0;
    for (size_t i = 0; i < L; ++i)
    {
        dst[i] = Subtract ? sub_with_borrow(lhs[i], rhs[i], carry) : add_with_carry(lhs[i], rhs[i], carry);
    }
}

template <size_t L, bool Subtract>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void add_sub_limbs(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    if (L > 1 && !use_constexpr_limb_path(lhs[0] ^ rhs[0]))
        return add_sub_runtime<L, Subtract>(dst, lhs, rhs);
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < L; ++i)
    {
        const unsigned __int128 x = lhs[i];
        const unsigned __int128 y = rhs[i] + carry;
        dst[i] = static_cast<uint64_t>(Subtract ? x - y : x + y);
        carry = Subtract ? x < y : (x + y) >> 64;
    }
}

enum class bitwise_op
{
    bit_not,
    bit_and,
    bit_or,
    bit_xor
};

// The fixed chain writes every limb and also permits dst == lhs.
template <size_t L, bool Subtract>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void scalar_add_sub_loop(uint64_t * dst, const uint64_t * lhs, uint64_t carry) noexcept
{
    for (size_t i = 0; i < L; ++i)
    {
        const uint64_t old = lhs[i];
        const uint64_t result = Subtract ? old - carry : old + carry;
        dst[i] = result;
        // Comparing against the incoming carry lets x86 Clang form an ADC chain.
        carry = Subtract ? old < carry : result < carry;
    }
}

template <size_t L, bool Subtract, bool Full512 = (L == 8)>
GINT_FORCE_INLINE void scalar_add_sub_runtime(uint64_t * dst, const uint64_t * lhs, uint64_t rhs, uint64_t extend) noexcept
{
#if GINT_ENABLE_AARCH64_LIMB_ASM && GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
    if (Full512 && !extend)
    {
        if (__builtin_constant_p(rhs) && !rhs)
        {
            for (size_t i = 0; i < 8; ++i)
                dst[i] = lhs[i];
            return;
        }
        // SUBS sets carry on no borrow. Adding -1 plus that carry
        // subtracts the incoming borrow from each remaining limb.
        const uint64_t low = lhs[0];
        dst[0] = Subtract ? low - rhs : low + rhs;
        limb_carry_type carry = Subtract ? low >= rhs : dst[0] < rhs;
        for (size_t i = 1; i < 8; ++i)
            dst[i] = add_with_carry(lhs[i], Subtract ? ~uint64_t(0) : 0, carry);
        // Keep the carry chain together when the high word is used. This
        // avoids NZCV spills in chained sums while allowing low-only results.
        __asm__("" : "+r"(dst[4]), "+r"(dst[5]), "+r"(dst[6]), "+r"(dst[7]));
        return;
    }
#endif
#if (GINT_ARCH_AARCH64 && GINT_ENABLE_AARCH64_LIMB_ASM) || GINT_DETAIL_X86_64_FLAG_OUTPUTS
    if (L >= 4)
    {
        uint64_t x0 = lhs[0], x1 = lhs[1], x2 = lhs[2], x3 = lhs[3];
#    if GINT_ARCH_AARCH64
        // Independent inputs let the compiler reuse the original value
        // after a non-mutating operation without copying it first.
        uint64_t carry;
        if (!Subtract)
            __asm__("adds %0, %[a0], %[rhs]\n\t"
                    "adcs %1, %[a1], %x[extend]\n\t"
                    "adcs %2, %[a2], %x[extend]\n\t"
                    "adcs %3, %[a3], %x[extend]\n\t"
                    "cset %[carry], cs"
                    : "=&r"(x0), "=&r"(x1), "=&r"(x2), "=&r"(x3), [carry] "=r"(carry)
                    : [a0] "r"(x0), [a1] "r"(x1), [a2] "r"(x2), [a3] "r"(x3), [extend] "rZ"(extend), [rhs] "r"(rhs)
                    : "cc");
        else
            __asm__("subs %0, %[a0], %[rhs]\n\t"
                    "sbcs %1, %[a1], %x[extend]\n\t"
                    "sbcs %2, %[a2], %x[extend]\n\t"
                    "sbcs %3, %[a3], %x[extend]\n\t"
                    "cset %[carry], cc"
                    : "=&r"(x0), "=&r"(x1), "=&r"(x2), "=&r"(x3), [carry] "=r"(carry)
                    : [a0] "r"(x0), [a1] "r"(x1), [a2] "r"(x2), [a3] "r"(x3), [extend] "rZ"(extend), [rhs] "r"(rhs)
                    : "cc");

#    else
        if (Full512 && __builtin_constant_p(extend) && !extend)
        {
            // Materialize -CF in one instruction. Adding the carry to the high
            // half is subtracting this sign-extended mask, and vice versa.
            uint64_t mask;
            if (!Subtract)
            {
                x0 = rhs;
                __asm__("{addq %5, %0|add %0, %5}\n\t"
                        "{adcq $0, %1|adc %1, 0}\n\t"
                        "{adcq $0, %2|adc %2, 0}\n\t"
                        "{adcq $0, %3|adc %3, 0}\n\t"
                        "{sbbq %4, %4|sbb %4, %4}"
                        : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+r"(x3), "=r"(mask)
                        : "rm"(lhs[0])
                        : "cc");
            }
            else
                __asm__("{subq %5, %0|sub %0, %5}\n\t"
                        "{sbbq $0, %1|sbb %1, 0}\n\t"
                        "{sbbq $0, %2|sbb %2, 0}\n\t"
                        "{sbbq $0, %3|sbb %3, 0}\n\t"
                        "{sbbq %4, %4|sbb %4, %4}"
                        : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+r"(x3), "=r"(mask)
                        : "rm"(rhs)
                        : "cc");
            dst[0] = x0;
            dst[1] = x1;
            dst[2] = x2;
            dst[3] = x3;
            scalar_add_sub_runtime<4, !Subtract>(dst + 4, lhs + 4, mask, mask);
            return;
        }
        unsigned char carry;
        if (!Subtract)
            __asm__("{addq %[rhs], %0|add %0, %[rhs]}\n\t"
                    "{adcq %[extend], %1|adc %1, %[extend]}\n\t"
                    "{adcq %[extend], %2|adc %2, %[extend]}\n\t"
                    "{adcq %[extend], %3|adc %3, %[extend]}"
                    : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+&r"(x3), [carry] "=@ccc"(carry)
                    : [rhs] "r"(rhs), [extend] "re"(extend)
                    : "cc");
        else
            __asm__("{subq %[rhs], %0|sub %0, %[rhs]}\n\t"
                    "{sbbq %[extend], %1|sbb %1, %[extend]}\n\t"
                    "{sbbq %[extend], %2|sbb %2, %[extend]}\n\t"
                    "{sbbq %[extend], %3|sbb %3, %[extend]}"
                    : "+&r"(x0), "+&r"(x1), "+&r"(x2), "+&r"(x3), [carry] "=@ccc"(carry)
                    : [rhs] "r"(rhs), [extend] "re"(extend)
                    : "cc");
#    endif
        dst[0] = x0;
        dst[1] = x1;
        dst[2] = x2;
        dst[3] = x3;
        if (L > 4)
        {
            // An unsigned block propagates 0 or 1. A negative addend
            // propagates -1 or 0 and keeps its sign extension only for -1.
            rhs = extend + carry;
            extend &= rhs;
            // Keep a wider operation's suffix on the same four-limb path.
            scalar_add_sub_runtime<(L > 4 ? L - 4 : 4), Subtract, false>(dst + 4, lhs + 4, rhs, extend);
        }
        return;
    }
#endif
    if (extend)
        scalar_add_sub_loop<L, !Subtract>(dst, lhs, -rhs);
    else
        scalar_add_sub_loop<L, Subtract>(dst, lhs, rhs);
}

template <size_t L>
GINT_FORCE_INLINE bool fits_u128(const uint64_t * data) noexcept
{
    if (L > 2 && data[L - 1] != 0)
        return false;
    uint64_t upper = 0;
    for (size_t i = 2; i + 1 < L; ++i)
        upper |= data[i];
    return !upper;
}

template <size_t L>
GINT_FORCE_INLINE void mul_single_limb_product(uint64_t * res, uint64_t lhs, uint64_t rhs) noexcept
{
    const unsigned __int128 product = static_cast<unsigned __int128>(lhs) * rhs;
    res[0] = static_cast<uint64_t>(product);
    if (L > 1)
        res[1] = static_cast<uint64_t>(product >> 64);
    for (size_t i = 2; i < L; ++i)
        res[i] = 0;
}

template <size_t L>
GINT_FORCE_INLINE void
mul_limbs_by_limb_result(uint64_t * res, const uint64_t * lhs, uint64_t rhs, uint64_t mask = 0, uint64_t carry = 0) noexcept
{
    using u128 = unsigned __int128;
    for (size_t i = 0; i < L; ++i)
    {
        const u128 cur = u128(lhs[i] ^ mask) * rhs + carry;
        res[i] = static_cast<uint64_t>(cur);
        carry = uint64_t(cur >> 64);
    }
}

template <size_t L, size_t N = L>
GINT_FORCE_INLINE void
mul_rows(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    using u128 = unsigned __int128;
    mul_limbs_by_limb_result<L>(res, rhs, lhs[0]);
    for (size_t i = 1; i < N; ++i)
    {
        u128 carry = 0;
        for (size_t j = 0; i + j < L; ++j)
        {
            const u128 product = u128(lhs[i]) * rhs[j] + res[i + j] + carry;
            res[i + j] = uint64_t(product);
            carry = product >> 64;
        }
    }
}

template <size_t L>
GINT_FORCE_INLINE void
mul_limbs_result(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    if (GINT_UNLIKELY(!lhs[L - 1] || !rhs[L - 1]))
    {
        const bool short_lhs = fits_u128<L>(lhs);
        const bool short_rhs = fits_u128<L>(rhs);
        if (short_lhs && short_rhs)
        {
            using u128 = unsigned __int128;
            if (!(lhs[1] | rhs[1]))
                return mul_single_limb_product<L>(res, lhs[0], rhs[0]);
            const u128 a = (u128(lhs[1]) << 64) | lhs[0];
            const u128 b = (u128(rhs[1]) << 64) | rhs[0];
            store_u128(res + 2, mulhi_u128(a, b, res));
            for (size_t i = 4; i < L; ++i)
                res[i] = 0;
            return;
        }
        if (short_rhs)
            return !rhs[1] ? mul_limbs_by_limb_result<L>(res, lhs, rhs[0]) : mul_rows<L, 2>(res, rhs, lhs);
        if (short_lhs)
            return !lhs[1] ? mul_limbs_by_limb_result<L>(res, rhs, lhs[0]) : mul_rows<L, 2>(res, lhs, rhs);
    }
    mul_rows<L>(res, lhs, rhs);
}

template <>
GINT_FORCE_INLINE void mul_limbs_result<1>(uint64_t * res, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    res[0] = lhs[0] * rhs[0];
}

template <>
GINT_FORCE_INLINE void
mul_limbs_result<4>(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    using u128 = unsigned __int128;
    if (GINT_DETAIL_X86_64_GCC && GINT_UNLIKELY(!((lhs[1] | rhs[1]) | (lhs[2] | rhs[2]) | (lhs[3] | rhs[3]))))
        return mul_single_limb_product<4>(res, lhs[0], rhs[0]);
    const u128 a = (u128(lhs[1]) << 64) | lhs[0];
    const u128 b = (u128(rhs[1]) << 64) | rhs[0];
    const u128 ah = (u128(lhs[3]) << 64) | lhs[2];
    const u128 bh = (u128(rhs[3]) << 64) | rhs[2];
    u128 upper = 0;
    if (!GINT_DETAIL_AARCH64_GCC || GINT_LIKELY(bh != 0))
    {
        if (GINT_UNLIKELY(GINT_DETAIL_AARCH64_GCC && !(lhs[1] | lhs[2] | lhs[3])))
            return mul_limbs_by_limb_result<4>(res, rhs, lhs[0]);
        upper = ah * b + a * bh;
    }
    else if (!ah)
    {
        if (!(lhs[1] | rhs[1]))
            return mul_single_limb_product<4>(res, lhs[0], rhs[0]);
    }
    else if (!rhs[1])
        return mul_limbs_by_limb_result<4>(res, lhs, rhs[0]);
    else
        upper = ah * b;
    store_u128(res + 2, mulhi_u128(a, b, res, upper));
}

} // namespace detail

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
