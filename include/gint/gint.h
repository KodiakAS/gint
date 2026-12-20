#pragma once

// Fixed-width integer arithmetic.
// Compiler requirements, version macros, and shared standard-library headers.

#if defined(_MSC_VER)
#    error "gint does not support MSVC or clang-cl; use GCC or Clang with the GNU ABI"
#elif !defined(__GNUC__) && !defined(__clang__)
#    error "gint requires GCC, Clang, or AppleClang"
#endif

#if defined(__GNUC__) && !defined(__clang__)
#    if __GNUC__ < 4
#        error "gint requires GCC 4.8.5 or later"
#    elif __GNUC__ == 4 && (__GNUC_MINOR__ < 8 || (__GNUC_MINOR__ == 8 && __GNUC_PATCHLEVEL__ < 5))
#        error "gint requires GCC 4.8.5 or later"
#    endif
#endif

#if __cplusplus < 201103L
#    error "gint requires C++11 or later"
#endif

#if !defined(__SIZEOF_INT128__)
#    error "gint requires compiler support for __int128"
#endif

#define GINT_VERSION_MAJOR 0
#define GINT_VERSION_MINOR 9
#define GINT_VERSION_PATCH 0
#define GINT_VERSION (GINT_VERSION_MAJOR * 10000 + GINT_VERSION_MINOR * 100 + GINT_VERSION_PATCH)

#include <array>
#include <cassert>
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <ios>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <type_traits>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#    include <x86intrin.h>
#endif

// Target and compiler feature detection.
#if defined(__aarch64__)
#    define GINT_ARCH_AARCH64 1
#else
#    define GINT_ARCH_AARCH64 0
#endif

#if defined(__x86_64__)
#    define GINT_ARCH_X86_64 1
#else
#    define GINT_ARCH_X86_64 0
#endif

#if defined(__clang__)
#    define GINT_DETAIL_CLANG_FRONTEND 1
#else
#    define GINT_DETAIL_CLANG_FRONTEND 0
#endif

#if __cplusplus >= 201402L
#    define GINT_CONSTEXPR14 constexpr
#else
#    define GINT_CONSTEXPR14
#endif

#ifdef __has_builtin
#    define GINT_DETAIL_HAS_BUILTIN(x) __has_builtin(x)
#else
#    define GINT_DETAIL_HAS_BUILTIN(x) 0
#endif

#if GINT_DETAIL_HAS_BUILTIN(__builtin_is_constant_evaluated)
#    define GINT_HAS_IS_CONSTANT_EVALUATED 1
#else
#    define GINT_HAS_IS_CONSTANT_EVALUATED 0
#endif

// User-configurable policies and normalized ABI inputs.
#ifndef GINT_ENABLE_AARCH64_LIMB_ASM
#    if GINT_ARCH_AARCH64
#        define GINT_ENABLE_AARCH64_LIMB_ASM 1
#    else
#        define GINT_ENABLE_AARCH64_LIMB_ASM 0
#    endif
#endif

// Compiler-tuned path policy:
// - GCC benefits from selected small-number/division/modulo fast paths.
// - Clang benefits from a narrower modulo fast path and otherwise prefers
//   several generic paths that optimize better under AppleClang on AArch64.
#ifndef GINT_GCC_TUNED_PATHS
#    if GINT_DETAIL_CLANG_FRONTEND
#        define GINT_GCC_TUNED_PATHS 0
#    else
#        define GINT_GCC_TUNED_PATHS 1
#    endif
#endif

#ifndef GINT_CLANG_TUNED_PATHS
#    if GINT_DETAIL_CLANG_FRONTEND
#        define GINT_CLANG_TUNED_PATHS 1
#    else
#        define GINT_CLANG_TUNED_PATHS 0
#    endif
#endif

#if GINT_GCC_TUNED_PATHS && GINT_CLANG_TUNED_PATHS
#    error "GINT_GCC_TUNED_PATHS and GINT_CLANG_TUNED_PATHS are mutually exclusive"
#endif

#if GINT_GCC_TUNED_PATHS
#    define GINT_DETAIL_GCC_TUNED_POLICY 1
#else
#    define GINT_DETAIL_GCC_TUNED_POLICY 0
#endif

#if GINT_CLANG_TUNED_PATHS
#    define GINT_DETAIL_CLANG_TUNED_POLICY 1
#else
#    define GINT_DETAIL_CLANG_TUNED_POLICY 0
#endif

#if GINT_ENABLE_AARCH64_LIMB_ASM
#    define GINT_DETAIL_AARCH64_ASM_POLICY 1
#else
#    define GINT_DETAIL_AARCH64_ASM_POLICY 0
#endif

#if defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#    define GINT_DETAIL_EXCEPTIONS_ENABLED 1
#    define GINT_THROW(exception) throw exception
#else
#    define GINT_DETAIL_EXCEPTIONS_ENABLED 0
#    define GINT_THROW(exception) ::std::abort()
#endif

#if defined(GINT_ENABLE_DIVZERO_CHECKS)
#    define GINT_DETAIL_DIVZERO_CHECKS 1
#    define GINT_ZERO_CHECK(cond, msg) \
        do \
        { \
            if (GINT_UNLIKELY(cond)) \
                GINT_THROW(std::domain_error(msg)); \
        } while (false)
#else
#    define GINT_DETAIL_DIVZERO_CHECKS 0
#    define GINT_ZERO_CHECK(cond, msg) \
        do \
        { \
        } while (false)
#endif
#define GINT_DIVZERO_CHECK(cond) GINT_ZERO_CHECK(cond, "division by zero")
#define GINT_MODZERO_CHECK(cond) GINT_ZERO_CHECK(cond, "modulo by zero")

// Platform policies and capability gates.
#define GINT_DETAIL_X86_64_GCC (GINT_ARCH_X86_64 && GINT_DETAIL_GCC_TUNED_POLICY)
#define GINT_DETAIL_X86_64_CLANG (GINT_ARCH_X86_64 && GINT_DETAIL_CLANG_TUNED_POLICY)
#define GINT_DETAIL_AARCH64_GCC (GINT_ARCH_AARCH64 && GINT_DETAIL_GCC_TUNED_POLICY)
#define GINT_DETAIL_AARCH64_CLANG (GINT_ARCH_AARCH64 && GINT_DETAIL_CLANG_TUNED_POLICY)

#define GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS \
    (GINT_DETAIL_AARCH64_CLANG && GINT_DETAIL_HAS_BUILTIN(__builtin_addcll) && GINT_DETAIL_HAS_BUILTIN(__builtin_subcll))

#if GINT_DETAIL_X86_64_GCC && !GINT_DETAIL_CLANG_FRONTEND && defined(__GCC_ASM_FLAG_OUTPUTS__)
#    define GINT_DETAIL_X86_64_FLAG_OUTPUTS 1
#else
#    define GINT_DETAIL_X86_64_FLAG_OUTPUTS 0
#endif

// GCC only exposes the x86_64 carry/borrow intrinsics used below starting in
// GCC 7. Older supported GCC releases use the scalar __int128 implementation.
#if !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ < 7
#    define GINT_DETAIL_X86_64_CARRY_INTRINSICS 0
#else
#    define GINT_DETAIL_X86_64_CARRY_INTRINSICS (GINT_DETAIL_X86_64_GCC || GINT_DETAIL_X86_64_CLANG)
#endif

// Compiler attributes and branch hints.
#define GINT_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define GINT_LIKELY(x) __builtin_expect(!!(x), 1)
#define GINT_FORCE_INLINE inline __attribute__((always_inline))

#define GINT_NOINLINE __attribute__((noinline))
#define GINT_HIDDEN_VISIBILITY __attribute__((visibility("hidden")))

#define GINT_RESTRICT __restrict

// Avoid expanding multi-limb division and decimal parsing in GCC/x86-64
// callers. Inlining elsewhere exposes fixed widths and constant divisors.
#if GINT_DETAIL_X86_64_GCC
#    define GINT_X86_GCC_OUTLINE inline GINT_NOINLINE
#else
#    define GINT_X86_GCC_OUTLINE GINT_FORCE_INLINE
#endif

// Encode every user-selectable code-generation/semantic policy in the ABI.
// The inline namespace is invisible at the source level (`gint::integer` keeps
// working), while differently configured translation units get distinct
// symbols instead of linker-order-dependent COMDAT selection.
#define GINT_DETAIL_CONFIG_NAMESPACE_I(divzero, gcc_tuned, clang_tuned, aarch64_asm, exceptions) \
    config_d##divzero##_g##gcc_tuned##_c##clang_tuned##_a##aarch64_asm##_e##exceptions
#define GINT_DETAIL_CONFIG_NAMESPACE_II(divzero, gcc_tuned, clang_tuned, aarch64_asm, exceptions) \
    GINT_DETAIL_CONFIG_NAMESPACE_I(divzero, gcc_tuned, clang_tuned, aarch64_asm, exceptions)
#define GINT_DETAIL_CONFIG_NAMESPACE \
    GINT_DETAIL_CONFIG_NAMESPACE_II( \
        GINT_DETAIL_DIVZERO_CHECKS, \
        GINT_DETAIL_GCC_TUNED_POLICY, \
        GINT_DETAIL_CLANG_TUNED_POLICY, \
        GINT_DETAIL_AARCH64_ASM_POLICY, \
        GINT_DETAIL_EXCEPTIONS_ENABLED)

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

// Integer storage, conversions, operators, and common helpers.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

//=== String and stream declarations =========================================
template <size_t Bits, typename Signed>
std::string to_string(const integer<Bits, Signed> & value);

namespace detail
{
template <size_t Bits, typename Signed>
struct division_ops;

template <size_t Bits, typename Signed>
char * write_base(char * end, const integer<Bits, Signed> & value, unsigned base, bool uppercase) noexcept;

struct uninitialized_storage
{
};
struct limb_pack
{
};

template <size_t Bits>
struct integer_storage
{
    using limb_type = uint64_t;
    alignas((GINT_ARCH_AARCH64 || Bits == 64) ? alignof(uint64_t) : 16) uint64_t words[Bits / 64];

    constexpr integer_storage() noexcept
        : words{}
    {
    }
    explicit integer_storage(uninitialized_storage) noexcept { }

    template <typename... Words>
    constexpr integer_storage(limb_pack, Words... values) noexcept
        : words{values...}
    {
    }

    template <typename T>
    constexpr explicit integer_storage(T value) noexcept
        : integer_storage(value, typename make_index_sequence<Bits / 64>::type())
    {
    }

    constexpr uint64_t limb(size_t index) const noexcept { return words[index]; }
    GINT_CONSTEXPR14 void set_limb(size_t index, uint64_t value) noexcept { words[index] = value; }

private:
    template <typename T, size_t... I>
    constexpr integer_storage(T value, index_sequence<I...>) noexcept
        : words{limb_from<T, I>(value)...}
    {
    }

    template <typename T, size_t I>
    static constexpr limb_type limb_from(T v) noexcept
    {
        // Conversion to unsigned __int128 extends the source modulo 2^128.
        // Higher limbs repeat the sign bit of the original scalar.
        return I < 2 ? static_cast<limb_type>(static_cast<unsigned __int128>(v) >> ((I % 2) * 64))
                     : -limb_type(detail::is_signed<T>::value && static_cast<__int128>(v) < 0);
    }
};

template <>
struct integer_storage<128>
{
    using u128 = unsigned __int128;
    u128 value_;

    constexpr integer_storage() noexcept
        : value_(0)
    {
    }
    constexpr explicit integer_storage(u128 value) noexcept
        : value_(value)
    {
    }
    constexpr integer_storage(limb_pack, uint64_t low, uint64_t high) noexcept
        : value_((u128(high) << 64) | low)
    {
    }

    constexpr uint64_t limb(size_t index) const noexcept { return uint64_t(value_ >> (index ? 64 : 0)); }
    GINT_CONSTEXPR14 void set_limb(size_t index, uint64_t value) noexcept
    {
        const unsigned shift = index ? 64 : 0;
        value_ = (value_ & ~(u128(UINT64_MAX) << shift)) | (u128(value) << shift);
    }
};

using native_storage = integer_storage<128>;

// GCC reports mixed floating-point word order explicitly. Clang's little-endian
// AArch64 and x86-64 targets use the same byte order for integers and floats.
#if defined(__FLOAT_WORD_ORDER__)
constexpr bool float_word_order_matches = __FLOAT_WORD_ORDER__ == __BYTE_ORDER__;
#elif GINT_ARCH_AARCH64 || GINT_ARCH_X86_64
constexpr bool float_word_order_matches = __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__;
#else
constexpr bool float_word_order_matches = false;
#endif

template <typename Float>
struct ieee_binary
{
    static constexpr bool binary32 = std::is_same<Float, float>::value;
    using word_type = typename std::conditional<binary32, uint32_t, uint64_t>::type;
    static constexpr int fraction_bits = binary32 ? 23 : 52;
    static constexpr int exponent_bias = binary32 ? 127 : 1023;
    static constexpr int special_exponent = 2 * exponent_bias + 1;
    static constexpr bool enabled = (binary32 || std::is_same<Float, double>::value) && float_word_order_matches
        && std::numeric_limits<Float>::is_iec559 && std::numeric_limits<Float>::radix == 2 && sizeof(Float) == sizeof(word_type)
        && std::numeric_limits<Float>::digits == fraction_bits + 1 && std::numeric_limits<Float>::min_exponent == 2 - exponent_bias
        && std::numeric_limits<Float>::max_exponent == exponent_bias + 1;

    static Float power_of_two(int exponent) noexcept
    {
        const word_type bits = word_type(exponent + exponent_bias) << fraction_bits;
        Float result;
        std::memcpy(&result, &bits, sizeof(bits));
        return result;
    }
    word_type bits;

    explicit ieee_binary(Float value) noexcept { std::memcpy(&bits, &value, sizeof(bits)); }

    bool negative() const noexcept { return bits >> (sizeof(bits) * 8 - 1); }
    bool is_zero() const noexcept { return (bits & (std::numeric_limits<word_type>::max() >> 1)) == 0; }
    word_type fraction() const noexcept { return bits & ((word_type(1) << fraction_bits) - 1); }
    int biased_exponent() const noexcept { return (bits >> fraction_bits) & special_exponent; }
    int significand_shift() const noexcept { return biased_exponent() - exponent_bias - fraction_bits; }
    word_type significand() const noexcept { return fraction() | (word_type(1) << fraction_bits); }

    unsigned __int128 truncated_magnitude(int shift) const noexcept
    {
        using u128 = unsigned __int128;
        if (shift < -fraction_bits || shift >= 128)
            return 0;
        return shift < 0 ? significand() >> -shift : u128(significand()) << shift;
    }
};

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
// These instructions read the current rounding mode even with constant inputs.
template <typename Float>
GINT_FORCE_INLINE Float round_i64_to_binary(int64_t value) noexcept
{
    Float result;
#    if GINT_ARCH_AARCH64
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("scvtf %s0, %x1" : "=w"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("scvtf %d0, %x1" : "=w"(result) : "r"(value) : "memory");
#    else
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("pxor %0, %0\n\tcvtsi2ss{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("pxor %0, %0\n\tcvtsi2sd{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
#    endif
    return result;
}

template <typename Float>
GINT_FORCE_INLINE Float scale_binary(Float value, Float factor) noexcept
{
#    if GINT_ARCH_AARCH64
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("fmul %s0, %s0, %s1" : "+w"(value) : "w"(factor) : "memory");
    else
        __asm__ __volatile__("fmul %d0, %d0, %d1" : "+w"(value) : "w"(factor) : "memory");
#    else
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("mulss {%1,%0|%0,%1}" : "+x"(value) : "x"(factor) : "memory");
    else
        __asm__ __volatile__("mulsd {%1,%0|%0,%1}" : "+x"(value) : "x"(factor) : "memory");
#    endif
    return value;
}
#endif
}

template <size_t Bits, typename Signed>
integer<Bits, Signed> from_string(const std::string & text, unsigned base = 0);

template <size_t Bits, typename Signed>
integer<Bits, Signed> from_string(const char * text, unsigned base = 0);

template <typename Int>
Int from_string(const std::string & text, unsigned base = 0);

template <typename Int>
Int from_string(const char * text, unsigned base = 0);

template <size_t Bits, typename Signed>
std::ostream & operator<<(std::ostream & out, const integer<Bits, Signed> & value);

//=== Core integer type ======================================================
template <size_t Bits, typename Signed>
class integer
{
public:
    static constexpr size_t bits = Bits;
    static constexpr size_t limbs = detail::storage_count<Bits>::value;
    using limb_type = uint64_t;
    using signed_limb_type = int64_t;
    using signed_tag = Signed;
    // Constrain Signed to be exactly 'signed' or 'unsigned' tag types.
    static_assert(std::is_same<Signed, signed>::value || std::is_same<Signed, unsigned>::value, "Signed must be 'signed' or 'unsigned'.");
    template <size_t, typename>
    friend class integer;
    friend class std::numeric_limits<integer<Bits, Signed>>;
    friend struct std::hash<integer<Bits, Signed>>;
#ifdef GINT_TEST_ACCESS
    friend struct detail::integer_test_access<Bits, Signed>;
#endif

private:
    template <size_t, typename>
    friend struct detail::division_ops;
    using Division = detail::division_ops<Bits, Signed>;
    using u128 = unsigned __int128;
    using s128 = __int128;
    static constexpr bool is_signed = std::is_same<Signed, signed>::value;
    using native128 = typename std::conditional<is_signed, s128, u128>::type;

    using storage_type = detail::integer_storage<Bits>;
    using native_storage = detail::native_storage;

    // Pass a 1024-bit input by reference to avoid copying it before a variable shift.
    using left_int_lhs = typename std::conditional<limbs <= 8, integer, const integer &>::type;
    using right_int_lhs = typename std::conditional<limbs <= (GINT_GCC_TUNED_PATHS ? 8 : 4), integer, const integer &>::type;
    using right_unsigned_lhs = typename std::conditional<limbs <= 4 && !(limbs == 2 && is_signed), integer, const integer &>::type;

    // The x86-64 wide scalar remainder path reads the existing limbs directly.
    using scalar_mod_dividend = typename std::conditional<GINT_ARCH_X86_64 && (limbs > 2), const integer &, integer>::type;

    using uninitialized_tag = detail::uninitialized_storage;
    template <size_t B = Bits, typename std::enable_if<B != 128, int>::type = 0>
    explicit integer(uninitialized_tag tag) noexcept
        : storage_(tag)
    {
    }
    constexpr explicit integer(const storage_type & storage) noexcept
        : storage_(storage)
    {
    }

    template <bool Subtract, size_t B>
    GINT_FORCE_INLINE
    integer(std::integral_constant<bool, Subtract>, const detail::integer_storage<B> & lhs, limb_type rhs, limb_type extend) noexcept
        : storage_(uninitialized_tag{})
    {
        detail::scalar_add_sub_runtime<B / 64, Subtract>(storage_.words, lhs.words, rhs, extend);
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    scalar_add_sub(const detail::integer_storage<B> & lhs, limb_type rhs, limb_type extend = 0) noexcept
    {
        if (B == 64)
            return integer(Subtract ? lhs.words[0] - rhs : lhs.words[0] + rhs);
        if (!detail::use_constexpr_limb_path(lhs.words[0]))
            return integer(std::integral_constant<bool, Subtract>{}, lhs, rhs, extend);
        integer<B, Signed> result;
        if (extend)
            detail::scalar_add_sub_loop<B / 64, !Subtract>(result.storage_.words, lhs.words, -rhs);
        else
            detail::scalar_add_sub_loop<B / 64, Subtract>(result.storage_.words, lhs.words, rhs);
        return result;
    }

    template <bool Subtract>
    static constexpr integer scalar_add_sub(const native_storage & lhs, limb_type rhs, limb_type = 0) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs : lhs.value_ + rhs);
    }

    template <bool Subtract>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & assign_limb(limb_type rhs) noexcept
    {
        auto & words = storage_.words;
        // Delay the branch until carry or borrow escapes the low 128 bits.
        const u128 low = (u128(words[1]) << 64) | words[0];
        const u128 updated = Subtract ? low - rhs : low + rhs;
        detail::store_u128(words, updated);
        if (GINT_UNLIKELY(Subtract ? low < rhs : updated < rhs))
        {
            for (size_t i = 2; i < limbs; ++i)
            {
                if (Subtract ? words[i]-- != 0 : ++words[i] != 0)
                    break;
            }
        }
        return *this;
    }

    template <typename T>
    struct is_limb_scalar
        : std::integral_constant<bool, detail::is_integral<T>::value && !std::is_same<T, bool>::value && sizeof(T) <= sizeof(limb_type)>
    {
    };

    template <size_t I, size_t OtherBits, typename OtherSigned>
    static constexpr limb_type limb_from_integer(const integer<OtherBits, OtherSigned> & other) noexcept
    {
        return I < other.limbs                                                ? other.storage_.limb(I)
            : other.is_signed && (other.storage_.limb(other.limbs - 1) >> 63) ? ~limb_type(0)
                                                                              : limb_type(0);
    }

public:
    // Constructors
    constexpr integer() noexcept = default;
    constexpr integer(const integer &) noexcept = default;
    constexpr integer(integer &&) noexcept = default;

    template <typename OtherSigned>
    constexpr explicit integer(const integer<Bits, OtherSigned> & other) noexcept
        : storage_(other.storage_)
    {
    }

    template <size_t OtherBits, typename OtherSigned, typename std::enable_if<OtherBits != Bits, int>::type = 0>
    constexpr explicit integer(const integer<OtherBits, OtherSigned> & other) noexcept
        : integer(other, typename detail::make_index_sequence<limbs>::type())
    {
    }

    // Assignment operators
    GINT_CONSTEXPR14 integer & operator=(const integer &) noexcept = default;
    GINT_CONSTEXPR14 integer & operator=(integer &&) noexcept = default;

    template <
        size_t OtherBits,
        typename OtherSigned,
        typename std::enable_if<!(OtherBits == Bits && std::is_same<OtherSigned, Signed>::value), int>::type = 0>
    GINT_CONSTEXPR14 integer & operator=(const integer<OtherBits, OtherSigned> & other) noexcept
    {
        return *this = integer(other);
    }

    template <typename T, detail::enable_integral<T> = 0>
    constexpr integer(T value) noexcept
        : storage_(value)
    {
    }

    template <typename T, detail::enable_float<T> = 0>
    integer(T v) noexcept
    {
        assign_float(v);
    }

    explicit integer(const std::string & text)
        : integer(from_string<Bits, Signed>(text))
    {
    }

    explicit integer(const char * text)
        : integer(from_string<Bits, Signed>(text))
    {
    }

private:
    template <size_t OtherBits, typename OtherSigned, size_t... I>
    constexpr integer(const integer<OtherBits, OtherSigned> & other, detail::index_sequence<I...>) noexcept
        : storage_(detail::limb_pack{}, limb_from_integer<I>(other)...)
    {
    }

    template <bool Min, size_t... I>
    static constexpr integer numeric_limit(detail::index_sequence<I...>) noexcept
    {
        return integer(storage_type(
            detail::limb_pack{},
            ((Min ? limb_type(0) : ~limb_type(0)) ^ (is_signed && I + 1 == limbs ? limb_type(1) << 63 : limb_type(0)))...));
    }

    static constexpr integer numeric_min() noexcept { return numeric_limit<true>(typename detail::make_index_sequence<limbs>::type()); }

    static constexpr integer numeric_max() noexcept { return numeric_limit<false>(typename detail::make_index_sequence<limbs>::type()); }

    template <typename T>
    static constexpr T integral_cast(const native_storage & storage) noexcept
    {
        return static_cast<T>(storage.value_);
    }

    template <typename T, size_t B>
    static GINT_CONSTEXPR14 T integral_cast(const detail::integer_storage<B> & storage) noexcept
    {
        const limb_type low = storage.limb(0);
        if (sizeof(T) <= sizeof(low))
            return static_cast<T>(low);
        // Only native 128-bit targets need more than the low limb.
        if (B == 64)
            return is_signed ? static_cast<T>(signed_limb_type(low)) : static_cast<T>(low);
        return static_cast<T>((u128(storage.limb(1)) << 64) | low);
    }

public:
    // Assignment operators
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 integer & operator=(T v) noexcept
    {
        return *this = integer(v);
    }

    template <typename T, detail::enable_float<T> = 0>
    integer & operator=(T v) noexcept
    {
        assign_float(v);
        return *this;
    }

    integer & operator=(const std::string & text) { return *this = from_string<Bits, Signed>(text); }

    integer & operator=(const char * text) { return *this = from_string<Bits, Signed>(text); }

    // Conversion operators
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 explicit operator T() const noexcept
    {
        return integral_cast<T>(storage_);
    }

    explicit operator long double() const noexcept { return to_binary_float<long double>(); }

    GINT_FORCE_INLINE explicit operator double() const noexcept { return to_binary_float<double>(); }

    explicit operator float() const noexcept { return to_binary_float<float>(); }

    GINT_CONSTEXPR14 explicit operator bool() const noexcept { return !is_zero(); }

    // Arithmetic assignment operators
    // Keep the scalar overloads as hidden friends so that taking the
    // address of the member operator remains unambiguous.
    template <typename T, typename std::enable_if<(Bits >= 256) && is_limb_scalar<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator+=(integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && Bits == 1024)
            return lhs.assign_limb<false>(rhs);
        return lhs = lhs + rhs;
    }

    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator+=(const integer & rhs) noexcept
    {
        if (Bits >= 512 && __builtin_constant_p(&rhs == this) && &rhs == this)
            return *this <<= 1;
        add_sub_assign<false>(storage_, rhs.storage_);
        return *this;
    }

    template <typename T, typename std::enable_if<(Bits >= 256) && is_limb_scalar<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator-=(integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && Bits == 1024)
            return lhs.assign_limb<true>(rhs);
        return lhs = lhs - rhs;
    }

    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator-=(const integer & rhs) noexcept
    {
        if (Bits >= 512 && __builtin_constant_p(&rhs == this) && &rhs == this)
            return *this = integer();
        add_sub_assign<true>(storage_, rhs.storage_);
        return *this;
    }

    GINT_FORCE_INLINE integer & operator*=(const integer & rhs) noexcept { return *this = *this * rhs; }

    template <typename T, typename std::enable_if<is_limb_scalar<T>::value, int>::type = 0>
    GINT_FORCE_INLINE integer & operator*=(T rhs) noexcept
    {
        multiply_limb_scalar(storage_, rhs);
        return *this;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(const integer & rhs) { return *this = *this / rhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(T rhs)
    {
        return *this = *this / rhs;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(const integer & rhs) { return *this = *this % rhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(T rhs)
    {
        return *this = *this % rhs;
    }

    // Bitwise assignment operators
    GINT_CONSTEXPR14 integer & operator&=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_and>(rhs); }

    GINT_CONSTEXPR14 integer & operator|=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_or>(rhs); }

    GINT_CONSTEXPR14 integer & operator^=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_xor>(rhs); }

    // Shift operators
    // Notes:
    // - Non-positive shift amounts are a no-op by design (avoids UB).
    // - Right shift is arithmetic for signed integers (sign-propagating),
    //   and logical (zero-fill) for unsigned.
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator<<=(T n) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ < 9
        // GCC 8 can reload adjacent scalar stores as a single vector.
        // Keep the source intact until all shifted words are ready.
        if (Bits >= 512)
            return *this = shift_integral_value<false>(*this, n);
#endif
        shift_to<false>(storage_, storage_, n);
        return *this;
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator>>=(T n) noexcept
    {
        shift_to<true>(storage_, storage_, n);
        return *this;
    }

private:
    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_to(native_storage & dst, const native_storage & src, T n) noexcept
    {
        dst.value_ = shift_native<Right>(src.value_, n);
    }

    template <size_t B>
    static constexpr limb_type shift_source(const detail::integer_storage<B> & src, size_t i, limb_type fill) noexcept
    {
        return i < limbs ? src.words[i] : fill;
    }

    template <bool Right, size_t B, size_t... I>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE detail::integer_storage<B>
    shift_expanded(const detail::integer_storage<B> & src, unsigned n, limb_type fill, detail::index_sequence<I...>) noexcept
    {
        const size_t offset = n / 64;
        const unsigned bits = n % 64;
        // Unsigned subtraction maps words below the low end outside the array.
        return {
            detail::limb_pack{},
            (Right ? shift_right_pair_wide(shift_source(src, I + offset, fill), shift_source(src, I + offset + 1, fill), bits)
                   : shift_left_pair(shift_source(src, I - offset, 0), shift_source(src, I - offset - 1, 0), bits))...};
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_to(detail::integer_storage<B> & dst, const detail::integer_storage<B> & src, T n) noexcept
    {
        const limb_type fill = Right ? right_shift_fill(src) : 0;
        if (GINT_UNLIKELY(shift_amount_reaches_width(n)))
        {
            if (detail::is_signed<T>::value && s128(n) < 0)
                dst = src;
            else
                fill_storage(dst, fill);
            return;
        }
        // GCC 4.8 otherwise keeps a range check in each iteration of a wide variable shift.
        constexpr bool expand_variable = GINT_DETAIL_X86_64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ < 5;
        if (B >= 512 && (expand_variable || (__builtin_constant_p(n) && n % 64 == 0)))
        {
            dst = shift_expanded<Right>(src, static_cast<unsigned>(n), fill, typename detail::make_index_sequence<limbs>::type{});
            return;
        }
        shift_array<Right>(dst, src, static_cast<unsigned>(n), fill);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 void
    shift_array(detail::integer_storage<64> & storage, const detail::integer_storage<64> & src, unsigned n, limb_type) noexcept
    {
        if (!Right)
            storage.words[0] = src.words[0] << n;
        else if (is_signed)
            storage.words[0] = limb_type(signed_limb_type(src.words[0]) >> n);
        else
            storage.words[0] = src.words[0] >> n;
    }

    template <bool Right, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_array(detail::integer_storage<B> & storage, const detail::integer_storage<B> & src, unsigned n, limb_type fill) noexcept
    {
        const size_t offset = n / 64;
        const unsigned s = n % 64;
        const size_t count = limbs - offset;
        // Reuse the next source word on long right shifts. For other
        // 1024-bit shifts, bound the Clang loop to avoid 16 range tests.
        constexpr bool carry_word = GINT_DETAIL_AARCH64_CLANG && Right && limbs > 8;
        const size_t end = GINT_DETAIL_CLANG_TUNED_POLICY && limbs > 8 && !carry_word ? count : limbs;
        limb_type previous = carry_word ? src.words[offset] : 0;
        for (size_t i = 0; i < end; ++i)
        {
            const size_t j = Right ? i : limbs - 1 - i;
            if (i < count)
            {
                const size_t pos = Right ? offset + i : count - 1 - i;
                const limb_type cur = carry_word ? previous : src.words[pos];
                const limb_type next = i + 1 < count ? src.words[Right ? pos + 1 : pos - 1] : fill;
                if (GINT_DETAIL_X86_64_CLANG)
                {
                    const u128 pair = Right ? (u128(next) << 64) | cur : (u128(cur) << 64) | next;
                    storage.words[j] = Right ? limb_type(pair >> s) : limb_type((pair << s) >> 64);
                }
                else
                    storage.words[j] = Right ? shift_right_pair_wide(cur, next, s) : shift_left_pair(cur, next, s);
                previous = next;
            }
            else
                storage.words[j] = fill;
        }
        for (size_t i = end; i < limbs; ++i)
            storage.words[Right ? i : limbs - 1 - i] = fill;
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_array(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_256_right(storage, src, n, fill);
        else
            shift_256_left(storage, src, n);
    }

    static constexpr limb_type shift_right_pair_wide(limb_type lo, limb_type hi, unsigned n) noexcept
    {
        return (lo >> n) | ((hi << 1) << (63 - n));
    }

    static constexpr limb_type shift_left_pair(limb_type hi, limb_type lo, unsigned n) noexcept
    {
        // Split the carry shift so n == 0 never shifts a 64-bit word by 64.
        return (hi << n) | ((lo >> 1) >> (63 - n));
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_left(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n) noexcept
    {
        const limb_type a = src.words[0], b = src.words[1], c = src.words[2], d = src.words[3];
        const unsigned s = n % 64;
        const limb_type lo = a << s;
        switch (n / 64)
        {
            case 0:
                storage = {detail::limb_pack{}, lo, shift_left_pair(b, a, s), shift_left_pair(c, b, s), shift_left_pair(d, c, s)};
                break;
            case 1:
                storage = {detail::limb_pack{}, 0u, lo, shift_left_pair(b, a, s), shift_left_pair(c, b, s)};
                break;
            case 2:
                storage = {detail::limb_pack{}, 0u, 0u, lo, shift_left_pair(b, a, s)};
                break;
            default:
                storage = {detail::limb_pack{}, 0u, 0u, 0u, lo};
                break;
        }
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_right(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n, limb_type fill) noexcept
    {
        const limb_type a = src.words[0], b = src.words[1], c = src.words[2], d = src.words[3];
        const unsigned s = n % 64;
        const limb_type top = shift_right_pair_wide(d, fill, s);
        switch (n / 64)
        {
            case 0:
                storage
                    = {detail::limb_pack{},
                       shift_right_pair_wide(a, b, s),
                       shift_right_pair_wide(b, c, s),
                       shift_right_pair_wide(c, d, s),
                       top};
                break;
            case 1:
                storage = {detail::limb_pack{}, shift_right_pair_wide(b, c, s), shift_right_pair_wide(c, d, s), top, fill};
                break;
            case 2:
                storage = {detail::limb_pack{}, shift_right_pair_wide(c, d, s), top, fill, fill};
                break;
            default:
                storage = {detail::limb_pack{}, top, fill, fill, fill};
                break;
        }
    }

    template <typename T>
    static constexpr bool shift_amount_reaches_width(T n) noexcept
    {
        using distance_type = typename std::conditional<(sizeof(T) > sizeof(size_t)), unsigned __int128, size_t>::type;
        return static_cast<distance_type>(n) >= Bits;
    }

    template <detail::bitwise_op Op, typename Word>
    static constexpr Word bitwise(Word lhs, Word rhs) noexcept
    {
        return Op == detail::bitwise_op::bit_not ? ~lhs
            : Op == detail::bitwise_op::bit_and  ? lhs & rhs
            : Op == detail::bitwise_op::bit_or   ? lhs | rhs
                                                 : lhs ^ rhs;
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 bitwise_native(u128 lhs, u128 rhs) noexcept
    {
#if (!GINT_ARCH_AARCH64 || defined(__ARM_NEON)) && (!GINT_ARCH_X86_64 || defined(__SSE2__))
        if (!detail::use_constexpr_limb_path(static_cast<uint64_t>(lhs)))
        {
            using lanes = limb_type __attribute__((vector_size(16)));
            // Give GCC the two source words separately. A vector cast of a
            // sign-extended scalar can cause a store followed by a partial reload.
            return u128(bitwise<Op>(lanes(lhs), lanes{uint64_t(rhs), uint64_t(rhs >> 64)}));
        }
#endif
        return bitwise<Op>(lhs, rhs);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    bitwise_to(native_storage & dst, const native_storage & lhs, const native_storage & rhs) noexcept
    {
        dst.value_ = bitwise_native<Op>(lhs.value_, rhs.value_);
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    bitwise_to(detail::integer_storage<B> & dst, const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
            dst.words[i] = bitwise<Op>(lhs.words[i], rhs.words[i]);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer bitwise_value(const storage_type & lhs, const storage_type & rhs) noexcept
    {
        integer result;
        bitwise_to<Op>(result.storage_, lhs, rhs);
        return result;
    }

    template <detail::bitwise_op Op>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & bitwise_assign(const integer & rhs) noexcept
    {
        // A separate result helps GCC vectorize long OR and XOR chains.
        if (limbs > 4 && Op != detail::bitwise_op::bit_and)
            return *this = bitwise_value<Op>(storage_, rhs.storage_);
        bitwise_to<Op>(storage_, storage_, rhs.storage_);
        return *this;
    }

    template <size_t B>
    static constexpr limb_type right_shift_fill(const detail::integer_storage<B> & storage) noexcept
    {
        return is_signed && (storage.limb(B / 64 - 1) >> 63) ? ~limb_type(0) : limb_type(0);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 void fill_storage(detail::integer_storage<B> & storage, limb_type fill) noexcept
    {
        for (auto & word : storage.words)
            word = fill;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 shift_native(u128 value, T n) noexcept
    {
        const T count = detail::is_signed<T>::value && s128(n) < 0 ? T(0) : n;
        if (GINT_UNLIKELY(shift_amount_reaches_width(count)))
            return Right && is_signed ? u128(s128(value) >> 127) : 0;
        return !Right ? value << count : is_signed ? u128(s128(value) >> count) : value >> count;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_integral_value(const integer & lhs, T n) noexcept
    {
        // Let Clang construct 1024-bit results in place. A separate
        // storage object avoids an extra copy on GCC variable shifts.
        if (GINT_DETAIL_CLANG_TUNED_POLICY && limbs > 8)
        {
            integer value;
            shift_to<Right>(value.storage_, lhs.storage_, n);
            return value;
        }
        // For constant counts on AArch64 GCC, starting from the input
        // helps it fold batched whole-word shifts into limb selections.
        storage_type result = GINT_DETAIL_AARCH64_GCC && __builtin_constant_p(n) ? lhs.storage_ : storage_type();
        shift_to<Right>(result, lhs.storage_, n);
        return integer(result);
    }

public:
    // Increment and decrement
    GINT_CONSTEXPR14 integer & operator++() noexcept
    {
        if (GINT_ARCH_AARCH64 && Bits == 1024)
            return *this += limb_type(1);
        return *this = *this + limb_type(1);
    }

    GINT_CONSTEXPR14 integer operator++(int) noexcept
    {
        integer old = *this;
        ++*this;
        return old;
    }

    GINT_CONSTEXPR14 integer & operator--() noexcept
    {
        if (GINT_ARCH_AARCH64 && Bits == 1024)
            return *this -= limb_type(1);
        return *this = *this - limb_type(1);
    }

    GINT_CONSTEXPR14 integer operator--(int) noexcept
    {
        integer old = *this;
        --*this;
        return old;
    }

    // Friend operators
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<false>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<false>(lhs.storage_, rhs);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(limb_type lhs, const integer & rhs) noexcept { return rhs + lhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator+(const integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return lhs + limb_type(rhs);
        if (is_limb_scalar<T>::value && Bits >= 256 && GINT_DETAIL_GCC_TUNED_POLICY)
            return scalar_add_sub<false>(lhs.storage_, limb_type(rhs), -limb_type(signed_limb_type(rhs) < 0));
        return lhs + integer(rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator+(T lhs, const integer & rhs) noexcept
    {
        return rhs + lhs;
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<true>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<true>(lhs.storage_, rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator-(const integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return lhs - limb_type(rhs);
        if (is_limb_scalar<T>::value && Bits >= 256 && GINT_DETAIL_GCC_TUNED_POLICY)
            return scalar_add_sub<true>(lhs.storage_, limb_type(rhs), -limb_type(signed_limb_type(rhs) < 0));
        return lhs - integer(rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator-(T lhs, const integer & rhs) noexcept
    {
        return subtract_from(lhs, rhs, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_and>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, T rhs) noexcept
    {
        return and_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator&(T lhs, const integer & rhs) noexcept
    {
        return rhs & lhs;
    }

    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_or>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, T rhs) noexcept
    {
        return lhs | integer(rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator|(T lhs, const integer & rhs) noexcept
    {
        return rhs | lhs;
    }

    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_xor>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, T rhs) noexcept
    {
        return lhs ^ integer(rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator^(T lhs, const integer & rhs) noexcept
    {
        return rhs ^ lhs;
    }


    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(left_int_lhs lhs, int n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(right_int_lhs lhs, int n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(right_unsigned_lhs lhs, unsigned n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 4 && !std::is_same<size_t, unsigned>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(const integer & lhs, size_t n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    // Multiplication is left non-constexpr due to helper internals
    friend GINT_FORCE_INLINE integer operator*(const integer & lhs, const integer & rhs) noexcept
    {
        return multiply_value(lhs.storage_, rhs.storage_);
    }

    friend integer operator*(integer lhs, limb_type rhs) noexcept
    {
        lhs *= rhs;
        return lhs;
    }

    friend integer operator*(limb_type lhs, integer rhs) noexcept { return rhs * lhs; }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_FORCE_INLINE integer operator*(integer lhs, T rhs) noexcept
    {
        if (!is_limb_scalar<T>::value)
            return lhs * integer(rhs);
        lhs *= rhs;
        return lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend integer operator*(integer lhs, T rhs) noexcept
    {
        lhs *= integer(rhs);
        return lhs;
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, const integer & rhs)
    {
        return Division::template div_or_mod<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, limb_type rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, signed_limb_type rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(integer lhs, const integer & rhs)
    {
        return Division::template div_or_mod<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(limb_type lhs, integer rhs) { return scalar_lhs<false>(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, limb_type rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, signed_limb_type rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(limb_type lhs, integer rhs) { return scalar_lhs<true>(lhs, rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, T rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(T lhs, integer rhs)
    {
        return scalar_lhs<false>(lhs, rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<false>(rhs))
            return integer(); // finite / ±inf -> 0
        integer div(rhs);
        GINT_DIVZERO_CHECK(div.is_zero());
        return lhs / div;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<false>(lhs))
            GINT_THROW(std::domain_error("infinite dividend"));
        GINT_DIVZERO_CHECK(rhs.is_zero());
        return integer(lhs) / rhs;
    } // LCOV_EXCL_LINE

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, T rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(T lhs, integer rhs)
    {
        return scalar_lhs<true>(lhs, rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<true>(rhs))
            return lhs; // finite % ±inf -> lhs
        integer div(rhs);
        GINT_MODZERO_CHECK(div.is_zero());
        return lhs % div;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<true>(lhs))
            GINT_THROW(std::domain_error("infinite dividend in modulo"));
        return integer(lhs) % rhs;
    } // LCOV_EXCL_LINE

    // Keep GCC from emitting a call for each wide comparison.
#if !GINT_DETAIL_CLANG_FRONTEND
    GINT_FORCE_INLINE
#endif
    friend constexpr bool operator==(const integer & lhs, const integer & rhs) noexcept
    {
        return equal_storage(lhs.storage_, rhs.storage_);
    }

    friend constexpr bool operator!=(const integer & lhs, const integer & rhs) noexcept { return !(lhs == rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend constexpr bool operator==(const integer & lhs, T rhs) noexcept
    {
        return equal_scalar(lhs.storage_, rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator==(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::equal;
    }

    GINT_CONSTEXPR14 friend bool operator<(const integer & lhs, const integer & rhs) noexcept
    {
        return less_storage(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend bool operator>(const integer & lhs, const integer & rhs) noexcept { return rhs < lhs; }

    GINT_CONSTEXPR14 friend bool operator<=(const integer & lhs, const integer & rhs) noexcept { return !(rhs < lhs); }

    GINT_CONSTEXPR14 friend bool operator>=(const integer & lhs, const integer & rhs) noexcept { return !(lhs < rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<(const integer & lhs, T rhs) noexcept
    {
        return less_scalar<false>(lhs, lhs.storage_, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<(T lhs, const integer & rhs) noexcept
    {
        return less_scalar<true>(rhs, rhs.storage_, lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>(const integer & lhs, T rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<=(const integer & lhs, T rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_FORCE_INLINE bool operator<(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::less;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<(T lhs, const integer & rhs) noexcept
    {
        return rhs > lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::greater;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::less || order == float_order::equal;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return rhs >= lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::greater || order == float_order::equal;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return rhs <= lhs;
    }

    GINT_CONSTEXPR14 friend integer operator~(integer v) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_not>(v.storage_, v.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & v) noexcept { return negate(v.storage_); }

    GINT_CONSTEXPR14 friend integer operator+(const integer & v) noexcept { return v; }

    template <size_t OtherBits, typename OtherSigned>
    friend divmod_result<integer<OtherBits, OtherSigned>>
    divmod(const integer<OtherBits, OtherSigned> &, const integer<OtherBits, OtherSigned> &);

    friend char * detail::write_base<>(char * end, const integer & v, unsigned base, bool uppercase) noexcept;
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> from_string(const std::string & text, unsigned base);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_string_range(const char * begin, const char * end, unsigned base);
    template <unsigned BitsPerDigit, size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_power_of_two_range(const char * begin, const char * end, bool negative);

private:
    template <typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(native_storage & storage, T rhs) noexcept
    {
        storage.value_ *= static_cast<u128>(rhs);
    }

    template <size_t B, typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, T rhs) noexcept
    {
        if (limbs == 1)
        {
            storage.words[0] *= limb_type(rhs);
            return;
        }
        const bool negative = std::is_signed<T>::value && int64_t(rhs) < 0;
        const limb_type mask = negative ? ~limb_type(0) : 0;
        const limb_type magnitude = negative ? -limb_type(rhs) : limb_type(rhs);
        // For a negative factor, (-x)*m == (~x)*m + m modulo 2^Bits.
        const limb_type carry = mask & magnitude;
        if (std::is_signed<T>::value && limbs > 4)
        {
            const u128 product = u128(storage.words[0] ^ mask) * magnitude + carry;
            const limb_type next = limb_type(product >> 64);
            // Check both ends of the extension first. This leaves an even
            // number of words for the reduction, starting at word two.
            if (storage.words[1] == 0 && storage.words[limbs - 1] == 0 && detail::fits_u128<limbs - 1>(storage.words))
            {
                // The product fits in a signed double word. For -m the
                // complement above contributed one extra 2^64 * m.
                const limb_type high = next - carry;
                storage.words[0] = limb_type(product);
                storage.words[1] = high;
                if (high >> 63)
                    for (size_t i = 2; i < limbs; ++i)
                        storage.words[i] = ~limb_type(0);
                return;
            }
            if (limbs > 8)
            {
                storage.words[0] = limb_type(product);
                return detail::mul_limbs_by_limb_result<limbs - 1>(storage.words + 1, storage.words + 1, magnitude, mask, next);
            }
        }
        // On AArch64 Clang, keep the sign mask out of the carry chain
        // for long in-place products with a nonnegative multiplier.
        if (GINT_DETAIL_AARCH64_CLANG && limbs > 4 && !negative)
            return detail::mul_limbs_by_limb_result<limbs>(storage.words, storage.words, limb_type(rhs));
        detail::mul_limbs_by_limb_result<limbs>(storage.words, storage.words, magnitude, mask, carry);
    }

    static GINT_FORCE_INLINE void mul_add_limb(native_storage & storage, limb_type multiplier, limb_type addend, size_t &) noexcept
    {
        storage.value_ = storage.value_ * multiplier + addend;
    }

    template <size_t B>
    static GINT_FORCE_INLINE void
    mul_add_limb(detail::integer_storage<B> & storage, limb_type multiplier, limb_type addend, size_t & used) noexcept
    {
        // Limbs at and above used are zero. At full width, discard carry.
        u128 carry = addend;
        for (size_t i = 0; i < used; ++i)
        {
            const u128 product = u128(storage.words[i]) * multiplier + carry;
            storage.words[i] = static_cast<limb_type>(product);
            carry = product >> 64;
        }
        if (carry && used < limbs)
            storage.words[used++] = static_cast<limb_type>(carry);
    }

    static integer parse_decimal_range(const char * begin, const char * end, bool negative);
    static integer parse_multiply_add_range(const char * begin, const char * end, unsigned base, bool negative);

    template <typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return integer(lhs.value_ & static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer & lhs, const detail::integer_storage<B> &, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return integer(lhs.storage_.words[0] & limb_type(rhs));
        return lhs & integer(rhs);
    }

    template <typename T>
    static GINT_CONSTEXPR14 integer subtract_from(T lhs, const integer &, const native_storage & rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
        {
            const limb_type low = static_cast<limb_type>(lhs);
            return integer(native_storage(detail::limb_pack{}, low - rhs.limb(0), limb_type(0) - rhs.limb(1) - (low < rhs.limb(0))));
        }
        return integer(integer(lhs).storage_.value_ - rhs.value_);
    }

    template <typename T, size_t B>
    static GINT_CONSTEXPR14 integer subtract_from(T lhs, const integer & rhs, const detail::integer_storage<B> &) noexcept
    {
        return integer(lhs) - rhs;
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    add_sub_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        detail::add_sub_limbs<limbs, Subtract>(lhs.words, lhs.words, rhs.words);
    }

    template <bool Subtract>
    static GINT_CONSTEXPR14 void add_sub_assign(native_storage & lhs, const native_storage & rhs) noexcept
    {
        lhs.value_ = Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_;
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    add_sub_copy(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result;
        detail::add_sub_limbs<limbs, Subtract>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Subtract>
    static constexpr integer add_sub_copy(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_);
    }

    static GINT_FORCE_INLINE integer multiply_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(lhs.value_ * rhs.value_);
    }

    template <size_t B>
    static GINT_FORCE_INLINE integer multiply_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result(uninitialized_tag{});
        detail::mul_limbs_result<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 integer negate(const detail::integer_storage<B> & storage) noexcept
    {
        integer<B, Signed> result(storage);
        negate_in_place(result.storage_);
        return result;
    }

    static constexpr integer negate(const native_storage & storage) noexcept { return integer(-storage.value_); }

#if GINT_DETAIL_AARCH64_GCC && GINT_ENABLE_AARCH64_LIMB_ASM && !GINT_DETAIL_CLANG_FRONTEND
    static GINT_FORCE_INLINE bool equal_native(native_storage lhs, native_storage rhs) noexcept
    {
        // A register pair lets GCC load both words of each operand together.
        __asm__("" : "+r"(lhs.value_), "+r"(rhs.value_));
        return unsigned(lhs.limb(0) == rhs.limb(0)) & unsigned(lhs.limb(1) == rhs.limb(1));
    }
#endif

    static constexpr GINT_FORCE_INLINE bool equal_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if defined(__clang__) && GINT_CLANG_TUNED_PATHS && GINT_DETAIL_HAS_BUILTIN(__builtin_bit_cast) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        // Expose two scalar loads to Clang while keeping the native 128-bit layout.
        using Words = limb_type[2];
        return ((lhs.limb(0) ^ __builtin_bit_cast(Words, rhs.value_)[0]) | (lhs.limb(1) ^ __builtin_bit_cast(Words, rhs.value_)[1])) == 0;
#elif GINT_DETAIL_AARCH64_GCC && GINT_ENABLE_AARCH64_LIMB_ASM && !GINT_DETAIL_CLANG_FRONTEND
        return (__builtin_constant_p(lhs.value_) | __builtin_constant_p(rhs.value_)) ? lhs.value_ == rhs.value_ : equal_native(lhs, rhs);
#else
        // Let AArch64 use CCMP without branching on the low word.
        return GINT_ARCH_AARCH64 ? unsigned(lhs.limb(0) == rhs.limb(0)) & unsigned(lhs.limb(1) == rhs.limb(1)) : lhs.value_ == rhs.value_;
#endif
    }

#if (GINT_ARCH_X86_64 && defined(__SSE2__)) || (GINT_ARCH_AARCH64 && defined(__ARM_NEON))
    template <size_t B>
    static GINT_FORCE_INLINE bool equal_groups(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        constexpr size_t n = B / 64;
        if (B >= 512 && lhs.words[n - 1] != rhs.words[n - 1])
            return false;
#    if GINT_ARCH_X86_64
        // Include both ends to keep all vector loads aligned.
        constexpr size_t pairs = (n + 1) / 2;
        __m128i a[pairs], b[pairs];
        __builtin_memcpy(a, __builtin_assume_aligned(lhs.words, 16), sizeof(lhs.words));
        __builtin_memcpy(b, __builtin_assume_aligned(rhs.words, 16), sizeof(rhs.words));
        __m128i matches = _mm_cmpeq_epi32(a[0], b[0]);
        for (size_t i = 1; i < pairs; ++i)
            matches = _mm_and_si128(matches, _mm_cmpeq_epi32(a[i], b[i]));
        return _mm_movemask_epi8(matches) == 0xffff;
#    else
        using lanes = limb_type __attribute__((vector_size(16)));
        lanes diff = {};
        for (size_t i = B >= 512 ? 1 : 0; i + 1 < n; i += 2)
        {
            lanes a, b;
            __builtin_memcpy(&a, lhs.words + i, sizeof(a));
            __builtin_memcpy(&b, rhs.words + i, sizeof(b));
            diff |= a ^ b;
        }
        return (diff[0] | diff[1]) == 0;
#    endif
    }
#endif

    template <size_t B>
    static constexpr GINT_FORCE_INLINE bool
    equal_words(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        using Interior = detail::limb_difference<B / 64 - 1, (B >= 512 ? 1 : 0)>;
        return lhs.words[B / 64 - 1] == rhs.words[B / 64 - 1] && Interior::eval(lhs, rhs) == 0;
    }

    template <size_t B, bool Scalar = false>
    static constexpr GINT_FORCE_INLINE bool
    equal_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        // Leave the low word first so a mismatch can skip the high load.
        return (B < 512 || lhs.words[0] == rhs.words[0])
#if (GINT_ARCH_X86_64 && defined(__SSE2__)) || (GINT_ARCH_AARCH64 && defined(__ARM_NEON))
            // AArch64 Clang already vectorizes the interior. Keep known extension words scalar.
            && (!Scalar && (B == 256 || (B >= 512 && !GINT_DETAIL_AARCH64_CLANG))
                        && !(__builtin_constant_p(lhs.words[B / 64 - 1]) | __builtin_constant_p(rhs.words[B / 64 - 1]))
                    ? equal_groups(lhs, rhs)
                    : equal_words(lhs, rhs));
#else
            && equal_words(lhs, rhs);
#endif
    }

    template <typename T>
    static constexpr bool equal_scalar(const native_storage & lhs, T rhs) noexcept
    {
        return lhs.value_ == static_cast<u128>(rhs) && (!is_signed || !std::is_same<T, u128>::value || static_cast<s128>(lhs.value_) >= 0);
    }

    template <size_t B, typename T>
    static constexpr bool equal_scalar(const detail::integer_storage<B> & storage, T rhs) noexcept
    {
        return B == 64 && is_signed ? (!detail::is_unsigned<T>::value || s128(rhs) >= 0) && signed_limb_type(storage.words[0]) == s128(rhs)
            : B == 64 && sizeof(T) > sizeof(limb_type) ? u128(storage.words[0]) == u128(rhs)
                                                       : equal_storage<B, true>(storage, integer(rhs).storage_);
    }

    static GINT_CONSTEXPR14 bool less_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC && __GNUC__ < 9
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        const High x = High(lhs.value_ >> 64), y = High(rhs.value_ >> 64);
        return x == y ? limb_type(lhs.value_) < limb_type(rhs.value_) : GINT_UNLIKELY(x < y);
#elif GINT_DETAIL_AARCH64_GCC
        // Bias signed values into unsigned order, then read the borrow.
        // GCC lowers a plain 128-bit comparison to branches.
        constexpr u128 bias = is_signed ? u128(1) << 127 : 0;
        u128 difference = 0;
        return __builtin_sub_overflow(lhs.value_ ^ bias, rhs.value_ ^ bias, &difference);
#elif GINT_DETAIL_AARCH64_CLANG
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        const High x = High(lhs.value_ >> 64), y = High(rhs.value_ >> 64);
        const bool low = limb_type(lhs.value_) < limb_type(rhs.value_);
#    if defined(__APPLE__)
        return x < y || (unsigned(x == y) & unsigned(low));
#    else
        return (x < y) != (x == y && low);
#    endif
#else
        return static_cast<native128>(lhs.value_) < static_cast<native128>(rhs.value_);
#endif
    }

    template <size_t B>
    static GINT_CONSTEXPR14 bool less_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        if (limbs == 1 || GINT_LIKELY(lhs.words[limbs - 1] != rhs.words[limbs - 1]))
            return static_cast<High>(lhs.words[limbs - 1]) < static_cast<High>(rhs.words[limbs - 1]);
        for (size_t i = limbs - 1; i > 1; --i)
            if (lhs.words[i - 1] != rhs.words[i - 1])
                return lhs.words[i - 1] < rhs.words[i - 1];
        return lhs.words[0] < rhs.words[0];
    }

    template <bool Reverse, typename T>
    static GINT_CONSTEXPR14 bool less_scalar(const integer &, const native_storage & value, T scalar) noexcept
    {
        if (!is_signed && sizeof(T) <= sizeof(limb_type) && !detail::is_signed<T>::value)
        {
            const auto narrow = static_cast<limb_type>(scalar);
            return Reverse ? (value.limb(1) | limb_type(narrow < value.limb(0))) != 0
                           : (value.limb(1) | limb_type(value.limb(0) >= narrow)) == 0;
        }
        const u128 raw = value.value_;
        if (is_signed && std::is_same<T, u128>::value)
            return Reverse ? s128(raw) >= 0 && u128(scalar) < raw : s128(raw) < 0 || raw < u128(scalar);
        return Reverse ? native128(scalar) < native128(raw) : native128(raw) < native128(scalar);
    }

    template <bool Reverse, size_t B, typename T>
    static GINT_CONSTEXPR14 bool less_scalar(const integer & value, const detail::integer_storage<B> & storage, T scalar) noexcept
    {
        if (B == 64 && (is_signed || sizeof(T) > sizeof(limb_type)))
        {
            if (detail::is_unsigned<T>::value && s128(scalar) < 0)
                return !Reverse;
            const s128 x = is_signed ? s128(signed_limb_type(storage.words[0])) : s128(storage.words[0]);
            return Reverse ? s128(scalar) < x : x < s128(scalar);
        }
        if (!Reverse && __builtin_constant_p(scalar) && scalar == 0)
            return is_signed && (storage.words[limbs - 1] >> 63);
        if (B > 64 && sizeof(T) <= sizeof(limb_type))
        {
            const bool neg = detail::is_signed<T>::value && s128(scalar) < 0;
            const bool less = Reverse ? limb_type(scalar) < storage.words[0] : storage.words[0] < limb_type(scalar);
            const limb_type fill = -limb_type(neg);
            if (GINT_UNLIKELY(high_is(storage, fill)))
                return less;
            return Reverse != (is_signed ? bool(storage.words[limbs - 1] >> 63) : neg);
        }
        return Reverse ? integer(scalar) < value : value < integer(scalar);
    }

    // Once the exponents match, compare the leading digits, then the integer tail.
    template <typename Float, typename Word>
    static int compare_significand(const integer & magnitude, int shift, Word significand) noexcept
    {
        // The magnitude of the signed minimum still has its sign bit set.
        // Read the bits without sign-extending a 64-bit value into a wider significand.
        const Word leading = shift > 0 ? Word(binary_float_significand<Float>(magnitude, shift))
                                       : Word(binary_float_significand<Float>(magnitude, 0)) << -shift;
        if (leading != significand)
            return leading < significand ? -1 : 1;
        return has_any_bit_below(magnitude, shift) ? 1 : 0;
    }

    template <typename Float>
    static int compare_with_float_abs(const integer & lhs_abs, Float rhs_abs) noexcept
    {
        if (lhs_abs.is_zero())
            return rhs_abs == Float(0) ? 0 : -1;
        if (rhs_abs == Float(0))
            return 1;
        int exponent = 0;
        const Float fraction = std::frexp(rhs_abs, &exponent);
        const int high = lhs_abs.highest_bit();
        if (high != exponent - 1)
            return high < exponent - 1 ? -1 : 1;
        const int digits = std::numeric_limits<Float>::digits;
        return compare_significand<Float>(lhs_abs, exponent - digits, u128(std::ldexp(fraction, digits)));
    }

    enum class float_order
    {
        less = -1,
        equal,
        greater,
        unordered
    };

    template <typename Float>
    using use_ieee_binary = std::integral_constant<bool, detail::ieee_binary<Float>::enabled>;

    template <typename Float>
    static GINT_FORCE_INLINE float_order compare_with_float(const integer & lhs, Float rhs) noexcept
    {
        return compare_with_float(lhs, rhs, use_ieee_binary<Float>{});
    }

    template <typename Float>
    static GINT_FORCE_INLINE float_order compare_with_float(const integer & lhs, Float rhs, std::true_type) noexcept
    {
        using format = detail::ieee_binary<Float>;
        const format fields(rhs);
        if (fields.biased_exponent() == format::special_exponent)
            return fields.fraction() ? float_order::unordered : fields.negative() ? float_order::greater : float_order::less;

        const bool lhs_negative = is_signed && (lhs.storage_.limb(limbs - 1) >> 63);
        const bool rhs_negative = fields.bits > (typename format::word_type(1) << (sizeof(Float) * 8 - 1));
        if (lhs_negative != rhs_negative)
            return lhs_negative ? float_order::less : float_order::greater;

        const int shift = fields.significand_shift();
        int order = -1;
        if (Bits > 128)
        {
            const integer magnitude = lhs_negative ? -lhs : lhs;
            const int high = magnitude.highest_bit();
            const int exponent = fields.biased_exponent() - format::exponent_bias;
            if (high < 0)
                order = fields.is_zero() ? 0 : -1;
            else if (high != exponent)
                order = high < exponent ? -1 : 1;
            else
                order = compare_significand<Float>(magnitude, shift, fields.significand());
        }
        else if (shift < int(Bits) - format::fraction_bits)
        {
            const u128 raw = static_cast<u128>(lhs);
            const u128 magnitude = lhs_negative ? -raw : raw;
            const u128 truncated = fields.truncated_magnitude(shift);
            if (magnitude == truncated)
                order = -int(shift < 0 && !fields.is_zero() && (-shift > __builtin_ctzll(fields.significand())));
            else
                order = magnitude < truncated ? -1 : 1;
        }
        return static_cast<float_order>(lhs_negative ? -order : order);
    }

    template <typename T>
    static float_order compare_with_float(const integer & lhs, T rhs, std::false_type) noexcept
    {
        if (std::isnan(rhs))
            return float_order::unordered;
        if (std::isinf(rhs))
            return rhs > T(0) ? float_order::less : float_order::greater;

        const bool lhs_neg = std::is_same<Signed, signed>::value && (lhs.storage_.limb(limbs - 1) >> 63);
        if (rhs == T(0))
            return lhs_neg ? float_order::less : lhs.is_zero() ? float_order::equal : float_order::greater;

        const bool rhs_neg = std::signbit(rhs);
        if (lhs_neg != rhs_neg)
            return lhs_neg ? float_order::less : float_order::greater;

        const integer lhs_abs = lhs_neg ? -lhs : lhs;
        const T rhs_abs = rhs_neg ? -rhs : rhs;
        const int cmp = compare_with_float_abs(lhs_abs, rhs_abs);
        // The magnitude comparison returns -1, 0 or 1. Two negatives reverse the order.
        return static_cast<float_order>(lhs_neg ? -cmp : cmp);
    }

    template <typename Float>
    void assign_float(Float value) noexcept
    {
        assign_float(value, use_ieee_binary<Float>{});
    }

    template <typename Float>
    void assign_float(Float value, std::true_type) noexcept
    {
        using format = detail::ieee_binary<Float>;
        const format fields(value);
        if (fields.biased_exponent() == format::special_exponent)
        {
            *this = fields.fraction() ? integer() : fields.negative() ? numeric_min() : numeric_max();
            return;
        }
        const int shift = fields.significand_shift();
        if (Bits == 128)
        {
            const u128 magnitude = fields.truncated_magnitude(shift);
            *this = fields.negative() ? -magnitude : magnitude;
        }
        else if (fields.biased_exponent() < format::exponent_bias + 63)
            *this = static_cast<int64_t>(value);
        else
        {
            storage_ = storage_type{};
            const size_t index = static_cast<unsigned>(shift) / 64;
            const u128 pair = u128(fields.significand()) << (shift % 64);
            if (index < limbs)
                storage_.set_limb(index, limb_type(pair));
            if (index + 1 < limbs)
                storage_.set_limb(index + 1, limb_type(pair >> 64));
            if (fields.negative())
                *this = -*this;
        }
    }

    template <typename T>
    void assign_float(T v, std::false_type) noexcept
    {
        if (std::isinf(v))
        {
            *this = v > 0 ? numeric_max() : numeric_min();
            return;
        }
        storage_ = storage_type{};
        if (v == 0 || std::isnan(v))
            return;
        bool neg = v < 0;
        if (neg)
            v = -v;
        long double val = static_cast<long double>(v);
        long double intpart;
        std::modf(val, &intpart);
        val = intpart;
        long double base = std::ldexp(1.0L, 64);
        for (size_t i = 0; i < limbs && val > 0; ++i)
        {
            long double rem = std::fmod(val, base);
            storage_.set_limb(i, static_cast<limb_type>(rem));
            val = std::floor(val / base);
        }
        if (neg)
            *this = -*this;
    }

    GINT_CONSTEXPR14 bool is_zero() const noexcept
    {
        if (Bits == 128)
            return *this == integer();
        if (GINT_LIKELY(storage_.limb(0) != 0))
            return false;
        limb_type rest = 0;
        for (size_t i = 1; i < limbs; ++i)
            rest |= storage_.limb(i);
        return !rest;
    }

    int highest_bit() const noexcept
    {
        for (int i = static_cast<int>(limbs) - 1; i >= 0; --i)
        {
            const limb_type word = storage_.limb(i);
            if (word)
                return i * 64 + 63 - __builtin_clzll(word);
        }
        return -1;
    }

    static bool test_bit(const integer & value, int bit) noexcept
    {
        return bit >= 0 && bit < static_cast<int>(Bits) && ((value.storage_.limb(static_cast<size_t>(bit) / 64) >> (bit % 64)) & 1);
    }

    static GINT_FORCE_INLINE bool has_any_bit_below(const integer & value, int bit) noexcept
    {
        if (bit <= 0)
            return false;
        const size_t full = static_cast<unsigned>(bit) / 64;
        const unsigned rem = static_cast<unsigned>(bit) % 64;
        const limb_type mask = (limb_type(1) << rem) - 1;
        limb_type any = full < limbs ? value.storage_.limb(full) & mask : 0;
        for (size_t i = 0; i < limbs; ++i)
            any |= i < full ? value.storage_.limb(i) : 0;
        return any != 0;
    }

    static limb_type low_limb_after_logical_right_shift(const integer & value, int shift) noexcept
    {
        const size_t limb_shift = static_cast<size_t>(shift) / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (limb_shift >= limbs)
            return 0;

        limb_type result = value.storage_.limb(limb_shift) >> bit_shift;
        if (bit_shift != 0 && limb_shift + 1 < limbs)
            result |= value.storage_.limb(limb_shift + 1) << (64 - bit_shift);
        return result;
    }

    static unsigned __int128 low_u128_after_logical_right_shift(const integer & value, int shift) noexcept
    {
        using u128 = unsigned __int128;
        const size_t limb_shift = static_cast<size_t>(shift) / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (limb_shift >= limbs)
            return 0;

        u128 result = static_cast<u128>(value.storage_.limb(limb_shift)) >> bit_shift;
        if (limb_shift + 1 < limbs)
            result |= static_cast<u128>(value.storage_.limb(limb_shift + 1)) << (64 - bit_shift);
        if (bit_shift != 0 && limb_shift + 2 < limbs)
            result |= static_cast<u128>(value.storage_.limb(limb_shift + 2)) << (128 - bit_shift);
        return result;
    }

    template <typename Float>
    static typename std::enable_if<(std::numeric_limits<Float>::digits < 64), limb_type>::type
    binary_float_significand(const integer & value, int shift) noexcept
    {
        return low_limb_after_logical_right_shift(value, shift);
    }

    template <typename Float>
    static typename std::enable_if<(std::numeric_limits<Float>::digits >= 64), unsigned __int128>::type
    binary_float_significand(const integer & value, int shift) noexcept
    {
        return low_u128_after_logical_right_shift(value, shift);
    }

    template <typename Float>
    GINT_FORCE_INLINE Float to_binary_float() const noexcept
    {
#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
        return to_binary_float<Float>(use_ieee_binary<Float>{});
#else
        return to_binary_float<Float>(std::false_type{});
#endif
    }

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
    template <typename Float>
    static GINT_FORCE_INLINE Float round_unsigned(limb_type raw) noexcept
    {
#    if GINT_ARCH_AARCH64
        Float result;
        if (detail::ieee_binary<Float>::binary32)
            __asm__ __volatile__("ucvtf %s0, %x1" : "=w"(result) : "r"(raw) : "memory");
        else
            __asm__ __volatile__("ucvtf %d0, %x1" : "=w"(result) : "r"(raw) : "memory");
        return result;
#    else
        if (int64_t(raw) >= 0)
            return detail::round_i64_to_binary<Float>(int64_t(raw));
        const auto packed = static_cast<int64_t>((raw >> 1) | (raw & 1));
        const Float rounded = detail::round_i64_to_binary<Float>(packed);
        return rounded + rounded;
#    endif
    }

    // Keep enough precision for a single hardware conversion. For either
    // sign, jamming discarded bits into the low bit preserves the direction
    // of rounding. A clamped scale still overflows for out-of-range values.
    template <typename Float>
    static GINT_FORCE_INLINE Float round_scaled(limb_type head, limb_type sticky, int scale) noexcept
    {
        const int64_t packed = int64_t(head | (sticky != 0));
        if (scale >= std::numeric_limits<Float>::max_exponent)
            scale = std::numeric_limits<Float>::max_exponent - 1;
        return detail::scale_binary(detail::round_i64_to_binary<Float>(packed), detail::ieee_binary<Float>::power_of_two(scale));
    }

    template <typename Float>
    GINT_FORCE_INLINE Float to_binary_float(std::true_type) const noexcept
    {
        const limb_type low = storage_.limb(0);
        const limb_type fill = is_signed ? limb_type(signed_limb_type(low) >> 63) : 0;
        if (Bits == 64 || (Bits == 128 && high_is(storage_, fill)))
            return is_signed ? detail::round_i64_to_binary<Float>(int64_t(low)) : round_unsigned<Float>(low);

        const limb_type top = storage_.limb(limbs - 1);
        const limb_type flip = is_signed ? limb_type(signed_limb_type(top) >> 63) : 0;
        if (GINT_LIKELY((top ^ flip) >> (std::numeric_limits<Float>::digits + 2)))
        {
            limb_type sticky = top & 1;
            for (size_t i = 0; i + 1 < limbs; ++i)
                sticky |= storage_.limb(i);
            return round_scaled<Float>((top >> 1) | (flip << 63), sticky, Bits - 63);
        }

        // Skip redundant sign extension. At most two words contribute
        // to the signed head. Lower words contribute only a sticky bit.
        size_t i = limbs - 1;
        while (i > 1 && storage_.limb(i) == flip)
            --i;
        const limb_type hi = storage_.limb(i);
        const limb_type next = storage_.limb(i - 1);
        // Both the retained high word and the skipped words must be
        // the sign extension of low. They can differ at +/- 2^128.
        if (i == 1 && hi == fill && flip == fill)
            return is_signed ? detail::round_i64_to_binary<Float>(int64_t(low)) : round_unsigned<Float>(low);
        const limb_type high = hi ^ flip;
        int scale = int(64 * i) + 1;
        limb_type head, sticky;
        if (high >> (std::numeric_limits<Float>::digits + 2))
        {
            head = (hi >> 1) | (flip << 63);
            sticky = next | (hi & 1);
        }
        else
        {
            // Retain a sign bit and fold all discarded bits into the low
            // bit before the single rounding step. The dense path above has
            // already excluded high words that would require a 64-bit shift.
            const unsigned left = __builtin_clzll((high << 1) | 1);
            head = (hi << left) | (next >> (64 - left));
            sticky = next << left;
            scale -= int(left) + 1;
        }
        for (size_t j = 0; j + 1 < i; ++j)
            sticky |= storage_.limb(j);
        return round_scaled<Float>(head, sticky, scale);
    }
#endif

    template <typename Float>
    Float to_binary_float(std::false_type) const noexcept
    {
        static_assert(std::numeric_limits<Float>::radix == 2, "floating-point conversion requires a binary radix");
        static_assert(std::numeric_limits<Float>::digits < 128, "floating-point conversion supports at most 127 significand bits");
        if (is_zero())
            return Float(0);

        const bool neg = std::is_same<Signed, signed>::value && (storage_.limb(limbs - 1) >> 63);
        integer mag = neg ? -*this : *this;
        const int hb = mag.highest_bit();
        const int digits = std::numeric_limits<Float>::digits;
        if (hb < digits)
        {
            if (hb < 64)
            {
                const Float res = static_cast<Float>(mag.storage_.limb(0));
                return neg ? -res : res;
            }

            const Float res = static_cast<Float>(static_cast<u128>(mag));
            return neg ? -res : res;
        }

        int scale = hb - (digits - 1);
        typedef typename std::conditional<(std::numeric_limits<Float>::digits < 64), limb_type, unsigned __int128>::type significand_type;
        significand_type significand = binary_float_significand<Float>(mag, scale);
        const bool guard = test_bit(mag, scale - 1);
        const bool sticky = has_any_bit_below(mag, scale - 1);
        const bool discarded = guard || sticky;
        bool increment = false;
        switch (std::fegetround())
        {
            case FE_TONEAREST:
                increment = guard && (sticky || (significand & 1));
                break;
            case FE_UPWARD:
                increment = !neg && discarded;
                break;
            case FE_DOWNWARD:
                increment = neg && discarded;
                break;
            case FE_TOWARDZERO:
                increment = false;
                break;
            default:
                increment = guard && (sticky || (significand & 1));
                break;
        }
        if (increment)
        {
            ++significand;
            if (significand == (significand_type(1) << digits))
            {
                significand >>= 1;
                ++scale;
            }
        }

        // Apply the sign before ldexp so directed overflow is rounded in the
        // direction of the signed result and still raises the usual fenv flags.
        const Float signed_significand = neg ? -static_cast<Float>(significand) : static_cast<Float>(significand);
        return std::ldexp(signed_significand, scale);
    }

    static size_t used_limbs(const integer & v) noexcept
    {
        size_t n = limbs;
        while (n > 0 && v.storage_.limb(n - 1) == 0)
            --n;
        return n;
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE bool infinite_divmod_operand(T value)
    {
        if (std::isnan(value))
            GINT_THROW(std::domain_error(Remainder ? "modulo by NaN" : "division by NaN"));
        return std::isinf(value);
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE integer scalar_lhs(T lhs, const integer & rhs)
    {
        const bool negative = detail::is_signed<T>::value && s128(lhs) < 0;
        if (Bits > 64 && (sizeof(T) > 8 || (!is_signed && negative)))
            return Division::template reverse_scalar<Remainder>(lhs, rhs);
        const limb_type low = rhs.storage_.limb(0);
        const bool rhs_neg = is_signed && (rhs.storage_.limb(limbs - 1) >> 63);
        const limb_type fill = -limb_type(rhs_neg);
        if ((limbs > 1 && rhs.storage_.limb(1) != fill) || !high_is(rhs.storage_, fill, 2) || (rhs_neg && !low))
            return Remainder ? integer(lhs) : integer();
        if (GINT_UNLIKELY(!low))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? integer(lhs) : integer();
        }
        using Word = typename std::conditional<(sizeof(T) > 8), u128, limb_type>::type;
        const bool lhs_neg = (is_signed || sizeof(T) > 8) && negative;
        const Word n = lhs_neg ? -Word(lhs) : Word(lhs);
        const limb_type d = rhs_neg ? -low : low;
        const limb_type out = limb_type(Remainder ? n % d : n / d);
        return integer((Remainder ? lhs_neg : lhs_neg != rhs_neg) ? -s128(out) : s128(out));
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE bool high_is(const storage_type & storage, limb_type fill, size_t first = 1) noexcept
    {
        if (limbs > first && storage.limb(limbs - 1) != fill)
            return false;
        limb_type diff = 0;
        for (size_t i = first; i < limbs - 1; ++i)
            diff |= storage.limb(i) ^ fill;
        return !diff;
    }

    static GINT_FORCE_INLINE void negate_in_place(integer & v) noexcept { negate_in_place(v.storage_); }

    static GINT_CONSTEXPR14 void negate_in_place(native_storage & storage) noexcept { storage.value_ = -storage.value_; }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void negate_in_place(detail::integer_storage<B> & storage) noexcept
    {
        limb_type carry = 1;
        for (size_t i = 0; i < limbs; ++i)
        {
            const limb_type x = storage.words[i];
            const limb_type y = ~x + carry;
            carry = y < carry;
            storage.words[i] = y;
        }
    }

    storage_type storage_;
};

namespace detail
{
// Extend just the narrower operand, leaving the wider one in place.
template <size_t Bits, size_t OtherBits, typename S>
using promoted_operand = typename std::conditional<(Bits < OtherBits), integer<OtherBits, S>, const integer<Bits, S> &>::type;

// One limb above the dividend width suffices to prove |rhs| >= 2^L.
// Zero and signed all-ones are inconclusive, so fall back to normal division.
template <size_t L, size_t R, typename S>
GINT_FORCE_INLINE bool oversized_divisor(const integer<R, S> & rhs) noexcept
{
    const uint64_t high = static_cast<uint64_t>(rhs >> L);
    return high != 0 && (std::is_unsigned<S>::value || high != UINT64_MAX);
}
} // namespace detail

// Only different widths with the same signedness participate. Narrow the result
// on assignment, never the divisor (its low bits may all be zero).
#define GINT_DETAIL_CROSS_OP(Op, Assign, Attributes, Nothrow, Expr) \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    Attributes integer<(L > R ? L : R), S> operator Op(const integer<L, S> & lhs, const integer<R, S> & rhs) noexcept(Nothrow) \
    { \
        using Wide = integer<(L > R ? L : R), S>; \
        const Wide & x = detail::promoted_operand<L, R, S>(lhs); \
        const Wide & y = detail::promoted_operand<R, L, S>(rhs); \
        return Expr; \
    } \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    Attributes integer<L, S> & operator Assign(integer<L, S> & lhs, const integer<R, S> & rhs) noexcept(Nothrow) \
    { \
        return lhs = lhs Op rhs; \
    }

GINT_DETAIL_CROSS_OP(+, +=, GINT_CONSTEXPR14 GINT_FORCE_INLINE, true, x + y)
GINT_DETAIL_CROSS_OP(-, -=, GINT_CONSTEXPR14 GINT_FORCE_INLINE, true, x - y)
GINT_DETAIL_CROSS_OP(*, *=, GINT_FORCE_INLINE, true, x * y)
GINT_DETAIL_CROSS_OP(/, /=, GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE, false, L < R && detail::oversized_divisor<L>(rhs) ? Wide() : x / y)
GINT_DETAIL_CROSS_OP(%, %=, GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE, false, L < R && detail::oversized_divisor<L>(rhs) ? x : x % y)
GINT_DETAIL_CROSS_OP(&, &=, GINT_CONSTEXPR14, true, x & y)
GINT_DETAIL_CROSS_OP(|, |=, GINT_CONSTEXPR14, true, x | y)
GINT_DETAIL_CROSS_OP(^, ^=, GINT_CONSTEXPR14, true, x ^ y)
#undef GINT_DETAIL_CROSS_OP

#define GINT_DETAIL_CROSS_COMPARE(Op) \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    GINT_CONSTEXPR14 GINT_FORCE_INLINE bool operator Op(const integer<L, S> & lhs, const integer<R, S> & rhs) noexcept \
    { \
        return detail::promoted_operand<L, R, S>(lhs) Op detail::promoted_operand<R, L, S>(rhs); \
    }

GINT_DETAIL_CROSS_COMPARE(==)
GINT_DETAIL_CROSS_COMPARE(!=)
GINT_DETAIL_CROSS_COMPARE(<)
GINT_DETAIL_CROSS_COMPARE(>)
GINT_DETAIL_CROSS_COMPARE(<=)
GINT_DETAIL_CROSS_COMPARE(>=)
#undef GINT_DETAIL_CROSS_COMPARE

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint

// Division and remainder kernels.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

/// Quotient and remainder produced by a single public division operation.
template <typename Integer>
struct divmod_result
{
    Integer quotient;
    Integer remainder;
};

namespace detail
{
enum class division_output
{
    quotient,
    remainder,
    both
};

// Powers of two have already been handled by shifts. For B = 2^64 and
// inv = floor(B^2/d), the two halves of inv sum to less than B, so the
// middle product cannot wrap. The estimate is exact or one too small.
template <typename Q, typename R>
GINT_FORCE_INLINE Q divide_reciprocal(unsigned __int128 numerator, uint64_t d, unsigned __int128 inv, R & rem) noexcept
{
    using u128 = unsigned __int128;
    Q q = static_cast<Q>(mulhi_u128_no_middle_wrap(numerator, inv, sizeof(R) == 8 && d <= UINT32_MAX));
    rem = static_cast<R>(numerator - u128(q) * d);
    // Before correction the remainder is below 2*d. For a known
    // divisor up to 2^63 we need only the low half of the product.
    if (sizeof(Q) == 16 && d <= (uint64_t(1) << 63))
        rem = uint64_t(rem);
    const R r = rem - d;
    q += r < rem;
    rem = r < rem ? r : rem;
    return q;
}

template <size_t Bits, typename Signed>
struct division_ops
{
    using Int = integer<Bits, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;
    using signed_limb_type = typename Int::signed_limb_type;
    using Unsigned = integer<Bits, unsigned>;
    using UnsignedOps = division_ops<Bits, unsigned>;
    static constexpr size_t limbs = Int::limbs;

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        if (GINT_UNLIKELY(rhs == 0))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? lhs : Int();
        }
        if (sizeof(T) > sizeof(limb_type))
        {
            if (Bits == 64)
            {
                if (detail::is_unsigned<T>::value && (u128(rhs) >> 64))
                    return Remainder ? lhs : Int();
                const __int128 a = static_cast<__int128>(lhs);
                const __int128 d = static_cast<__int128>(rhs);
                return Int(Remainder ? a % d : a / d);
            }
            return div_or_mod<Remainder>(lhs, Int(rhs));
        }

        const bool negative = detail::is_signed<T>::value && static_cast<__int128>(rhs) < 0;
        if (!Int::is_signed)
        {
            if (negative)
                return div_or_mod<Remainder>(lhs, Int(rhs));
            Int q(typename Int::uninitialized_tag{});
            const limb_type r = div_small<!Remainder>(lhs, limb_type(rhs), &q);
            return Remainder ? Int(r) : q;
        }
        const limb_type magnitude = negative ? -limb_type(rhs) : limb_type(rhs);
        if ((magnitude & (magnitude - 1)) == 0)
        {
            const limb_type low = lhs.storage_.words[0] & (magnitude - 1);
            const limb_type sign = limb_type(signed_limb_type(lhs.storage_.words[limbs - 1]) >> 63);
            const bool adjust = (sign & low) != 0;
            if (Remainder)
                return Int(signed_limb_type(low - (adjust ? magnitude : 0)));
            if (magnitude == 1)
                return negative ? -lhs : lhs;
            const unsigned s = __builtin_ctzll(magnitude);
            Int result;
            const limb_type mask = -limb_type(negative);
            const limb_type carry = negative != adjust;
            for (size_t i = 0; i + 1 < limbs; ++i)
                result.storage_.words[i] = limb_type(((u128(lhs.storage_.words[i + 1]) << 64) | lhs.storage_.words[i]) >> s) ^ mask;
            result.storage_.words[limbs - 1] = limb_type(signed_limb_type(lhs.storage_.words[limbs - 1]) >> s) ^ mask;
            result += carry;
            return result;
        }
        return positive_limb<Remainder>(lhs, magnitude, negative);
    }

    template <bool Remainder, typename T>
    static Int reverse_scalar(T lhs, const Int & rhs)
    {
        return div_or_mod<Remainder>(Int(lhs), rhs);
    }

    template <bool NeedShift = true>
    static GINT_FORCE_INLINE int power_mask(const Int & value, Int & mask) noexcept
    {
        const bool negative = Int::is_signed && (value.storage_.words[limbs - 1] >> 63);
        // Compute abs(value) - 1 while locating the first nonzero limb.
        // Positive values borrow across zeros. For negative ones the mask is ~value.
        limb_type any = 0, overlap = 0;
        size_t at = 0;
        for (size_t j = 0; j < limbs; ++j)
        {
            const limb_type x = value.storage_.words[j];
            const limb_type dec = x - (any == 0);
            const limb_type magnitude = negative ? ~dec : x;
            mask.storage_.words[j] = negative ? ~x : dec;
            overlap |= magnitude & mask.storage_.words[j];
            any |= magnitude;
            at |= magnitude ? j : 0;
        }
        if (!any || overlap)
            return -1;
        return NeedShift ? int(at * 64) + __builtin_ctzll(any) : 0;
    }

    static GINT_FORCE_INLINE divmod_result<Int> by_power(const Int & lhs, const Int & rhs, const Int & mask, int shift) noexcept
    {
        const bool negative = Int::is_signed && (lhs.storage_.words[limbs - 1] >> 63);
        const bool reverse = Int::is_signed && (rhs.storage_.words[limbs - 1] >> 63);
        const Int q = (negative ? lhs + mask : lhs) >> (unsigned(shift) & (Bits - 1));
        const Int r = lhs & mask;
        return {reverse ? -q : q, negative && !r.is_zero() ? (r | ~mask) : r};
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_unsigned(const Int & lhs, const Int & rhs)
    {
        const size_t n = Int::used_limbs(rhs);
        if (GINT_UNLIKELY(n == 0))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? lhs : Int();
        }
        // All one-limb magnitudes were handled in div_or_mod.
        constexpr auto output = Remainder ? division_output::remainder : division_output::quotient;
        return div_multi<output>(lhs, rhs, n, nullptr);
    }

    template <division_output Mode>
    static GINT_X86_GCC_OUTLINE Int div_multi(const Int & lhs, const Int & rhs, size_t n, Int * remainder)
    {
        if (n == 2)
            return div_large_2<Mode>(lhs, rhs, remainder);
        if (n == 3)
            return div_large_3<Mode>(lhs, rhs, remainder);
        if (limbs == 4)
            return full_width<Mode>(lhs, rhs, remainder);
        return div_large<Mode>(lhs, rhs, n, remainder);
    }

    using quotient_limb = typename std::conditional<Int::is_signed, signed_limb_type, limb_type>::type;

    static GINT_FORCE_INLINE bool estimate(const Int & lhs, const Int & rhs, quotient_limb & result) noexcept
    {
        const limb_type x = lhs.storage_.words[limbs - 1];
        const limb_type y = rhs.storage_.words[limbs - 1];
        // In units of the top limb, the magnitudes lie in [a,a+1] and
        // [b,b+1]. Complementing the top word of a negative value keeps
        // the possible carry from its lower limbs inside those bounds.
        const limb_type a = Int::is_signed ? x ^ limb_type(signed_limb_type(x) >> 63) : x;
        const limb_type b = Int::is_signed ? y ^ limb_type(signed_limb_type(y) >> 63) : y;
        if (!b)
            return false;
        if (!Int::is_signed && (a >> 1) < b)
        {
            result = a == b ? lhs >= rhs : a > b;
            return true;
        }
        if (Int::is_signed && (a + 1) / 2 < b && (a + 1 - b) > 1)
        {
            result = quotient_limb(a > b) * ((x ^ y) >> 63 ? -1 : 1);
            return true;
        }
        // With a = q*b + r, r >= q gives q*(b+1) <= a. The upper bound
        // needs a+1 < (q+1)*b, or <= for a strictly smaller unsigned input.
        const limb_type q = a / b;
        const limb_type r = a % b;
        if (GINT_UNLIKELY((r < q) | (Int::is_signed && r >= b - 1)))
            return false;
        result = (Int::is_signed && ((x ^ y) >> 63)) ? -quotient_limb(q) : quotient_limb(q);
        return true;
    }

    static GINT_NOINLINE Int estimated_remainder(const Int & lhs, const Int & rhs, quotient_limb q) noexcept
    {
        if (q == 1)
            return lhs - rhs;
        if (Int::is_signed && q == quotient_limb(-1))
            return lhs + rhs;
        return Int::is_signed && signed_limb_type(q) < 0 ? lhs + rhs * limb_type(-q) : lhs - rhs * limb_type(q);
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_or_mod(const Int & lhs, const Int & rhs)
    {
        if (Bits == 64)
        {
            if (Remainder)
                GINT_MODZERO_CHECK(rhs.is_zero());
            const auto pair = divmod(lhs, rhs);
            return Remainder ? pair.remainder : pair.quotient;
        }
        const limb_type d = rhs.storage_.words[0];
        const bool rhs_neg = Int::is_signed && (rhs.storage_.words[limbs - 1] >> 63);
        if (!d || (!Remainder && (d & (d - 1)) == 0))
        {
            Int mask;
            const int shift = power_mask<!Remainder>(rhs, mask);
            if (shift >= 0)
            {
                const auto qr = by_power(lhs, rhs, mask, shift);
                return Remainder ? qr.remainder : qr.quotient;
            }
        }
        if (Int::high_is(rhs.storage_, -limb_type(rhs_neg)) && d)
        {
            if (!Int::is_signed && Bits == 256 && Int::high_is(lhs.storage_, 0))
                return Int(Remainder ? lhs.storage_.words[0] % d : lhs.storage_.words[0] / d);
            return positive_limb<Remainder>(lhs, rhs_neg ? -d : d, rhs_neg);
        }
        return divide_wide<Remainder>(lhs, rhs, rhs_neg);
    }

    template <bool Remainder>
    static inline Int divide_wide(const Int & lhs, const Int & rhs, bool rhs_neg)
    {
        quotient_limb q;
        if (estimate(lhs, rhs, q))
            return Remainder ? (q ? estimated_remainder(lhs, rhs, q) : lhs) : Int(q);
        if (!Int::is_signed)
            return div_unsigned<Remainder>(lhs, rhs);
        const bool lhs_neg = lhs.storage_.words[limbs - 1] >> 63;
        const Unsigned out = UnsignedOps::template div_unsigned<Remainder>(magnitude(lhs, lhs_neg), magnitude(rhs, rhs_neg));
        return restore_sign(out, Remainder ? lhs_neg : lhs_neg != rhs_neg);
    }

    static Unsigned magnitude(const Int & value, bool negative) noexcept
    {
        Unsigned result(value);
        if (negative)
            Unsigned::negate_in_place(result);
        return result;
    }

    static Int restore_sign(const Unsigned & value, bool negative) noexcept
    {
        Int result(value);
        if (negative)
            Int::negate_in_place(result);
        return result;
    }

    // Store quotient limbs only for callers that request them.
#if GINT_ARCH_X86_64
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_divq(const Int & self, size_t n, limb_type div, Int * quotient) noexcept
    {
        limb_type rem = 0;
        const limb_type first = self.storage_.words[n - 1];
        // A two-word scan in a 256-bit value is cheaper without this shortcut.
        // For wider types, a length check can serialize consecutive divisions.
        // Test first < 2*div without overflow. The leading quotient is then 0 or 1.
        if ((limbs > 4 || n > 2) && (first >> 1) < div)
        {
            --n;
            rem = first - (-limb_type(first >= div) & div);
            if (WantQuotient)
                quotient->storage_.words[n] = first >= div;
        }
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = detail::divrem_u128_u64(self.storage_.words[i], div, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return rem;
    }
#endif

    template <bool WantQuotient, typename R = limb_type>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_limb(const Int & self, size_t n, limb_type div, u128 inv, Int * quotient) noexcept
    {
        R rem = 0;
        if (sizeof(R) == 16 || div > UINT32_MAX || __builtin_constant_p(div) || (GINT_ARCH_AARCH64 && limbs == 4))
        {
            const limb_type word = self.storage_.words[--n];
            const limb_type q = word / div;
            rem = word - q * div;
            if (WantQuotient)
                quotient->storage_.words[n] = q;
        }
        for (size_t i = n; i-- > 0;)
        {
            const limb_type word = self.storage_.words[i];
            const limb_type q = divide_reciprocal<limb_type>((u128(rem) << 64) | word, div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return static_cast<limb_type>(rem);
    }

    template <bool WantQuotient, limb_type Fixed = 0>
    static GINT_FORCE_INLINE limb_type div_small(const Int & self, limb_type divisor, Int * quotient) noexcept
    {
        // When requested, write every quotient limb, including zeros above
        // the dividend. Callers can then pass uninitialized storage.
        const limb_type div = Fixed ? Fixed : divisor;
        if ((div & (div - 1)) == 0)
        {
            const limb_type r = self.storage_.words[0] & (div - 1);
            if (WantQuotient)
            {
                const unsigned s = static_cast<unsigned>(__builtin_ctzll(div));
                // Widen the incoming word so division by one (s == 0)
                // never shifts a 64-bit word by its width.
                for (size_t i = 0; i + 1 < limbs; ++i)
                {
                    const u128 high = u128(self.storage_.words[i + 1]) << 64;
                    quotient->storage_.words[i] = (self.storage_.words[i] >> s) | limb_type(high >> s);
                }
                quotient->storage_.words[limbs - 1] = self.storage_.words[limbs - 1] >> s;
            }
            return r;
        }
        size_t n = limbs;
        if (WantQuotient)
        {
            // Clear leading pairs as we skip them. The decimal path can
            // process a leading zero together with the next digit.
            while (n > 2 && !(self.storage_.words[n - 1] | self.storage_.words[n - 2]))
            {
                quotient->storage_.words[--n] = 0;
                quotient->storage_.words[--n] = 0;
            }
            if (!Fixed && n > 1 && !self.storage_.words[n - 1])
                quotient->storage_.words[--n] = 0;
        }
        else
            n = Int::used_limbs(self);
        if (n <= 1)
        {
            const limb_type low = self.storage_.words[0];
            if (WantQuotient)
                quotient->storage_.words[0] = low / div;
            return low % div;
        }
        if ((Fixed || __builtin_constant_p(div)) && div <= UINT64_C(10000000000000000000))
        {
            if (!WantQuotient && div <= UINT32_MAX)
            {
                const limb_type radix = (u128(1) << 64) % div;
                u128 sum = self.storage_.words[0];
                limb_type weight = radix;
                for (size_t i = 1; i < limbs; ++i)
                {
                    sum += u128(self.storage_.words[i]) * weight;
                    weight = weight * radix % div;
                }
                const u128 next = u128(radix) * limbs * div <= UINT64_MAX ? sum : limb_type(sum) + u128(limb_type(sum >> 64)) * radix;
                const limb_type low = static_cast<limb_type>(next);
                const limb_type folded = low + limb_type(next >> 64) * radix;
                return (folded + (folded < low ? radix : 0)) % div;
            }
            // Small quotient-producing divisors use the cheaper 32-bit
            // reduction below. Fixed divisors also serve decimal formatting.
            if (Fixed || !WantQuotient)
                return scan_reciprocal_limb<WantQuotient>(self, !Fixed && limbs == 4 ? 4 : n, div, ~u128(0) / div, quotient);
        }
        if (div <= UINT32_MAX)
        {
            // B = 2^64 = h*div + radix. The low word of floor(B^2/div)
            // is floor(B*radix/div). The estimate misses by less than
            // radix^3/(B*div) + 1, so its integer error is at most one.
            const limb_type h = ~limb_type(0) / div;
            const limb_type radix = -h * div;
            const limb_type low = h * radix;
            const limb_type approx = low + limb_type((u128(low) * radix) >> 64);
            // The residual is in [0, 2*div). Adding 2^32 - div puts
            // the correction bit at position 32 without a comparison.
            const limb_type residual = -approx * div;
            const limb_type lo = approx + ((residual + (limb_type(1) << 32) - div) >> 32);
            // Delay remainder correction. Carrying r + div into the
            // next step adds B to its quotient, leaving the low word intact.
            limb_type r = 0;
            for (size_t i = limbs == 4 ? 4 : n; i-- > 0;)
            {
                const limb_type word = self.storage_.words[i];
                const u128 sum = u128(word) * h + u128(r) * lo;
                const limb_type mid = limb_type(sum >> 64);
                const limb_type q = r * h + mid;
                r = word - q * div;
                if (WantQuotient)
                    quotient->storage_.words[i] = q + (r >= div);
            }
            return r >= div ? r - div : r;
        }
#if GINT_ARCH_X86_64
        return scan_divq<WantQuotient>(self, n, div, quotient);
#else
        return scan_reciprocal_limb<WantQuotient, u128>(self, limbs == 4 ? 4 : n, div, ~u128(0) / div, quotient);
#endif
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        return div_small<true, Divisor>(self, Divisor, &quotient);
    }

    // Keep the long scan out of the short signed path. Otherwise x86 GCC
    // can evaluate both quotients even for a constant divisor.
    template <bool Remainder>
    static GINT_X86_GCC_OUTLINE Int divide_magnitude(const Int & lhs, limb_type divisor, bool reverse) noexcept
    {
        const bool negative = Int::is_signed && (lhs.storage_.words[limbs - 1] >> 63);
        Int result(typename Int::uninitialized_tag{});
        const limb_type r = negative ? div_small<!Remainder>(-lhs, divisor, &result) : div_small<!Remainder>(lhs, divisor, &result);
        if (Remainder)
            result = Int(negative ? -__int128(r) : __int128(r));
        else if (negative != reverse)
            Int::negate_in_place(result);
        return result;
    }

    template <bool Remainder>
    static inline Int positive_limb(const Int & lhs, limb_type divisor, bool reverse) noexcept
    {
        if (Remainder && Int::is_signed && __builtin_constant_p(divisor) && divisor <= UINT32_MAX)
        {
            limb_type bias = 1;
            for (size_t i = 0; i < limbs; ++i)
                bias = (bias * limb_type((u128(1) << 64) % divisor)) % divisor;
            const limb_type rem = div_small<false>(lhs, divisor, nullptr);
            if (lhs.storage_.words[limbs - 1] >> 63)
                return Int(signed_limb_type(rem - bias - (rem > bias ? divisor : 0)));
            return Int(rem);
        }
        // Keep the short UInt256 scan on x86. Narrowing is useful when
        // it avoids a long scan or a signed wide magnitude conversion.
        if (Bits > 64 && (Int::is_signed || !GINT_ARCH_X86_64 || Bits > 256))
        {
            const __int128 value = static_cast<__int128>(lhs);
            if (Int::high_is(lhs.storage_, Int::is_signed ? limb_type(value >> 127) : 0, 2))
            {
                const bool neg = Int::is_signed && value < 0;
                const u128 magnitude = neg ? -u128(value) : u128(value);
                const u128 result = Remainder ? magnitude % divisor : magnitude / divisor;
                return neg != (!Remainder && reverse) ? Int(__int128(-result)) : Int(result);
            }
        }
        return divide_magnitude<Remainder>(lhs, divisor, reverse);
    }

    // Left-shift an array of limbs by 'shift' bits (0..63) into dst, returning the carry-out limb.
    // The source and destination may alias; the operation proceeds from low to high.
    static GINT_FORCE_INLINE limb_type lshift_limbs_to(const limb_type * src, size_t n, limb_type * dst, int shift) noexcept
    {
        if (!shift)
        {
            for (size_t i = 0; i < n; ++i)
                dst[i] = src[i];
            return 0;
        }

        limb_type carry = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const limb_type cur = src[i];
            dst[i] = (cur << shift) | carry;
            carry = cur >> (64 - shift);
        }
        return carry;
    }

    static GINT_FORCE_INLINE limb_type left_shifted_limb_at(const limb_type * src, size_t i, int shift) noexcept
    {
        return Int::shift_left_pair(src[i], i ? src[i - 1] : 0, shift);
    }

    // high < top and top has its high bit set.
    static GINT_FORCE_INLINE limb_type normalized_quotient(limb_type high, limb_type low, limb_type top, limb_type & rem) noexcept
    {
        if (top == (limb_type(1) << 63))
        {
            rem = low & (top - 1);
            return (high << 1) | (low >> 63);
        }
#if GINT_ARCH_X86_64
        rem = high;
        return detail::divrem_u128_u64(low, top, rem);
#else
        const limb_type q = static_cast<limb_type>(((u128(high) << 64) | low) / top);
        rem = low - q * top;
        return q;
#endif
    }

    // For B = 2^64 and B/2 <= d < B this returns floor((B^2-1)/d) - B.
    static GINT_FORCE_INLINE limb_type inverse_limb(limb_type d) noexcept
    {
        if (GINT_UNLIKELY((d << 1) == 0))
            return ~limb_type(0);
#if GINT_ARCH_X86_64
        limb_type rem = ~d;
        return detail::divrem_u128_u64(~limb_type(0), d, rem);
#else
        return static_cast<limb_type>(~u128(0) / d);
#endif
    }

    template <typename R>
    static GINT_FORCE_INLINE limb_type estimate_normalized(limb_type hi, limb_type lo, limb_type d, limb_type inv, R & rem) noexcept
    {
        const u128 product = u128(hi) * inv + lo;
        limb_type q = hi + 1 + limb_type(product >> 64);
        limb_type r = lo - q * d;
        const limb_type over = r > limb_type(product);
        q -= over;
        r += -over & d;
        if (GINT_UNLIKELY(r >= d))
        {
            ++q;
            r -= d;
        }
        rem = r;
        return q;
    }

    static GINT_FORCE_INLINE limb_type trial_digit(limb_type hi, limb_type lo, limb_type d, limb_type inv, u128 & rem) noexcept
    {
        if (GINT_UNLIKELY(hi == d))
        {
            rem = u128(lo) + d;
            return ~limb_type(0);
        }
        if (d == (limb_type(1) << 63))
        {
            rem = lo & (d - 1);
            return (hi << 1) | (lo >> 63);
        }
        return estimate_normalized(hi, lo, d, inv, rem);
    }

    template <bool Write = true>
    static GINT_FORCE_INLINE limb_type sub_multiple(limb_type * u, const limb_type * v, size_t n, limb_type q) noexcept
    {
        limb_type borrow = 0;
        for (size_t i = 0; i < n; ++i)
        {
            // Complementing the minuend turns subtraction into addition.
            // For B = 2^64 the sum is at most (B-1)^2 + 2(B-1) = B^2-1.
            const u128 product = u128(q) * v[i] + borrow + ~u[i];
            if (Write)
                u[i] = ~limb_type(product);
            borrow = limb_type(product >> 64);
        }
        return borrow;
    }

    static GINT_X86_GCC_OUTLINE bool add_back(limb_type * u, const limb_type * v, size_t n) noexcept
    {
        u128 carry = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const u128 sum = u128(u[i]) + v[i] + carry;
            u[i] = static_cast<limb_type>(sum);
            carry = sum >> 64;
        }
        return carry != 0;
    }

    // The dividend fits in n limbs, the divisor uses exactly n >= 2.
    template <bool WantRemainder>
    static GINT_FORCE_INLINE limb_type single_quotient(Int & lhs, const Int & divisor, size_t n) noexcept
    {
        const limb_type a = lhs.storage_.words[n - 1];
        const limb_type b = divisor.storage_.words[n - 1];
        if (a < b)
            return 0;
        if (a - b < b)
        {
            if (a == b && lhs < divisor)
                return 0;
            if (WantRemainder)
                lhs -= divisor;
            return 1;
        }

        limb_type q;
        if (b >> 32)
        {
            q = a / b;
            if (!WantRemainder && a % b >= q)
                return q;
        }
        else
        {
            const int s = __builtin_clzll(b);
            const limb_type top = left_shifted_limb_at(divisor.storage_.words, n - 1, s);
            const limb_type low = left_shifted_limb_at(lhs.storage_.words, n - 1, s);
            limb_type rem;
            q = normalized_quotient(a >> (64 - s), low, top, rem);
            // The omitted fraction of the divisor is below one. A second
            // correction is possible only when the estimate exceeds its top word.
            if (!WantRemainder && rem >= q)
                return q;
            if (GINT_UNLIKELY(q > top)
                && u128(q) * left_shifted_limb_at(divisor.storage_.words, n - 2, s)
                    > ((u128(rem) << 64) | left_shifted_limb_at(lhs.storage_.words, n - 2, s)))
                --q;
        }

        if (sub_multiple<WantRemainder>(lhs.storage_.words, divisor.storage_.words, n, q))
        {
            --q;
            if (WantRemainder)
                add_back(lhs.storage_.words, divisor.storage_.words, n);
        }
        return q;
    }

    template <division_output Mode>
    static GINT_FORCE_INLINE Int
    div_large_core(const Int & lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int * remainder) noexcept
    {
        Int result;
        if (GINT_UNLIKELY(v_limbs == 0) || u_limbs < v_limbs)
        {
            if (Mode == division_output::both)
                *remainder = lhs;
            return Mode == division_output::remainder ? lhs : result;
        }

        std::array<limb_type, limbs + 1> u;
        std::array<limb_type, limbs> v;

        int shift = __builtin_clzll(divisor.storage_.words[v_limbs - 1]);
        u[u_limbs] = lshift_limbs_to(lhs.storage_.words, u_limbs, u.data(), shift);

        lshift_limbs_to(divisor.storage_.words, v_limbs, v.data(), shift);

        const limb_type top = v[v_limbs - 1];
        const limb_type inv = inverse_limb(top);
        for (int j = static_cast<int>(u_limbs - v_limbs); j >= 0; --j)
        {
            const limb_type high = u[j + v_limbs], low = u[j + v_limbs - 1];
            u128 rhat;
            limb_type qhat = trial_digit(high, low, top, inv, rhat);
            const limb_type borrow = sub_multiple(u.data() + j, v.data(), v_limbs - 1, qhat);
            u[j + v_limbs - 1] = static_cast<limb_type>(rhat) - borrow;
            if (rhat < borrow)
            {
                // The trial digit is at most two high. A carry out cancels the borrow.
                do
                    --qhat;
                while (!add_back(u.data() + j, v.data(), v_limbs));
            }
            if (Mode != division_output::remainder)
                result.storage_.words[j] = static_cast<limb_type>(qhat);
        }

        if (Mode != division_output::quotient)
        {
            Int & output = Mode == division_output::remainder ? result : *remainder;
            store_remainder(output, u.data(), shift, v_limbs);
        }
        return result;
    }

    template <division_output Mode>
    static GINT_NOINLINE Int div_large(Int lhs, const Int & divisor, size_t div_limbs, Int * remainder = nullptr) noexcept
    {
        const size_t n = Int::used_limbs(lhs);
        if (n != div_limbs || n < 2)
            return div_large_core<Mode>(lhs, divisor, div_limbs, n, remainder);
        return full_width<Mode>(lhs, divisor, remainder, n);
    }

    template <division_output Mode>
    static GINT_NOINLINE Int full_width(Int lhs, const Int & divisor, Int * remainder = nullptr, size_t n = limbs) noexcept
    {
        const limb_type q = single_quotient<Mode != division_output::quotient>(lhs, divisor, n);
        if (Mode == division_output::both)
            *remainder = lhs;
        return Mode == division_output::remainder ? lhs : Int(q);
    }

    static GINT_FORCE_INLINE void store_remainder(Int & remainder, const limb_type * normalized, int shift, size_t n) noexcept
    {
        remainder = Int();
        for (size_t i = 0; i < n; ++i)
        {
            const limb_type high = i + 1 < n ? normalized[i + 1] : 0;
            remainder.storage_.words[i] = Int::shift_right_pair_wide(normalized[i], high, shift);
        }
    }

    static GINT_FORCE_INLINE limb_type div_step_2(limb_type uj0, u128 & rem, limb_type v0, limb_type v1, limb_type inv) noexcept
    {
        const limb_type uj1 = limb_type(rem);
        const limb_type uj2 = limb_type(rem >> 64);
        u128 r;
        limb_type q = trial_digit(uj2, uj1, v1, inv, r);
        const u128 tail = (r << 64) | uj0;
        const u128 product = u128(q) * v0;
        // A saturated trial digit can leave a 65-bit remainder. Its extra bit
        // absorbs the borrow from subtracting the low product.
        const bool negative = (r >> 64) == 0 && tail < product;
        r = tail - product;
        if (negative)
        {
            const u128 divisor = (u128(v1) << 64) | v0;
            --q;
            r += divisor;
            // If the add-back did not wrap, the residual is still negative.
            if (r >= divisor)
            {
                --q;
                r += divisor;
            }
        }
        rem = r;
        return q;
    }

    template <division_output Mode = division_output::quotient, size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L >= 2), Int>::type
    div_large_2(const Int & lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        const limb_type d0 = divisor.storage_.words[0];
        const limb_type d1 = divisor.storage_.words[1];
        const size_t n = Int::used_limbs(lhs);
        if (n <= 2)
        {
            using Narrow = integer<128, unsigned>;
            const auto qr = gint::divmod(Narrow(lhs), Narrow(divisor));
            if (Mode == division_output::both)
                *remainder = Int(qr.remainder);
            return Mode == division_output::remainder ? Int(qr.remainder) : Int(qr.quotient);
        }

        Int quotient;
        const int shift = __builtin_clzll(d1);
        const limb_type v0 = d0 << shift;
        const limb_type v1 = Int::shift_left_pair(d1, d0, shift);
        const limb_type inv = inverse_limb(v1);

        // Normalize one more digit at a time. The residual is a multiple
        // of 2^shift, so the next carry fits in its zero low bits.
        u128 rem = u128(lhs.storage_.words[n - 1]) << shift;
        for (size_t j = n - 1; j-- > 0;)
        {
            const limb_type digit = lhs.storage_.words[j];
            rem |= Int::shift_left_pair(0, digit, shift);
            const limb_type q = div_step_2(digit << shift, rem, v0, v1, inv);
            if (Mode != division_output::remainder)
                quotient.storage_.words[j] = q;
        }
        if (Mode == division_output::both)
            *remainder = Int(rem >> shift);
        return Mode == division_output::remainder ? Int(rem >> shift) : quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a two-limb divisor. Normal operator dispatch never reaches this overload.
    template <division_output Mode = division_output::quotient, size_t L = limbs>
    static typename std::enable_if<(L < 2), Int>::type div_large_2(const Int & lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    template <division_output Mode = division_output::quotient>
    static GINT_NOINLINE Int div_large_3(const Int & lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        return div_large_core<Mode>(lhs, divisor, 3, Int::used_limbs(lhs), remainder);
    }

    static divmod_result<Int> divmod_signed_wide(const Int & dividend, const Int & divisor)
    {
        const __int128 lhs = static_cast<__int128>(dividend);
        const limb_type rhs = divisor.storage_.words[0];
        if (rhs && Int::high_is(divisor.storage_, 0) && Int::high_is(dividend.storage_, limb_type(lhs >> 127), 2))
        {
            using Narrow = integer<128, Signed>;
            const auto result = gint::divmod(Narrow(lhs), Narrow(rhs));
            return {Int(result.quotient), Int(result.remainder)};
        }
        const bool lhs_neg = dividend.storage_.words[limbs - 1] >> 63;
        const bool rhs_neg = divisor.storage_.words[limbs - 1] >> 63;
        const auto result = gint::divmod(magnitude(dividend, lhs_neg), magnitude(divisor, rhs_neg));
        return {restore_sign(result.quotient, lhs_neg != rhs_neg), restore_sign(result.remainder, lhs_neg)};
    }

    static inline divmod_result<Int> large_pair(const Int & dividend, const Int & divisor)
    {
        quotient_limb estimate_q;
        if (estimate(dividend, divisor, estimate_q))
            return {Int(estimate_q), estimate_q ? estimated_remainder(dividend, divisor, estimate_q) : dividend};
        // For a nonzero low word a power of two fits in a single limb.
        // Leave that case to div_small, including after sign conversion.
        if (!divisor.storage_.words[0])
        {
            Int mask;
            const int shift = power_mask(divisor, mask);
            if (shift >= 0)
                return by_power(dividend, divisor, mask, shift);
        }
        if (Int::is_signed)
            return divmod_signed_wide(dividend, divisor);
        Int r;
        const Int q = div_multi<division_output::both>(dividend, divisor, Int::used_limbs(divisor), &r);
        return {q, r};
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & dividend, const Int & divisor)
    {
        if (Bits == 64)
        {
            GINT_DIVZERO_CHECK(divisor.is_zero());
            using Word = typename std::conditional<Int::is_signed, signed_limb_type, limb_type>::type;
            const Word a = static_cast<Word>(dividend.storage_.words[0]);
            const Word b = static_cast<Word>(divisor.storage_.words[0]);
            if (GINT_UNLIKELY(!b || (Int::is_signed && b == Word(-1))))
                return b ? divmod_result<Int>{-dividend, Int()} : divmod_result<Int>{Int(), dividend};
            return {Int(a / b), Int(a % b)};
        }

        // A zero-extended divisor can skip the wide estimate and normalization.
        if (!Int::is_signed && Int::used_limbs(divisor) <= 1)
        {
            const limb_type d = divisor.storage_.words[0];
            if (GINT_UNLIKELY(!d))
            {
                GINT_DIVZERO_CHECK(true);
                return {Int(), dividend};
            }
            const size_t dividend_limbs = Int::used_limbs(dividend);
            if (!dividend_limbs)
                return {Int(), Int()};
            if (dividend_limbs == 1)
            {
                const limb_type a = dividend.storage_.words[0];
                return {Int(a / d), Int(a % d)};
            }
            return small_pair(dividend, d);
        }
        if (!Int::is_signed && dividend.storage_.words[limbs - 1] < divisor.storage_.words[limbs - 1])
            return {Int(), dividend};
        return large_pair(dividend, divisor);
    }

    // On x86 Clang, inlining keeps the known divisor range visible
    // and drops the 32-bit reciprocal path for a full-width divisor.
#if GINT_DETAIL_X86_64_CLANG
    __attribute__((always_inline))
#endif
    static inline divmod_result<Int>
    small_pair(const Int & dividend, limb_type d)
    {
        // At 256 bits GCC can write directly into the result. For wider
        // quotients, avoid clearing all the words before div_small fills them.
        if (Bits > 256)
        {
            Int q(typename Int::uninitialized_tag{});
            const limb_type r = div_small<true>(dividend, d, &q);
            return {q, Int(r)};
        }
        divmod_result<Int> result;
        result.remainder.storage_.words[0] = div_small<true>(dividend, d, &result.quotient);
        return result;
    }
};

template <typename Signed>
struct division_ops<128, Signed>
{
    using Int = integer<128, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;

    struct pair128
    {
        u128 quotient;
        u128 remainder;
    };

    static GINT_FORCE_INLINE pair128 div_or_mod_128_two_limbs_kernel(u128 dividend, u128 divisor, limb_type high) noexcept
    {
        // A truncated divisor gives an upper bound, at most one too
        // high. Use 32 or 64 bits when their truncation error allows it.
        limb_type q;
        if (high >> 48)
            q = uint32_t(dividend >> 96) / uint32_t(high >> 32);
        else if ((high >> 32) || static_cast<limb_type>(divisor) <= high * high)
            q = static_cast<limb_type>(dividend >> 64) / high;
        else
        {
            const int shift = __builtin_clzll(high);
            const limb_type normalized = static_cast<limb_type>((divisor << shift) >> 64);
            const u128 scaled = dividend >> 1;
#if GINT_ARCH_X86_64
            limb_type upper = static_cast<limb_type>(scaled >> 64);
            q = detail::divrem_u128_u64(static_cast<limb_type>(scaled), normalized, upper) >> (63 - shift);
#else
            q = static_cast<limb_type>(scaled / normalized) >> (63 - shift);
#endif
        }
        const u128 r = dividend - q * divisor;
        // The caller has ruled out divisors >= 2^127. A negative
        // residual wraps into the upper half of the unsigned range.
        const bool over = (r >> 127) != 0;
        return {q - over, over ? r + divisor : r};
    }

    static GINT_FORCE_INLINE pair128 div128_reciprocal(u128 dividend, limb_type divisor) noexcept
    {
        u128 r;
        const u128 q = divide_reciprocal<u128>(dividend, divisor, ~u128(0) / divisor, r);
        return {q, r};
    }

    template <division_output Output>
    static GINT_FORCE_INLINE pair128 div128_native(u128 dividend, u128 divisor) noexcept
    {
        if ((Output != division_output::remainder || divisor > UINT32_MAX) && __builtin_constant_p(divisor) && divisor > UINT16_MAX
            && divisor <= UINT64_MAX && (divisor & (divisor - 1)))
            return div128_reciprocal(dividend, limb_type(divisor));
        if (Output == division_output::remainder)
            return {0, dividend % divisor};
        u128 quotient = dividend / divisor;
        if (Output == division_output::both)
        {
#if GINT_DETAIL_AARCH64_GCC && !GINT_DETAIL_CLANG_FRONTEND
            // GCC can turn the multiply-back into a second wide runtime division.
            if (!__builtin_constant_p(divisor))
                __asm__("" : "+r"(quotient));
#endif
            return {quotient, dividend - quotient * divisor};
        }
        return {quotient, 0};
    }

    static GINT_FORCE_INLINE pair128 div128_by_limb(u128 dividend, limb_type divisor) noexcept
    {
        // Compute both outputs so adjacent / and % can share one division.
        if (divisor > UINT32_MAX)
            return div128_native<division_output::both>(dividend, divisor);
        // B = 2^64 = h * divisor + radix, with 1 <= radix <= divisor.
        // Fold the high word, then its carry. Both radix^2 and
        // radix^2 + radix fit in one word even if the divisor divides B.
        const limb_type h = ~limb_type(0) / divisor;
        const limb_type radix = -h * divisor;
        const limb_type lo = limb_type(dividend), hi = limb_type(dividend >> 64);
        const u128 p = u128(hi) * radix + lo;
        const limb_type middle = limb_type(p >> 64);
        const limb_type x = middle * radix + limb_type(p);
        const limb_type carry = x < limb_type(p);
        const limb_type folded = x + (carry ? radix : 0);
        const limb_type estimate = limb_type((u128(folded) * h) >> 64);
        const limb_type r = folded - estimate * divisor;
        const bool step = r >= divisor;
        // (middle + carry) * h can exceed one word for powers of two.
        const u128 q = u128(hi) * h + u128(middle + carry) * h + estimate;
        return {q + step, r - (step ? divisor : 0)};
    }

    static GINT_FORCE_INLINE u128 div128_constant_remainder(u128 dividend, u128 divisor) noexcept
    {
        // Compilers may call the wide remainder helper for these constants.
        // Reduce each limb in radix 2^64. The reduced product plus the low
        // remainder fits in 64 bits.
        if (divisor > UINT16_MAX && divisor <= UINT32_MAX)
        {
            const limb_type narrow = static_cast<limb_type>(divisor);
            const limb_type radix = static_cast<limb_type>((u128(1) << 64) % narrow);
            const limb_type high = static_cast<limb_type>(dividend >> 64) % narrow;
            const limb_type low = static_cast<limb_type>(dividend) % narrow;
            return (high * radix + low) % narrow;
        }
        return dividend % divisor;
    }

    template <bool SignedDividend>
    static GINT_FORCE_INLINE pair128 div128_power_of_two(u128 lhs, u128 mask, limb_type low, limb_type high, bool rhs_negative) noexcept
    {
        // Exactly one limb contains the set bit.
        const int shift = __builtin_ctzll(low | high) + (low == 0 ? 64 : 0);
        // Bias a negative dividend before shifting toward zero.
        const u128 bias = SignedDividend ? u128(static_cast<__int128>(lhs) >> 127) & mask : 0;
        // The low bits of the biased value give the signed remainder
        // after undoing the same bias, including for exact multiples.
        const u128 biased = lhs + bias;
        const u128 quotient = SignedDividend ? u128(static_cast<__int128>(biased) >> shift) : biased >> shift;
        return {rhs_negative ? -quotient : quotient, (biased & mask) - bias};
    }

    template <division_output Output, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE pair128 div_or_mod_128_dispatch(u128 lhs_bits, u128 rhs_bits)
    {
        constexpr bool WantRemainder = Output == division_output::remainder;
        constexpr bool WantBoth = Output == division_output::both;
        const limb_type rhs_low = static_cast<limb_type>(rhs_bits);
        const limb_type rhs_high = static_cast<limb_type>(rhs_bits >> 64);
        const limb_type lhs_high = static_cast<limb_type>(lhs_bits >> 64);
        // On GCC 8, a const initializer can fold this test before inlining.
        bool known_divisor = WantBoth ? __builtin_constant_p(rhs_bits) : __builtin_constant_p(rhs_low) && __builtin_constant_p(rhs_high);
        if (GINT_UNLIKELY((SmallDivisor ? rhs_low : rhs_low | rhs_high) == 0))
        {
            if (WantRemainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return {0, lhs_bits};
        }

        const bool rhs_neg = SignedDivisor && (rhs_high >> 63);
        const u128 divisor = rhs_neg ? -rhs_bits : rhs_bits;
        const limb_type low = static_cast<limb_type>(divisor);
        const limb_type high = SmallDivisor ? 0 : static_cast<limb_type>(divisor >> 64);
        const limb_type mask_low = low - 1;
        const limb_type mask_high = SmallDivisor ? 0 : high - (low == 0);
        const u128 mask = (u128(mask_high) << 64) | mask_low;
        const bool power_of_two = ((low & mask_low) | (high & mask_high)) == 0;

        // On x86 GCC, restoring the sign once after the shift keeps
        // the signed quotient in registers across divisor classes.
        constexpr bool shift_magnitude = GINT_DETAIL_X86_64_GCC && SignedDividend && !SmallDivisor && Output == division_output::quotient;
        if (!shift_magnitude && !known_divisor && power_of_two)
            return div128_power_of_two<SignedDividend>(lhs_bits, mask, low, high, rhs_neg);
        if (known_divisor)
        {
            // Test the narrow dividend directly so GCC can fold a zero-extended
            // load before it needs to reason about the combined 128-bit value.
            if (high != 0 && !power_of_two && lhs_high == 0)
                return {0, lhs_bits};
            if (!SignedDividend && !SignedDivisor)
            {
                if (WantRemainder)
                    return {0, div128_constant_remainder(lhs_bits, rhs_bits)};
                return div128_native<Output>(lhs_bits, rhs_bits);
            }
            if (power_of_two)
            {
                // A one-word power of two is at most 2^63. Its signed
                // remainder fits in a word even when the dividend does not.
                if (SignedDividend && WantRemainder && !high)
                {
                    const limb_type bias = limb_type(int64_t(lhs_high) >> 63) & mask_low;
                    const limb_type tail = (limb_type(lhs_bits) + bias) & mask_low;
                    return {0, u128(int64_t(tail - bias))};
                }
                return div128_power_of_two<SignedDividend>(lhs_bits, mask, low, high, rhs_neg);
            }
            if (WantRemainder && SignedDividend && high == 0 && low <= (limb_type(1) << 63))
            {
                const bool negative = (lhs_high >> 63) != 0;
                if (low > UINT16_MAX && low <= UINT32_MAX)
                {
                    // A negative bit pattern represents lhs_bits minus 2^128.
                    // Reduce that offset at compile time and restore a nonpositive remainder.
                    const int64_t residue = static_cast<int64_t>(div128_constant_remainder(lhs_bits, low));
                    const int64_t offset = static_cast<int64_t>((~u128(0) % low + 1) % low);
                    const int64_t tail = residue - offset;
                    return {0, u128(negative ? (tail > 0 ? tail - int64_t(low) : tail) : residue)};
                }
                const u128 magnitude = negative ? -lhs_bits : lhs_bits;
                const limb_type tail = static_cast<limb_type>(div128_constant_remainder(magnitude, low));
                return {0, u128(static_cast<int64_t>(negative ? -tail : tail))};
            }
        }
        // Unsigned negation also gives the magnitude of the signed minimum without overflow.
        const bool lhs_neg = SignedDividend && (lhs_high >> 63);
        const u128 dividend = lhs_neg ? -lhs_bits : lhs_bits;
        pair128 result;
        if (shift_magnitude && !known_divisor && power_of_two)
            result = div128_power_of_two<false>(dividend, mask, low, high, false);
        // For a runtime one-word divisor let GCC combine adjacent / and %.
        // Keep the reduction below when the upper half is known to be zero.
        else if (known_divisor || (GINT_DETAIL_X86_64_GCC && !__builtin_constant_p(low >> 32) && !high))
            result = div128_native<Output>(dividend, divisor);
        else if (!high)
            result = div128_by_limb(dividend, low);
        else if (high > limb_type(dividend >> 65))
        {
            const bool fits = dividend >= divisor;
            result = {fits, fits ? dividend - divisor : dividend};
        }
        else
            result = div_or_mod_128_two_limbs_kernel(dividend, divisor, high);

        return {lhs_neg != rhs_neg ? -result.quotient : result.quotient, lhs_neg ? -result.remainder : result.remainder};
    }

    template <bool WantRemainder, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE Int dispatch_scalar(u128 lhs, u128 rhs)
    {
        constexpr auto output = WantRemainder ? division_output::remainder : division_output::quotient;
        const auto pair = div_or_mod_128_dispatch<output, SignedDividend, SignedDivisor, SmallDivisor>(lhs, rhs);
        return Int(WantRemainder ? pair.remainder : pair.quotient);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        constexpr bool SignedScalar = detail::is_signed<T>::value;
        constexpr bool SmallDivisor = sizeof(T) <= sizeof(limb_type);
        const u128 divisor = static_cast<u128>(rhs);
        if (SmallDivisor && !Int::is_signed && SignedScalar && static_cast<__int128>(divisor) < 0)
            return dispatch_scalar<WantRemainder, false, false>(lhs.storage_.value_, divisor);
        constexpr bool SignedDivisor = Int::is_signed && SignedScalar;
        return dispatch_scalar<WantRemainder, Int::is_signed, SignedDivisor, SmallDivisor>(lhs.storage_.value_, divisor);
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_or_mod(const Int & lhs, const Int & rhs)
    {
        return dispatch_scalar<Remainder, Int::is_signed, Int::is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int reverse_scalar(T lhs, const Int & rhs)
    {
        constexpr bool SignedDividend = Int::is_signed && detail::is_signed<T>::value;
        return dispatch_scalar<WantRemainder, SignedDividend, Int::is_signed>(static_cast<u128>(lhs), rhs.storage_.value_);
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & lhs, const Int & rhs)
    {
        const auto pair
            = div_or_mod_128_dispatch<division_output::both, Int::is_signed, Int::is_signed>(lhs.storage_.value_, rhs.storage_.value_);
        return {Int(pair.quotient), Int(pair.remainder)};
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        const u128 numerator = self.storage_.value_;
        const u128 q = numerator / Divisor;
        quotient.storage_.value_ = q;
        return static_cast<limb_type>(numerator - q * Divisor);
    }
};
} // namespace detail

/// Compute quotient and remainder while sharing the expensive quotient work.
template <size_t Bits, typename Signed>
GINT_FORCE_INLINE divmod_result<integer<Bits, Signed>> divmod(const integer<Bits, Signed> & dividend, const integer<Bits, Signed> & divisor)
{
    return detail::division_ops<Bits, Signed>::divmod(dividend, divisor);
}

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

#if __cplusplus < 201703L
template <size_t Bits, typename Signed>
constexpr size_t integer<Bits, Signed>::bits;

template <size_t Bits, typename Signed>
constexpr size_t integer<Bits, Signed>::limbs;
#endif

#ifdef GINT_TEST_ACCESS
namespace detail
{
template <size_t Bits, typename Signed>
struct integer_test_access
{
    using Int = integer<Bits, Signed>;
    using Division = division_ops<Bits, Signed>;
    using limb_type = typename Int::limb_type;

    static constexpr limb_type limb(const Int & value, size_t index) noexcept { return value.storage_.limb(index); }

    static GINT_CONSTEXPR14 void set_limb(Int & value, size_t index, limb_type word) noexcept { value.storage_.set_limb(index, word); }

    static int highest_bit(const Int & value) noexcept { return value.highest_bit(); }

    static Int div_large(Int lhs, const Int & rhs, size_t div_limbs) noexcept
    {
        return Division::template div_large<division_output::quotient>(lhs, rhs, div_limbs);
    }

    static Int rem_large(Int lhs, const Int & rhs, size_t div_limbs) noexcept
    {
        return Division::template div_large<division_output::remainder>(lhs, rhs, div_limbs);
    }

    static Int div_large_2(Int lhs, const Int & rhs) noexcept { return Division::div_large_2(lhs, rhs); }

    static Int div_large_3(Int lhs, const Int & rhs) noexcept { return Division::div_large_3(lhs, rhs); }

    static Int div_large_4(Int lhs, const Int & rhs) noexcept { return Division::template full_width<division_output::quotient>(lhs, rhs); }

    template <typename T>
    static int compare_with_float_abs(const Int & lhs_abs, T rhs_abs) noexcept
    {
        return Int::template compare_with_float_abs<T>(lhs_abs, rhs_abs);
    }
};
} // namespace detail
#endif

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint

// Standard-library integration.

// std::numeric_limits and std::hash specializations for gint integers.

#if defined(__clang__)
#    pragma clang diagnostic push
#    pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#    pragma GCC diagnostic push
#    pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

namespace std
{
template <size_t Bits, typename Signed>
class numeric_limits<gint::integer<Bits, Signed>>
{
public:
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = std::is_same<Signed, signed>::value;
    static constexpr bool is_integer = true;
    static constexpr bool is_exact = true;
    static constexpr bool has_infinity = false;
    static constexpr bool has_quiet_NaN = false;
    static constexpr bool has_signaling_NaN = false;
    static constexpr std::float_denorm_style has_denorm = std::denorm_absent;
    static constexpr bool has_denorm_loss = false;
    static constexpr std::float_round_style round_style = std::round_toward_zero;
    static constexpr bool is_iec559 = false;
    static constexpr bool is_bounded = true;
    static constexpr bool is_modulo = true;
    static constexpr int digits = static_cast<int>(Bits) - (is_signed ? 1 : 0);
    static constexpr int digits10 = digits * 30103 / 100000;
    static constexpr int max_digits10 = 0;
    static constexpr int radix = 2;
    static constexpr int min_exponent = 0;
    static constexpr int min_exponent10 = 0;
    static constexpr int max_exponent = 0;
    static constexpr int max_exponent10 = 0;
    static constexpr bool traps = false;
    static constexpr bool tinyness_before = false;

    static constexpr gint::integer<Bits, Signed> min() noexcept { return gint::integer<Bits, Signed>::numeric_min(); }

    static constexpr gint::integer<Bits, Signed> max() noexcept { return gint::integer<Bits, Signed>::numeric_max(); }

    static constexpr gint::integer<Bits, Signed> lowest() noexcept { return min(); }
    static constexpr gint::integer<Bits, Signed> epsilon() noexcept { return gint::integer<Bits, Signed>(0); }
    static constexpr gint::integer<Bits, Signed> round_error() noexcept { return gint::integer<Bits, Signed>(0); }
    static constexpr gint::integer<Bits, Signed> infinity() noexcept { return gint::integer<Bits, Signed>(0); }
    static constexpr gint::integer<Bits, Signed> quiet_NaN() noexcept { return gint::integer<Bits, Signed>(0); }
    static constexpr gint::integer<Bits, Signed> signaling_NaN() noexcept { return gint::integer<Bits, Signed>(0); }
    static constexpr gint::integer<Bits, Signed> denorm_min() noexcept { return gint::integer<Bits, Signed>(0); }
};

template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_specialized;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_signed;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_integer;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_exact;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::has_infinity;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::has_quiet_NaN;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::has_signaling_NaN;
template <size_t Bits, typename Signed>
constexpr std::float_denorm_style numeric_limits<gint::integer<Bits, Signed>>::has_denorm;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::has_denorm_loss;
template <size_t Bits, typename Signed>
constexpr std::float_round_style numeric_limits<gint::integer<Bits, Signed>>::round_style;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_iec559;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_bounded;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::is_modulo;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::digits;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::digits10;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::max_digits10;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::radix;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::min_exponent;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::min_exponent10;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::max_exponent;
template <size_t Bits, typename Signed>
constexpr int numeric_limits<gint::integer<Bits, Signed>>::max_exponent10;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::traps;
template <size_t Bits, typename Signed>
constexpr bool numeric_limits<gint::integer<Bits, Signed>>::tinyness_before;

template <size_t Bits, typename Signed>
struct hash<gint::integer<Bits, Signed>>
{
    size_t operator()(const gint::integer<Bits, Signed> & value) const noexcept
    {
        using Int = gint::integer<Bits, Signed>;
        if (Bits == 64)
            return value.storage_.limb(0);
        using u128 = unsigned __int128;
        constexpr uint64_t scale = UINT64_C(0x9e3779b97f4a7c55);

        // Vary the shift and odd multiplier by position so that
        // repeated or permuted words do not cancel systematically.
        uint64_t seed = value.storage_.limb(0);
        constexpr size_t count = Bits == 128 ? Int::limbs : Int::limbs - 1;
        for (size_t i = 1; i < count; ++i)
        {
            const uint64_t word = value.storage_.limb(i);
            const unsigned shift = 16 + unsigned(i);
            const uint64_t mul = ((UINT64_C(0x243f6a88) + i * scale) & INT32_MAX) | 1;
            seed ^= (word ^ (word >> shift)) * mul;
        }

        // Rotate before folding so aligned keys can change the low bucket bits.
        const auto fold = [](u128 product, unsigned shift) -> uint64_t
        {
            const uint64_t low = uint64_t(product);
            return ((low >> shift) | (low << (64 - shift))) ^ uint64_t(product >> 64);
        };
        const uint64_t mixed = fold(u128(seed) * scale, 19);
        if (Bits == 128)
            return mixed;

        // On longer inputs the top word can be folded independently.
        const uint64_t top = value.storage_.limb(Int::limbs - 1);
        return mixed ^ fold(u128(top) * UINT64_C(0x031c7d0cc4e32cb3), 37);
    }
};
} // namespace std

#if defined(__clang__)
#    pragma clang diagnostic pop
#elif defined(__GNUC__)
#    pragma GCC diagnostic pop
#endif

// String conversion and stream output.

#if GINT_DETAIL_EXCEPTIONS_ENABLED && defined(__GLIBCXX__)
#    include <cxxabi.h>
#endif

// Decimal/base conversion, string parsing, and stream output for integers.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

//=== String and stream definitions =========================================
namespace detail
{
inline void write_decimal_pair(char * pos, unsigned pair) noexcept
{
    static constexpr char pairs[] = "00010203040506070809101112131415161718192021222324"
                                    "25262728293031323334353637383940414243444546474849"
                                    "50515253545556575859606162636465666768697071727374"
                                    "75767778798081828384858687888990919293949596979899";
    pos[0] = pairs[2 * pair];
    pos[1] = pairs[2 * pair + 1];
}

template <unsigned Width>
GINT_FORCE_INLINE char * write_decimal_chunk(char * end, uint64_t value) noexcept
{
    char * pos = end;
    while (Width ? end - pos + 3 < Width : value >= 1000)
    {
        const unsigned block = static_cast<unsigned>(value % 10000);
        value /= 10000;
        pos -= 4;
        write_decimal_pair(pos, block / 100);
        write_decimal_pair(pos + 2, block % 100);
    }
    if (Width || value >= 10)
    {
        pos -= 2;
        write_decimal_pair(pos, static_cast<unsigned>(value % 100));
        value /= 100;
    }
    if (Width || value || pos == end)
        *--pos = static_cast<char>('0' + value);
    return pos;
}

template <size_t Bits, typename Signed>
inline char * write_decimal(char * end, const integer<Bits, Signed> & v) noexcept
{
    using Int = integer<Bits, unsigned>;
    using Division = detail::division_ops<Bits, unsigned>;
    const bool neg = std::is_same<Signed, signed>::value && v < 0;
    Int tmp(v);
    if (neg)
        tmp = -tmp;
    constexpr uint64_t base = UINT64_C(10000000000000000000);
    char * pos = end;
    while (tmp > UINT64_MAX)
    {
        const uint64_t rem = Division::template div_mod_small_constant<base>(tmp, tmp);
        pos = detail::write_decimal_chunk<19>(pos, rem);
    }
    pos = detail::write_decimal_chunk<0>(pos, static_cast<uint64_t>(tmp));
    if (neg)
        *--pos = '-';
    return pos;
}
} // namespace detail

template <size_t Bits, typename Signed>
inline std::string to_string(const integer<Bits, Signed> & v)
{
    char buffer[Bits / 3 + 2];
    char * const end = buffer + sizeof(buffer);
    return std::string(detail::write_decimal(end, v), end);
}

namespace detail
{
inline unsigned string_digit_value(char c) noexcept
{
    // Zero marks invalid input. Valid ASCII entries store digit + 1,
    // so subtracting 1u maps every other byte outside the range 0..35.
    static constexpr unsigned char digits[256]
        = {0, 0, 0, 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0,
           0, 0, 0, 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 0,  0,  0, 0,
           0, 0, 0, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 0, 0,
           0, 0, 0, 0,  11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};
    return digits[static_cast<unsigned char>(c)] - 1u;
}

inline void detect_parse_base(const char * end, const char *& pos, unsigned & base)
{
    if (base != 0 && (base < 2 || base > 36))
        GINT_THROW(std::invalid_argument("gint::from_string invalid base"));

    const bool leading_zero = end - pos >= 2 && pos[0] == '0';
    const char prefix = leading_zero ? pos[1] : 0;
    if ((prefix == 'x' || prefix == 'X') && (base == 0 || base == 16))
    {
        base = 16;
        pos += 2;
    }
    else if ((prefix == 'b' || prefix == 'B') && (base == 0 || base == 2))
    {
        base = 2;
        pos += 2;
    }
    else if (base == 0)
        base = leading_zero ? 8 : 10;
}

inline std::streamsize stream_padding_offset(const char * text, std::streamsize size, std::ios_base::fmtflags align) noexcept
{
    if (align == std::ios_base::left)
        return size;
    if (align != std::ios_base::internal || !size)
        return 0;
    if (text[0] == '-' || text[0] == '+')
        return 1;
    if (size >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        return 2;
    return 0;
}

inline bool write_stream_padding(std::streambuf & buffer, std::streamsize count, char fill)
{
    char block[1024];
    const std::streamsize capacity = sizeof(block);
    std::memset(block, fill, static_cast<size_t>(count < capacity ? count : capacity));
    while (count > 0)
    {
        const std::streamsize n = count < capacity ? count : capacity;
        if (buffer.sputn(block, n) != n)
            return false;
        count -= n;
    }
    return true;
}

#if GINT_DETAIL_EXCEPTIONS_ENABLED
inline void set_stream_badbit(std::ostream & out) noexcept
{
    if (out.bad())
        return;
    // Preserve the original exception, including with the old ABI failure
    // type thrown by libstdc++ on GCC 5/6 with the new ABI (PR66145).
    try
    {
        out.setstate(std::ios_base::badbit);
    }
    catch (...)
    {
    }
}

#    if defined(__GLIBCXX__)
// A pthread cancellation is a foreign exception. GCC's null reference check
// misdiagnoses its ABI catch binding even though the reference is never used.
#        if !defined(__clang__) && __GNUC__ >= 8
__attribute__((no_sanitize("null")))
#        elif !defined(__clang__) && __GNUC__ >= 5
__attribute__((no_sanitize_undefined))
#        endif
inline void
rethrow_stream_cancellation()
{
    try
    {
        throw;
    }
    catch (__cxxabiv1::__forced_unwind &)
    {
        throw;
    }
    catch (...)
    {
    }
}
#    endif
#endif

inline std::ostream & write_formatted_string(std::ostream & out, const char * text, std::streamsize size)
{
    const std::streamsize width = out.width(0);

#if GINT_DETAIL_EXCEPTIONS_ENABLED
    if (!out.good())
    {
        // Preserve the standard library's sentry behavior on entry to a failed stream.
        const std::ostream::sentry sentry(out);
        return out;
    }

    try
    {
#endif
        std::ostream::sentry sentry(out);
        if (!sentry)
            return out;

        const std::streamsize padding = width > size ? width - size : 0;
        const std::streamsize before = padding ? stream_padding_offset(text, size, out.flags() & std::ios_base::adjustfield) : 0;
        std::streambuf & buffer = *out.rdbuf();
        if ((before && buffer.sputn(text, before) != before) || (padding && !write_stream_padding(buffer, padding, out.fill()))
            || (before != size && buffer.sputn(text + before, size - before) != size - before))
            out.setstate(std::ios_base::badbit);
#if GINT_DETAIL_EXCEPTIONS_ENABLED
    }
    catch (...)
    {
        set_stream_badbit(out);
        if (out.exceptions() & std::ios_base::badbit)
            throw;
#    if defined(__GLIBCXX__)
        rethrow_stream_cancellation();
#    endif
    }
#endif
    return out;
}

template <unsigned D>
GINT_FORCE_INLINE uint64_t format_digit_group(uint32_t word, bool uppercase) noexcept
{
    constexpr uint64_t ones = UINT64_C(0x0101010101010101);
    if (D == 1)
        return '0' * ones + (((word & 255) * UINT64_C(0x8040201008040201) >> 7) & ones);
    constexpr uint64_t mask4 = ((UINT64_C(1) << (4 * D)) - 1) * UINT64_C(0x0000000100000001);
    constexpr uint64_t mask2 = ((UINT64_C(1) << (2 * D)) - 1) * UINT64_C(0x0001000100010001);
    constexpr uint64_t mask = ((1u << D) - 1) * ones;
    uint64_t lanes = word & ((UINT64_C(1) << (8 * D)) - 1);
    lanes = (lanes | (lanes << (4 * (8 - D)))) & mask4;
    lanes = (lanes | (lanes << (2 * (8 - D)))) & mask2;
    lanes = (lanes | (lanes << (8 - D))) & mask;
    if (D == 4)
        lanes += (((lanes + 6 * ones) >> 4) & ones) * ((uppercase ? 'A' : 'a') - '0' - 10);
    return __builtin_bswap64(lanes + '0' * ones);
}

template <size_t Bits, unsigned D, typename Storage>
inline char * write_bit_groups(char * end, const Storage & value, size_t high, bool uppercase) noexcept
{
    // The caller provides at least Bits bytes. Write complete groups of
    // eight and return the first significant digit, skipping any padding.
    const size_t count = high / D + 1;
    if (count <= 8)
    {
        const uint64_t digits = format_digit_group<D>(static_cast<uint32_t>(value.limb(0)), uppercase);
        std::memcpy(end - 8, &digits, 8);
        return end - count;
    }
    unsigned char bytes[Bits / 8 + 3];
    std::memcpy(bytes, &value, Bits / 8);
    std::memset(bytes + Bits / 8, 0, 3);
    for (size_t i = 0; i < count; i += 8)
    {
        uint32_t word;
        std::memcpy(&word, bytes + i / 8 * D, sizeof(word));
        const uint64_t digits = format_digit_group<D>(word, uppercase);
        std::memcpy(end - i - 8, &digits, 8);
    }
    return end - count;
}

template <size_t Bits, typename Signed>
inline char * write_base(char * end, const integer<Bits, Signed> & value, unsigned base, bool uppercase) noexcept
{
    if (base == 10)
        return write_decimal(end, value);

    const int high_bit = value.highest_bit();
    if (high_bit < 0)
    {
        *--end = '0';
        return end;
    }

    if (base == 16)
        return write_bit_groups<Bits, 4>(end, value.storage_, high_bit, uppercase);
    if (base == 8)
        return write_bit_groups<Bits, 3>(end, value.storage_, high_bit, false);
    return write_bit_groups<Bits, 1>(end, value.storage_, high_bit, false);
}

template <size_t Bits, typename Signed>
inline std::string to_base_string(const integer<Bits, Signed> & value, unsigned base, bool uppercase)
{
    char buffer[Bits];
    char * const end = buffer + sizeof(buffer);
    return std::string(write_base(end, value, base, uppercase), end);
}

template <unsigned D>
GINT_FORCE_INLINE uint32_t parse_digit_group(const char * p)
{
    constexpr uint64_t ones = UINT64_C(0x0101010101010101);
    constexpr uint64_t high = 128 * ones;
    constexpr uint64_t mask = ((1u << D) - 1) * ones;
    uint64_t bytes;
    std::memcpy(&bytes, p, 8);
    if (D == 4)
    {
        const uint64_t folded = bytes | 32 * ones;
        const uint64_t numeric = (bytes + (128 - '0') * ones) & ~(bytes + (127 - '9') * ones);
        const uint64_t letters = (folded + (128 - 'a') * ones) & ~(folded + (127 - 'f') * ones);
        if ((bytes | ~(numeric | letters)) & high)
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        bytes = (bytes & mask) + ((bytes >> 6) & ones) * 9;
    }
    else if ((bytes & ~mask) != '0' * ones)
        GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));

    if (D == 1)
        return static_cast<uint32_t>(((bytes & ones) * UINT64_C(0x8040201008040201)) >> 56);

    // Pack pairs of digits, then groups of four. The first input byte
    // supplies the most significant digit in the result.
    constexpr uint64_t mask2 = ((1u << (2 * D)) - 1) * UINT64_C(0x0001000100010001);
    constexpr uint64_t mask4 = ((1u << (4 * D)) - 1) * UINT64_C(0x0000000100000001);
    if (D != 4)
        bytes &= mask;
    const uint64_t pairs = ((bytes << D) | (bytes >> 8)) & mask2;
    const uint64_t groups = ((pairs << (2 * D)) | (pairs >> 16)) & mask4;
    return (static_cast<uint32_t>(groups) << (4 * D)) | static_cast<uint32_t>(groups >> 32);
}

template <unsigned D, size_t Bits, typename Signed>
GINT_FORCE_INLINE integer<Bits, Signed> parse_power_of_two_range(const char * begin, const char * end, bool negative)
{
    using Int = integer<Bits, Signed>;
    if (end - begin < 8)
    {
        // Every digit must fit in D bits. Accumulate out-of-range bits
        // so short strings only need one validation branch.
        uint32_t tail = 0, invalid = 0;
        while (begin != end)
        {
            const char c = *begin++;
            const unsigned digit = D == 4 ? string_digit_value(c) : unsigned(c) - '0';
            invalid |= digit;
            tail = (tail << D) | digit;
        }
        if (invalid >= (1u << D))
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        return Int(negative ? -int64_t(tail) : int64_t(tail));
    }
    if (end - begin <= 16)
    {
        const uint64_t lo = parse_digit_group<D>(end - 8);
        const size_t extra = end - begin - 8;
        const uint64_t word = extra ? (uint64_t(parse_digit_group<D>(begin)) << (D * extra)) | lo : lo;
        return Int(negative ? -__int128(word) : __int128(word));
    }
    unsigned char bytes[Bits / 8 + 7] = {};
    size_t offset = 0;
    while (end - begin > 16)
    {
        end -= 16;
        const uint64_t group = (uint64_t(parse_digit_group<D>(end)) << (8 * D)) | parse_digit_group<D>(end + 8);
        if (offset < Bits / 8)
            std::memcpy(bytes + offset, &group, sizeof(group));
        offset += 2 * D;
    }
    const uint64_t tail = end - begin <= 8
        ? parse_digit_group<D>(begin) >> (D * (8 - (end - begin)))
        : (uint64_t(parse_digit_group<D>(begin)) << (D * (end - begin - 8))) | parse_digit_group<D>(end - 8);
    if (offset < Bits / 8)
        std::memcpy(bytes + offset, &tail, sizeof(tail));
    Int result;
    std::memcpy(static_cast<void *>(&result.storage_), bytes, Bits / 8);
    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> parse_string_range(const char * begin, const char * end, unsigned base)
{
    if (begin == end)
        GINT_THROW(std::invalid_argument("gint::from_string empty string"));

    const char * pos = begin;
    bool negative = false;
    if (*pos == '+' || *pos == '-')
    {
        negative = *pos == '-';
        ++pos;
        if (pos == end)
            GINT_THROW(std::invalid_argument("gint::from_string sign without digits"));
    }

    detect_parse_base(end, pos, base);
    if (pos == end)
        GINT_THROW(std::invalid_argument("gint::from_string prefix without digits"));

    using Int = integer<Bits, Signed>;

    // Validate every digit even when the upper groups wrap out of the result.
    if (base == 2)
        return parse_power_of_two_range<1, Bits, Signed>(pos, end, negative);
    if (base == 8)
        return parse_power_of_two_range<3, Bits, Signed>(pos, end, negative);
    if (base == 16)
        return parse_power_of_two_range<4, Bits, Signed>(pos, end, negative);

    // Keep digit packing and chunked multiplication in separate code-generation units.
    if (base == 10)
        return Int::parse_decimal_range(pos, end, negative);
    return Int::parse_multiply_add_range(pos, end, base, negative);
}

GINT_FORCE_INLINE uint64_t parse_decimal_chunk(const char *& cursor, size_t count)
{
    uint64_t chunk = 0;
    // Each lane holds two, then four digits. The first non-digit sets a high bit.
    while (count >= 8)
    {
        uint64_t word;
        std::memcpy(&word, cursor, 8);
        cursor += 8;
        count -= 8;
        const uint64_t digits = word - UINT64_C(0x3030303030303030);
        if (GINT_UNLIKELY(((word + UINT64_C(0x4646464646464646)) | digits) & UINT64_C(0x8080808080808080)))
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        const uint64_t pairs = digits * 10 + (digits >> 8);
        constexpr uint64_t mask = UINT64_C(0x000000ff000000ff);
        const uint64_t even = (pairs & mask) * ((UINT64_C(1000000) << 32) + 100);
        const uint64_t odd = ((pairs >> 16) & mask) * ((UINT64_C(10000) << 32) + 1);
        chunk = chunk * 100000000 + ((even + odd) >> 32);
    }
    for (size_t i = 0; i < count; ++i)
    {
        const unsigned digit = static_cast<unsigned>(static_cast<unsigned char>(*cursor++)) - static_cast<unsigned>('0');
        if (digit >= 10u)
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        chunk = chunk * 10u + digit;
    }
    return chunk;
}
} // namespace detail

template <size_t Bits, typename Signed>
GINT_X86_GCC_OUTLINE integer<Bits, Signed> integer<Bits, Signed>::parse_decimal_range(const char * cursor, const char * end, bool negative)
{
    constexpr limb_type decimal_chunk_base = UINT64_C(10000000000000000000);
    constexpr size_t decimal_chunk_digits = 19u;

    const size_t digits_left = static_cast<size_t>(end - cursor);
    if (digits_left <= decimal_chunk_digits)
    {
        const integer value(detail::parse_decimal_chunk(cursor, digits_left));
        return negative ? -value : value;
    }
    const size_t first_digits = 1u + (digits_left - 1u) % decimal_chunk_digits;
    const limb_type first = detail::parse_decimal_chunk(cursor, first_digits);

    integer result;
    result.storage_.set_limb(0, first);
    size_t used = first != 0 ? 1u : 0u;
    while (cursor != end)
    {
        const limb_type chunk = detail::parse_decimal_chunk(cursor, decimal_chunk_digits);
        mul_add_limb(result.storage_, decimal_chunk_base, chunk, used);
    }
    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
GINT_NOINLINE integer<Bits, Signed>
integer<Bits, Signed>::parse_multiply_add_range(const char * pos, const char * end, unsigned base, bool negative)
{
    const limb_type max_limb = std::numeric_limits<limb_type>::max();
    limb_type chunk_base = 1;
    size_t chunk_digits = 0;
    while (chunk_base <= max_limb / base)
    {
        chunk_base *= base;
        ++chunk_digits;
    }

    integer result;
    bool first_chunk = true;
    size_t used = limbs;
    size_t digits_left = static_cast<size_t>(end - pos);
    size_t current_chunk_digits = digits_left % chunk_digits;
    if (current_chunk_digits == 0)
        current_chunk_digits = chunk_digits;

    while (digits_left != 0)
    {
        limb_type chunk = 0;
        for (size_t i = 0; i < current_chunk_digits; ++i, ++pos)
        {
            const unsigned digit = detail::string_digit_value(*pos);
            if (digit >= base)
                GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
            chunk = chunk * base + digit;
        }
        if (first_chunk)
        {
            result = chunk;
            first_chunk = false;
        }
        else
        {
            mul_add_limb(result.storage_, chunk_base, chunk, used);
        }
        digits_left -= current_chunk_digits;
        current_chunk_digits = chunk_digits;
    }

    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> from_string(const std::string & text, unsigned base)
{
    return detail::parse_string_range<Bits, Signed>(text.data(), text.data() + text.size(), base);
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> from_string(const char * text, unsigned base)
{
    if (!text)
        GINT_THROW(std::invalid_argument("gint::from_string null string"));
    return detail::parse_string_range<Bits, Signed>(text, text + std::strlen(text), base);
}

template <typename Int>
inline Int from_string(const std::string & text, unsigned base)
{
    return from_string<Int::bits, typename Int::signed_tag>(text, base);
}

template <typename Int>
inline Int from_string(const char * text, unsigned base)
{
    return from_string<Int::bits, typename Int::signed_tag>(text, base);
}

template <size_t Bits, typename Signed>
inline std::ostream & operator<<(std::ostream & out, const integer<Bits, Signed> & value)
{
    const auto flags = out.flags();
    const auto field = flags & std::ios_base::basefield;
    const bool upper = (flags & std::ios_base::uppercase) != 0;
    const unsigned base = field == std::ios_base::hex ? 16u : field == std::ios_base::oct ? 8u : 10u;
    char buffer[Bits / 3 + 10];
    char * const end = buffer + sizeof(buffer);
    char * pos = detail::write_base(end, value, base, upper);
    if (base == 10)
    {
        if ((flags & std::ios_base::showpos) && *pos != '-')
            *--pos = '+';
    }
    else if ((flags & std::ios_base::showbase) && *pos != '0')
    {
        if (base == 16)
            *--pos = upper ? 'X' : 'x';
        *--pos = '0';
    }
    return detail::write_formatted_string(out, pos, end - pos);
} // LCOV_EXCL_LINE

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint

// Optional fmt integration.

// Optional fmt formatter, built on the shared integer-to-text conversion helpers.

#ifdef GINT_ENABLE_FMT
#    include <algorithm>
#    include <locale>
#    include <fmt/format.h>

namespace fmt
{
template <size_t Bits, typename Signed>
struct formatter<gint::integer<Bits, Signed>>
{
    char fill[4] = {' ', 0, 0, 0};
    unsigned fill_size = 1;
    char align = '>';
    bool explicit_align = false;
    char sign = 0;
    bool alternate = false;
    unsigned width = 0;
    int dynamic_width_arg_id = -1;
    basic_string_view<char> dynamic_width_arg_name;
    bool dynamic_width_is_named = false;
    bool localized = false;
    char presentation = 0;
#    if FMT_VERSION >= 100000 && (!defined(FMT_USE_LOCALE) || FMT_USE_LOCALE)
    basic_string_view<char> localized_specs;
#    endif

    static FMT_CONSTEXPR bool is_name_start(char ch) { return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_'; }

    static FMT_CONSTEXPR bool is_name_char(char ch) { return is_name_start(ch) || (ch >= '0' && ch <= '9'); }

    template <typename Iterator>
    static FMT_CONSTEXPR unsigned parse_decimal(Iterator & it, Iterator end, unsigned value)
    {
        while (it != end && *it >= '0' && *it <= '9')
        {
            const unsigned digit = static_cast<unsigned>(*it - '0');
            if (value > (static_cast<unsigned>((std::numeric_limits<int>::max)()) - digit) / 10u)
                GINT_THROW(fmt::format_error("number is too big"));
            value = value * 10u + digit;
            ++it;
        }
        return value;
    }

    static FMT_CONSTEXPR unsigned utf8_fill_size(const char * it, const char * end)
    {
        const unsigned char lead = static_cast<unsigned char>(*it);
        if (lead < 0x80)
            return 1;
        if (lead < 0xc2 || lead > 0xf4)
            return 0;

        const unsigned size = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        if (end - it < size)
            return 0;
        for (unsigned i = 1; i < size; ++i)
        {
            const unsigned char unit = static_cast<unsigned char>(it[i]);
            if (unit < 0x80 || unit > 0xbf)
                return 0;
        }

        // These second-byte bounds exclude overlong encodings, surrogates, and values above U+10FFFF.
        const unsigned char second = static_cast<unsigned char>(it[1]);
        if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second > 0x9f) || (lead == 0xf0 && second < 0x90)
            || (lead == 0xf4 && second > 0x8f))
            return 0;
        return size;
    }

    template <typename OutputIt>
    OutputIt write_fill(OutputIt out, size_t count) const
    {
        if (fill_size == 1)
        {
            // fmt 11.0.0's appender does not provide a standard iterator category.
            for (size_t i = 0; i < count; ++i)
                *out++ = fill[0];
            return out;
        }
        for (size_t i = 0; i < count; ++i)
            out = std::copy_n(fill, fill_size, out);
        return out;
    }

    template <typename ParseContext>
    FMT_CONSTEXPR auto parse(ParseContext & ctx) -> typename ParseContext::iterator
    {
        auto it = ctx.begin();
        const auto end = ctx.end();
        if (it == end || *it == '}')
            return it;

        const unsigned code_units = utf8_fill_size(it, end);
        if (code_units == 0)
            GINT_THROW(fmt::format_error("invalid fill character"));
        const auto next = it + code_units;
        if (next != end && (*next == '<' || *next == '>' || *next == '^'))
        {
            if (*it == '{' || *it == '}')
                GINT_THROW(fmt::format_error("invalid fill character"));
            fill_size = code_units;
            for (unsigned i = 0; i < fill_size; ++i, ++it)
                fill[i] = *it;
            align = *next;
            explicit_align = true;
            it = next;
            ++it;
        }
        else if (*it == '<' || *it == '>' || *it == '^')
        {
            align = *it;
            explicit_align = true;
            ++it;
        }

        if (it != end && (*it == '+' || *it == '-' || *it == ' '))
        {
            if (std::is_same<Signed, unsigned>::value)
                GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
            sign = *it;
            ++it;
        }

        if (it != end && *it == '#')
        {
            alternate = true;
            ++it;
        }

        if (it != end && *it == '0')
        {
            if (align == '>' && !explicit_align)
            {
                align = '=';
                fill[0] = '0';
                fill_size = 1;
            }
#    if FMT_VERSION < 100000
            else
            {
                // fmt 9 overwrites only the first code unit, retaining fill size.
                fill[0] = '0';
            }
#    endif
            ++it;
#    if FMT_VERSION >= 100000
            if (it != end && *it == '0')
                GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
#    endif
        }

        if (it != end && *it == '{')
        {
            ++it;
            if (it != end && *it == '}')
            {
                dynamic_width_arg_id = ctx.next_arg_id();
#    if FMT_VERSION >= 90100
                ctx.check_dynamic_spec(dynamic_width_arg_id);
#    endif
                ++it;
            }
            else if (it != end && is_name_start(*it))
            {
                const auto name_begin = it;
                ++it;
                while (it != end && is_name_char(*it))
                    ++it;
                if (it == end || *it != '}')
                    GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
                dynamic_width_arg_name = basic_string_view<char>(&*name_begin, static_cast<size_t>(it - name_begin));
                dynamic_width_is_named = true;
                ctx.check_arg_id(dynamic_width_arg_name);
                ++it;
            }
            else
            {
                if (it != end && *it == '0' && it + 1 != end && it[1] != '}')
                    GINT_THROW(fmt::format_error("invalid argument index"));
                const auto id_begin = it;
                const int arg_id = static_cast<int>(parse_decimal(it, end, 0));
                if (it == id_begin || it == end || *it != '}')
                    GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
                ctx.check_arg_id(arg_id);
#    if FMT_VERSION >= 90100
                ctx.check_dynamic_spec(arg_id);
#    endif
                dynamic_width_arg_id = arg_id;
                ++it;
            }
        }
        else
        {
#    if FMT_VERSION < 100000
            const auto width_begin = it;
#    endif
            width = parse_decimal(it, end, width);
#    if FMT_VERSION < 100000
            // fmt 9 limits the width field's digits after consuming the zero flag.
            if (it - width_begin > std::numeric_limits<int>::digits10 + 1)
                GINT_THROW(fmt::format_error("number is too big"));
#    endif
        }

        if (it != end && *it == 'L')
        {
            localized = true;
            ++it;
        }

        if (it != end && *it != '}')
        {
            presentation = *it;
            if (presentation != 'd' && presentation != 'x' && presentation != 'X' && presentation != 'o' && presentation != 'b'
                && presentation != 'B' && presentation != 'c')
                GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
            ++it;
        }

        if (it != end && *it != '}')
            GINT_THROW(fmt::format_error("invalid format specifier for gint::integer"));
#    if FMT_VERSION >= 100000 && (!defined(FMT_USE_LOCALE) || FMT_USE_LOCALE)
        if (localized)
            localized_specs = basic_string_view<char>(ctx.begin(), static_cast<size_t>(it - ctx.begin()));
#    endif
        return it;
    }

    struct dynamic_width_visitor
    {
        unsigned operator()(int value) const { return from_signed(value); }
        unsigned operator()(long value) const { return from_signed(value); }
        unsigned operator()(long long value) const { return from_signed(value); }
        unsigned operator()(unsigned value) const { return checked_width(value); }
        unsigned operator()(unsigned long value) const { return checked_width(value); }
        unsigned operator()(unsigned long long value) const { return checked_width(value); }

#    if FMT_USE_INT128
        unsigned operator()(__int128 value) const { return from_signed(value); }
        unsigned operator()(unsigned __int128 value) const { return checked_width(value); }
#    endif

        template <typename T>
        unsigned operator()(const T &) const
        {
            GINT_THROW(fmt::format_error("width is not integer"));
        }

    private:
        template <typename T>
        static unsigned from_signed(T value)
        {
            if (value < 0)
                GINT_THROW(fmt::format_error("negative width"));
            return checked_width(value);
        }

        template <typename T>
        static unsigned checked_width(T value)
        {
            if (value > static_cast<T>((std::numeric_limits<int>::max)()))
                GINT_THROW(fmt::format_error("width is too large"));
            return static_cast<unsigned>(value);
        }
    };

    // fmt 11.0.0 provides only a non-const basic_format_arg::visit().
    template <typename FormatArg>
    static unsigned visit_dynamic_width_arg(FormatArg arg)
    {
#    if FMT_VERSION >= 110000
        return arg.visit(dynamic_width_visitor{});
#    else
        return fmt::visit_format_arg(dynamic_width_visitor{}, arg);
#    endif
    }

    template <typename LocaleRef>
    static char * apply_locale_grouping(char * first, char *& end, LocaleRef loc)
    {
#    if !defined(FMT_USE_LOCALE) || FMT_USE_LOCALE
        const std::locale locale = loc.template get<std::locale>();
        const std::numpunct<char> & punct = std::use_facet<std::numpunct<char>>(locale);
        const std::string grouping = punct.grouping();
        if (grouping.empty() || end - first < 2)
            return first;

        const char separator = punct.thousands_sep();
        // Each separator consumes at least one digit. Keep the unread prefix
        // intact by shifting the right edge by the maximum number of digits.
        char * from = end;
        end += Bits;
        char * pos = end;
        size_t i = 0;
        for (;;)
        {
            const int n = grouping[i];
            if (n <= 0 || n == (std::numeric_limits<char>::max)() || n >= from - first)
                return std::copy_backward(first, from, pos);
            pos = std::copy_backward(from - n, from, pos);
            from -= n;
            *--pos = separator;
            if (i + 1 < grouping.size())
                ++i;
        }
#    else
        (void)end;
        (void)loc;
        return first;
#    endif
    }

#    if FMT_VERSION >= 100000 && (!defined(FMT_USE_LOCALE) || FMT_USE_LOCALE)
    template <typename Native, typename FormatContext>
    auto format_native(Native value, unsigned resolved_width, FormatContext & ctx) const -> typename FormatContext::iterator
    {
        // Reuse fmt's integer specs for the facet, including a signed gint's sign
        // flag when its positive value needs an unsigned native representation.
        fmt::detail::dynamic_format_specs<char> specs;
        fmt::format_parse_context parse_ctx(localized_specs);
        fmt::detail::parse_format_specs(parse_ctx.begin(), parse_ctx.end(), specs, parse_ctx, fmt::detail::type::long_long_type);
        specs.width = static_cast<int>(resolved_width);
        auto out = ctx.out();
        auto && buffer = fmt::detail::get_buffer<char>(out);
        fmt::detail::write<char>(fmt::appender(buffer), value, specs, ctx.locale());
        return fmt::detail::get_iterator(buffer, out);
    }
#    endif

    template <typename FormatContext>
    auto format(const gint::integer<Bits, Signed> & value, FormatContext & ctx) const -> typename FormatContext::iterator
    {
        using Int = gint::integer<Bits, Signed>;
        unsigned base = 10;
        bool uppercase = false;
        if (presentation == 'x' || presentation == 'X')
        {
            base = 16;
            uppercase = (presentation == 'X');
        }
        else if (presentation == 'o')
        {
            base = 8;
        }
        else if (presentation == 'b' || presentation == 'B')
        {
            base = 2;
            uppercase = (presentation == 'B');
        }

        const bool negative = std::is_same<Signed, signed>::value && value < Int(0);
        unsigned resolved_width = width;
        if (dynamic_width_arg_id >= 0)
            resolved_width = visit_dynamic_width_arg(ctx.arg(dynamic_width_arg_id));
        else if (dynamic_width_is_named)
            resolved_width = visit_dynamic_width_arg(ctx.arg(dynamic_width_arg_name));
        const bool use_localized_digits = localized && presentation != 'c';
#    if FMT_VERSION >= 100000 && (!defined(FMT_USE_LOCALE) || FMT_USE_LOCALE)
        // fmt before 10.2 renders localized nondecimal integers in decimal.
        if (use_localized_digits && (FMT_VERSION >= 100200 || base == 10)
            && std::has_facet<fmt::format_facet<std::locale>>(ctx.locale().template get<std::locale>()))
        {
#        if FMT_USE_INT128
            using NativeSigned = __int128;
            using NativeUnsigned = unsigned __int128;
#        else
            using NativeSigned = long long;
            using NativeUnsigned = unsigned long long;
#        endif
            const auto signed_value = static_cast<NativeSigned>(value);
            if (std::is_same<Signed, signed>::value && (signed_value < 0) == negative && Int(signed_value) == value)
                return format_native(signed_value, resolved_width, ctx);
            const auto unsigned_value = static_cast<NativeUnsigned>(value);
            if (!negative && Int(unsigned_value) == value)
                return format_native(unsigned_value, resolved_width, ctx);
        }
#    endif
        char buffer[2 * Bits + 3];
        char * end = buffer + Bits + 3;
        char * digits = end;
        if (presentation == 'c')
            *--digits = static_cast<char>(static_cast<unsigned char>(negative ? -value : value));
        else
        {
            if (base == 10)
                digits = gint::detail::write_decimal(end, value) + negative;
            else
                digits = gint::detail::write_base(end, negative ? -value : value, base, uppercase);
            if (use_localized_digits)
                digits = apply_locale_grouping(digits, end, ctx.locale());
        }

        char * pos = digits;
        if (presentation != 'c')
        {
            if (alternate && (base == 16 || base == 2))
            {
                *--pos = presentation;
                *--pos = '0';
            }
            else if (alternate && base == 8 && *digits != '0')
                *--pos = '0';
            if (negative || sign == '+' || sign == ' ')
                *--pos = negative ? '-' : sign;
        }

        const size_t size = static_cast<size_t>(end - pos);
        if (resolved_width <= size)
            return formatter<string_view>().format(string_view(pos, size), ctx);
        const size_t padding = resolved_width - size;
        const char effective_align = (presentation == 'c' && !explicit_align && align == '>') ? '<' : align;
        const size_t left = effective_align == '<' ? 0 : effective_align == '^' ? padding / 2 : padding;
        char * const split = effective_align == '=' && !use_localized_digits ? digits : pos;
        if (fill_size == 1 && left <= static_cast<size_t>(pos - buffer)
            && padding - left <= static_cast<size_t>(buffer + sizeof(buffer) - end))
        {
            std::memmove(pos - left, pos, static_cast<size_t>(split - pos));
            std::fill_n(split - left, left, fill[0]);
            std::fill_n(end, padding - left, fill[0]);
            return formatter<string_view>().format(string_view(pos - left, resolved_width), ctx);
        }
        auto out = std::copy(pos, split, ctx.out());
        out = write_fill(out, left);
        out = std::copy(split, end, out);
        return write_fill(out, padding - left);
    } // LCOV_EXCL_LINE
};
} // namespace fmt
#endif

// Clean up private macros after all definitions.
// Keep private implementation macros inside the complete gint header.
#undef GINT_UNLIKELY
#undef GINT_LIKELY
#undef GINT_THROW
#undef GINT_DETAIL_EXCEPTIONS_ENABLED
#undef GINT_DETAIL_DIVZERO_CHECKS
#undef GINT_ZERO_CHECK
#undef GINT_DIVZERO_CHECK
#undef GINT_MODZERO_CHECK
#undef GINT_CONSTEXPR14
#undef GINT_FORCE_INLINE
#undef GINT_NOINLINE
#undef GINT_HIDDEN_VISIBILITY
#undef GINT_RESTRICT
#undef GINT_DETAIL_HAS_BUILTIN
#undef GINT_HAS_IS_CONSTANT_EVALUATED
#undef GINT_ARCH_AARCH64
#undef GINT_ARCH_X86_64
#undef GINT_DETAIL_CLANG_FRONTEND
#undef GINT_DETAIL_X86_64_GCC
#undef GINT_DETAIL_X86_64_CLANG
#undef GINT_DETAIL_X86_64_FLAG_OUTPUTS
#undef GINT_DETAIL_X86_64_CARRY_INTRINSICS
#undef GINT_DETAIL_AARCH64_GCC
#undef GINT_DETAIL_AARCH64_CLANG
#undef GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
#undef GINT_X86_GCC_OUTLINE
#undef GINT_DETAIL_GCC_TUNED_POLICY
#undef GINT_DETAIL_CLANG_TUNED_POLICY
#undef GINT_DETAIL_AARCH64_ASM_POLICY
#undef GINT_DETAIL_CONFIG_NAMESPACE_I
#undef GINT_DETAIL_CONFIG_NAMESPACE_II
#undef GINT_DETAIL_CONFIG_NAMESPACE
