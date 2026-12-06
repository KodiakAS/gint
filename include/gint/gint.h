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

#if defined(__apple_build_version__)
#    define GINT_DETAIL_APPLE_CLANG 1
#else
#    define GINT_DETAIL_APPLE_CLANG 0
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

#if GINT_DETAIL_CLANG_FRONTEND
#    define GINT_CLANG_NOINLINE __attribute__((noinline))
#else
#    define GINT_CLANG_NOINLINE
#endif

#define GINT_NOINLINE __attribute__((noinline))
#define GINT_COLD __attribute__((cold))
#define GINT_HIDDEN_VISIBILITY __attribute__((visibility("hidden")))

#define GINT_RESTRICT __restrict

// Internal fast-path index and validation contract:
// - Add/Sub: x86 carry/borrow intrinsics, AArch64 limb asm, and AArch64
//   addcll/subcll builtins. Recheck Add/CarryChain64 and Sub/BorrowChain64.
// - Mul: Mul4 small-operand, x86/GCC U64xU64, and wide single-limb paths.
//   Recheck Mul/ plus Div/Mod neighbors that consume quotient products.
// - Shift: AArch64/GCC unsigned wide shift and signed int128 right shift.
//   Recheck Shift/LeftVariable with Add/Sub neighbors.
// - Div/Mod: positive-limb, int128, two-limb divisor, quotient multiply,
//   and large-direct remainder paths. Recheck Div/ and Mod/ together.
#if GINT_DETAIL_X86_64_GCC
#    define GINT_WIDE_SHIFT_INLINE inline GINT_NOINLINE GINT_COLD
#    define GINT_WIDE_PARSE_INLINE inline GINT_NOINLINE
#else
#    define GINT_WIDE_SHIFT_INLINE GINT_FORCE_INLINE
#    define GINT_WIDE_PARSE_INLINE GINT_FORCE_INLINE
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
integer<Bits, Signed> parse_power_of_two_range(const char * begin, const char * end);

template <size_t Bits>
struct storage_count
{
    static_assert(Bits >= 64, "Bits must be at least 64");
    static_assert(Bits <= 1024, "Bits must be at most 1024");
    static_assert((Bits & (Bits - 1)) == 0, "Bits must be a power of two");
    static constexpr size_t value = Bits / 64;
};

template <size_t Bits, bool NeedsLimit = (Bits < 256)>
struct signed_promotion_limit;

template <size_t Bits>
struct signed_promotion_limit<Bits, true>
{
    static constexpr unsigned __int128 value() noexcept { return static_cast<unsigned __int128>(1) << (Bits - 1); }
};

template <size_t Bits>
struct signed_promotion_limit<Bits, false>
{
    static constexpr unsigned __int128 value() noexcept { return 0; }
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

// These custom type traits extend std::is_integral / std::is_signed / std::is_unsigned
// to support the GCC-specific built-in types __int128 and unsigned __int128 in
// strict -std=c++11 mode.
template <typename T>
struct is_integral : std::is_integral<T>
{
};

template <>
struct is_integral<__int128> : std::true_type
{
};

template <>
struct is_integral<unsigned __int128> : std::true_type
{
};

template <typename T>
struct is_signed : std::is_signed<T>
{
};

template <>
struct is_signed<__int128> : std::true_type
{
};

template <>
struct is_signed<unsigned __int128> : std::false_type
{
};

template <typename T>
struct is_unsigned : std::is_unsigned<T>
{
};

template <>
struct is_unsigned<__int128> : std::false_type
{
};

template <>
struct is_unsigned<unsigned __int128> : std::true_type
{
};

GINT_CONSTEXPR14 GINT_FORCE_INLINE void store_u128(uint64_t * data, unsigned __int128 value) noexcept
{
    data[0] = static_cast<uint64_t>(value);
    data[1] = static_cast<uint64_t>(value >> 64);
}

template <size_t I>
struct limbs_equal
{
    template <typename Int>
    static constexpr bool eval(const Int & lhs, const Int & rhs) noexcept
    {
        return lhs.limb(I) == rhs.limb(I) && limbs_equal<I - 1>::eval(lhs, rhs);
    }
};

template <>
struct limbs_equal<0>
{
    template <typename Int>
    static constexpr bool eval(const Int & lhs, const Int & rhs) noexcept
    {
        return lhs.limb(0) == rhs.limb(0);
    }
};

GINT_FORCE_INLINE bool limbs_equal_runtime_1024(const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    if (lhs[15] != rhs[15])
        return false;

    uint64_t difference = 0;
    for (size_t i = 0; i < 15; ++i)
        difference |= lhs[i] ^ rhs[i];
    return difference == 0;
}
// Compute the high 128 bits of a 128x128->256 multiplication using
// 64x64 partial products. Inlines well on GCC/Clang and maps to umulh
// on AArch64 and efficient MUL+SHRD sequences on x86_64.
inline unsigned __int128 mulhi_u128(unsigned __int128 a, unsigned __int128 b) noexcept
{
    const unsigned __int128 a0 = static_cast<uint64_t>(a);
    const unsigned __int128 a1 = a >> 64;
    const unsigned __int128 b0 = static_cast<uint64_t>(b);
    const unsigned __int128 b1 = b >> 64;
    const unsigned __int128 t0 = a0 * b0;
    const unsigned __int128 t1 = a0 * b1;
    const unsigned __int128 t2 = a1 * b0;
    const unsigned __int128 t3 = a1 * b1;
    const unsigned __int128 mid = (t0 >> 64) + static_cast<uint64_t>(t1) + static_cast<uint64_t>(t2);
    return t3 + (t1 >> 64) + (t2 >> 64) + (mid >> 64);
}

// Fast high-half multiply for division reciprocal paths where the middle
// accumulation is proven not to wrap modulo 2^128. Use mulhi_u128 for the
// general 128x128->256 high-half contract.
inline unsigned __int128 mulhi_u128_no_middle_wrap(unsigned __int128 a, unsigned __int128 b) noexcept
{
    const unsigned __int128 a0 = static_cast<uint64_t>(a);
    const unsigned __int128 a1 = a >> 64;
    const unsigned __int128 b0 = static_cast<uint64_t>(b);
    const unsigned __int128 b1 = b >> 64;
    const unsigned __int128 t0 = a0 * b0;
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
    __asm__("div{q %[divisor]| %[divisor]}" : "+a"(low), "+d"(remainder) : [divisor] "r"(divisor) : "cc");
    return low;
}
#endif

// Add two 64-bit unsigned values and accumulate carry count (0 or 1) into c.
// Returns the 64-bit sum; c is incremented if overflow occurs.
inline uint64_t addc64(uint64_t a, uint64_t b, uint64_t & c) noexcept
{
    uint64_t s = a + b;
    c += (s < a);
    return s;
}

template <size_t L>
GINT_CONSTEXPR14 inline void add_limbs_copy_scalar(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < L; ++i)
    {
        unsigned __int128 sum = static_cast<unsigned __int128>(lhs[i]) + rhs[i] + carry;
        dst[i] = static_cast<uint64_t>(sum);
        carry = sum >> 64;
    }
}

// With no builtin in C++14 or later, the scalar path also serves runtime calls.
GINT_FORCE_INLINE constexpr bool use_constexpr_limb_path() noexcept
{
#if __cplusplus < 201402L
    return false;
#elif GINT_HAS_IS_CONSTANT_EVALUATED
    return __builtin_is_constant_evaluated();
#else
    return true;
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
GINT_FORCE_INLINE void add_sub_limbs_copy_runtime(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    limb_carry_type carry = 0;
    for (size_t i = 0; i < L; ++i)
        dst[i] = Subtract ? sub_with_borrow(lhs[i], rhs[i], carry) : add_with_carry(lhs[i], rhs[i], carry);
}

template <size_t L>
GINT_FORCE_INLINE void add_limbs_copy_runtime(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    add_sub_limbs_copy_runtime<L, false>(dst, lhs, rhs);
}

template <>
GINT_FORCE_INLINE void add_limbs_copy_runtime<1>(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    dst[0] = lhs[0] + rhs[0];
}

template <>
GINT_FORCE_INLINE void add_limbs_copy_runtime<4>(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
#if GINT_DETAIL_X86_64_CLANG && GINT_DETAIL_X86_64_CARRY_INTRINSICS
    unsigned long long r0;
    unsigned long long r1;
    unsigned long long r2;
    unsigned long long r3;
    unsigned char c = _addcarry_u64(0, static_cast<unsigned long long>(lhs[0]), static_cast<unsigned long long>(rhs[0]), &r0);
    c = _addcarry_u64(c, static_cast<unsigned long long>(lhs[1]), static_cast<unsigned long long>(rhs[1]), &r1);
    c = _addcarry_u64(c, static_cast<unsigned long long>(lhs[2]), static_cast<unsigned long long>(rhs[2]), &r2);
    _addcarry_u64(c, static_cast<unsigned long long>(lhs[3]), static_cast<unsigned long long>(rhs[3]), &r3);
    dst[0] = static_cast<uint64_t>(r0);
    dst[1] = static_cast<uint64_t>(r1);
    dst[2] = static_cast<uint64_t>(r2);
    dst[3] = static_cast<uint64_t>(r3);
    return;
#elif GINT_ARCH_AARCH64 && GINT_ENABLE_AARCH64_LIMB_ASM
    __asm__ __volatile__("ldp x8, x9, [%[lhs]]\n\t"
                         "ldp x10, x11, [%[lhs], #16]\n\t"
                         "ldp x12, x13, [%[rhs]]\n\t"
                         "ldp x14, x15, [%[rhs], #16]\n\t"
                         "adds x8, x8, x12\n\t"
                         "adcs x9, x9, x13\n\t"
                         "adcs x10, x10, x14\n\t"
                         "adc  x11, x11, x15\n\t"
                         "stp x8, x9, [%[dst]]\n\t"
                         "stp x10, x11, [%[dst], #16]"
                         :
                         : [dst] "r"(dst), [lhs] "r"(lhs), [rhs] "r"(rhs)
                         : "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "cc", "memory");
    return;
#endif
    using u128 = unsigned __int128;
    const u128 lo_a = (u128(lhs[1]) << 64) | lhs[0];
    const u128 lo_b = (u128(rhs[1]) << 64) | rhs[0];
    const u128 hi_a = (u128(lhs[3]) << 64) | lhs[2];
    const u128 hi_b = (u128(rhs[3]) << 64) | rhs[2];

    const u128 lo_sum = lo_a + lo_b;
    const u128 carry = lo_sum < lo_a;
    const u128 hi_sum = hi_a + hi_b + carry;

    dst[0] = static_cast<uint64_t>(lo_sum);
    dst[1] = static_cast<uint64_t>(lo_sum >> 64);
    dst[2] = static_cast<uint64_t>(hi_sum);
    dst[3] = static_cast<uint64_t>(hi_sum >> 64);
}

template <size_t L>
GINT_CONSTEXPR14 inline void add_limbs_copy(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    if (use_constexpr_limb_path())
        add_limbs_copy_scalar<L>(dst, lhs, rhs);
    else
        add_limbs_copy_runtime<L>(dst, lhs, rhs);
}

template <size_t L>
GINT_CONSTEXPR14 inline void add_limbs(uint64_t * lhs, const uint64_t * rhs) noexcept
{
    add_limbs_copy<L>(lhs, lhs, rhs);
}

template <size_t L>
GINT_CONSTEXPR14 inline void sub_limbs_copy_scalar(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    unsigned __int128 borrow = 0;
    for (size_t i = 0; i < L; ++i)
    {
        unsigned __int128 lhs_i = lhs[i];
        unsigned __int128 subtrahend = static_cast<unsigned __int128>(rhs[i]) + borrow;
        dst[i] = static_cast<uint64_t>(lhs_i - subtrahend);
        borrow = lhs_i < subtrahend;
    }
}

template <size_t L>
GINT_FORCE_INLINE void sub_limbs_copy_runtime(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    add_sub_limbs_copy_runtime<L, true>(dst, lhs, rhs);
}

template <>
GINT_FORCE_INLINE void sub_limbs_copy_runtime<4>(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
#if GINT_DETAIL_X86_64_CARRY_INTRINSICS
    unsigned long long r0;
    unsigned long long r1;
    unsigned long long r2;
    unsigned long long r3;
    unsigned char b = _subborrow_u64(0, static_cast<unsigned long long>(lhs[0]), static_cast<unsigned long long>(rhs[0]), &r0);
    b = _subborrow_u64(b, static_cast<unsigned long long>(lhs[1]), static_cast<unsigned long long>(rhs[1]), &r1);
    b = _subborrow_u64(b, static_cast<unsigned long long>(lhs[2]), static_cast<unsigned long long>(rhs[2]), &r2);
    _subborrow_u64(b, static_cast<unsigned long long>(lhs[3]), static_cast<unsigned long long>(rhs[3]), &r3);
    dst[0] = static_cast<uint64_t>(r0);
    dst[1] = static_cast<uint64_t>(r1);
    dst[2] = static_cast<uint64_t>(r2);
    dst[3] = static_cast<uint64_t>(r3);
    return;
#elif GINT_ARCH_AARCH64 && GINT_ENABLE_AARCH64_LIMB_ASM
    __asm__ __volatile__("ldp x8, x9, [%[lhs]]\n\t"
                         "ldp x10, x11, [%[lhs], #16]\n\t"
                         "ldp x12, x13, [%[rhs]]\n\t"
                         "ldp x14, x15, [%[rhs], #16]\n\t"
                         "subs x8, x8, x12\n\t"
                         "sbcs x9, x9, x13\n\t"
                         "sbcs x10, x10, x14\n\t"
                         "sbc  x11, x11, x15\n\t"
                         "stp x8, x9, [%[dst]]\n\t"
                         "stp x10, x11, [%[dst], #16]"
                         :
                         : [dst] "r"(dst), [lhs] "r"(lhs), [rhs] "r"(rhs)
                         : "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "cc", "memory");
    return;
#endif
    using u128 = unsigned __int128;
    const u128 lo_a = (u128(lhs[1]) << 64) | lhs[0];
    const u128 lo_b = (u128(rhs[1]) << 64) | rhs[0];
    const u128 hi_a = (u128(lhs[3]) << 64) | lhs[2];
    const u128 hi_b = (u128(rhs[3]) << 64) | rhs[2];

    const u128 lo_diff = lo_a - lo_b;
    const u128 borrow = lo_a < lo_b;
    const u128 hi_diff = hi_a - hi_b - borrow;

    dst[0] = static_cast<uint64_t>(lo_diff);
    dst[1] = static_cast<uint64_t>(lo_diff >> 64);
    dst[2] = static_cast<uint64_t>(hi_diff);
    dst[3] = static_cast<uint64_t>(hi_diff >> 64);
}

template <size_t L>
GINT_CONSTEXPR14 inline void sub_limbs_copy(uint64_t * dst, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    if (use_constexpr_limb_path())
        sub_limbs_copy_scalar<L>(dst, lhs, rhs);
    else
        sub_limbs_copy_runtime<L>(dst, lhs, rhs);
}

template <size_t L>
GINT_CONSTEXPR14 inline void sub_limbs(uint64_t * lhs, const uint64_t * rhs) noexcept
{
    sub_limbs_copy<L>(lhs, lhs, rhs);
}

template <size_t L>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_and_limbs(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    for (size_t i = 0; i < L; ++i)
        dst[i] = lhs[i] & rhs[i];
}

template <>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_and_limbs<4>(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    dst[0] = lhs[0] & rhs[0];
    dst[1] = lhs[1] & rhs[1];
    dst[2] = lhs[2] & rhs[2];
    dst[3] = lhs[3] & rhs[3];
}

template <size_t L>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_or_limbs(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    for (size_t i = 0; i < L; ++i)
        dst[i] = lhs[i] | rhs[i];
}

template <>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_or_limbs<4>(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    dst[0] = lhs[0] | rhs[0];
    dst[1] = lhs[1] | rhs[1];
    dst[2] = lhs[2] | rhs[2];
    dst[3] = lhs[3] | rhs[3];
}

template <size_t L>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_xor_limbs(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    for (size_t i = 0; i < L; ++i)
        dst[i] = lhs[i] ^ rhs[i];
}

template <>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bit_xor_limbs<4>(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    dst[0] = lhs[0] ^ rhs[0];
    dst[1] = lhs[1] ^ rhs[1];
    dst[2] = lhs[2] ^ rhs[2];
    dst[3] = lhs[3] ^ rhs[3];
}

enum class bitwise_op
{
    bit_not,
    bit_and,
    bit_or,
    bit_xor
};

template <bitwise_op Op, size_t N>
GINT_CONSTEXPR14 GINT_FORCE_INLINE void
bitwise_limbs(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    if (Op == bitwise_op::bit_and)
        bit_and_limbs<N>(dst, lhs, rhs);
    else if (Op == bitwise_op::bit_or)
        bit_or_limbs<N>(dst, lhs, rhs);
    else
        bit_xor_limbs<N>(dst, lhs, rhs);
}

GINT_FORCE_INLINE void mul_limbs4_by_limb(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, uint64_t rhs) noexcept
{
    using u128 = unsigned __int128;
    u128 cur = u128(lhs[0]) * rhs;
    res[0] = static_cast<uint64_t>(cur);
    cur = u128(lhs[1]) * rhs + (cur >> 64);
    res[1] = static_cast<uint64_t>(cur);
    cur = u128(lhs[2]) * rhs + (cur >> 64);
    res[2] = static_cast<uint64_t>(cur);
    cur = u128(lhs[3]) * rhs + (cur >> 64);
    res[3] = static_cast<uint64_t>(cur);
}

GINT_FORCE_INLINE void
mul_limbs4_by_2limb(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, uint64_t rhs0, uint64_t rhs1) noexcept
{
    using u128 = unsigned __int128;

    const u128 p00 = u128(lhs[0]) * rhs0;
    res[0] = static_cast<uint64_t>(p00);
    u128 carry = p00 >> 64;

    {
        const u128 p10 = u128(lhs[1]) * rhs0;
        const u128 p01 = u128(lhs[0]) * rhs1;
        uint64_t c = 0;
        uint64_t lo = addc64(static_cast<uint64_t>(carry), static_cast<uint64_t>(p10), c);
        lo = addc64(lo, static_cast<uint64_t>(p01), c);
        res[1] = lo;
        carry = (carry >> 64) + (p10 >> 64) + (p01 >> 64) + c;
    }

    {
        const u128 p20 = u128(lhs[2]) * rhs0;
        const u128 p11 = u128(lhs[1]) * rhs1;
        uint64_t c = 0;
        uint64_t lo = addc64(static_cast<uint64_t>(carry), static_cast<uint64_t>(p20), c);
        lo = addc64(lo, static_cast<uint64_t>(p11), c);
        res[2] = lo;
        carry = (carry >> 64) + (p20 >> 64) + (p11 >> 64) + c;
    }

    {
        const u128 p30 = u128(lhs[3]) * rhs0;
        const u128 p21 = u128(lhs[2]) * rhs1;
        uint64_t c = 0;
        uint64_t lo = addc64(static_cast<uint64_t>(carry), static_cast<uint64_t>(p30), c);
        lo = addc64(lo, static_cast<uint64_t>(p21), c);
        res[3] = lo;
    }
}

GINT_CONSTEXPR14 GINT_FORCE_INLINE void
sub_limbs4_by_limb(uint64_t * GINT_RESTRICT dst, const uint64_t * GINT_RESTRICT lhs, uint64_t rhs) noexcept
{
    const uint64_t r0 = lhs[0] - rhs;
    uint64_t borrow = lhs[0] < rhs;
    const uint64_t r1 = lhs[1] - borrow;
    borrow = borrow && lhs[1] == 0;
    const uint64_t r2 = lhs[2] - borrow;
    borrow = borrow && lhs[2] == 0;
    const uint64_t r3 = lhs[3] - borrow;
    dst[0] = r0;
    dst[1] = r1;
    dst[2] = r2;
    dst[3] = r3;
}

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

template <size_t L, bool Subtract>
GINT_FORCE_INLINE void scalar_add_sub_runtime(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    scalar_add_sub_loop<L, Subtract>(dst, lhs, rhs);
}

#if GINT_ARCH_AARCH64 && GINT_ENABLE_AARCH64_LIMB_ASM
// Early-clobber keeps LDP outputs separate from the source pointer and scalar input.

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<4, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "adds %0, %0, %[rhs]\n\t"
            "adcs %1, %1, xzr\n\t"
            "adcs %2, %2, xzr\n\t"
            "adc  %3, %3, xzr\n\t"
            : "=&r"(dst[0]), "=&r"(dst[1]), "=&r"(dst[2]), "=&r"(dst[3])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[4]>(lhs))
            : "cc");
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<4, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "subs %0, %0, %[rhs]\n\t"
            "sbcs %1, %1, xzr\n\t"
            "sbcs %2, %2, xzr\n\t"
            "sbc  %3, %3, xzr\n\t"
            : "=&r"(dst[0]), "=&r"(dst[1]), "=&r"(dst[2]), "=&r"(dst[3])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[4]>(lhs))
            : "cc");
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<8, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "ldp  %4, %5, [%[src], #32]\n\t"
            "ldp  %6, %7, [%[src], #48]\n\t"
            "adds %0, %0, %[rhs]\n\t"
            "adcs %1, %1, xzr\n\t"
            "adcs %2, %2, xzr\n\t"
            "adcs %3, %3, xzr\n\t"
            "adcs %4, %4, xzr\n\t"
            "adcs %5, %5, xzr\n\t"
            "adcs %6, %6, xzr\n\t"
            "adc  %7, %7, xzr\n\t"
            : "=&r"(dst[0]), "=&r"(dst[1]), "=&r"(dst[2]), "=&r"(dst[3]), "=&r"(dst[4]), "=&r"(dst[5]), "=&r"(dst[6]), "=&r"(dst[7])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[8]>(lhs))
            : "cc");
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<8, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "ldp  %4, %5, [%[src], #32]\n\t"
            "ldp  %6, %7, [%[src], #48]\n\t"
            "subs %0, %0, %[rhs]\n\t"
            "sbcs %1, %1, xzr\n\t"
            "sbcs %2, %2, xzr\n\t"
            "sbcs %3, %3, xzr\n\t"
            "sbcs %4, %4, xzr\n\t"
            "sbcs %5, %5, xzr\n\t"
            "sbcs %6, %6, xzr\n\t"
            "sbc  %7, %7, xzr\n\t"
            : "=&r"(dst[0]), "=&r"(dst[1]), "=&r"(dst[2]), "=&r"(dst[3]), "=&r"(dst[4]), "=&r"(dst[5]), "=&r"(dst[6]), "=&r"(dst[7])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[8]>(lhs))
            : "cc");
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<16, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "ldp  %4, %5, [%[src], #32]\n\t"
            "ldp  %6, %7, [%[src], #48]\n\t"
            "ldp  %8, %9, [%[src], #64]\n\t"
            "ldp  %10, %11, [%[src], #80]\n\t"
            "ldp  %12, %13, [%[src], #96]\n\t"
            "ldp  %14, %15, [%[src], #112]\n\t"
            "adds %0, %0, %[rhs]\n\t"
            "adcs %1, %1, xzr\n\t"
            "adcs %2, %2, xzr\n\t"
            "adcs %3, %3, xzr\n\t"
            "adcs %4, %4, xzr\n\t"
            "adcs %5, %5, xzr\n\t"
            "adcs %6, %6, xzr\n\t"
            "adcs %7, %7, xzr\n\t"
            "adcs %8, %8, xzr\n\t"
            "adcs %9, %9, xzr\n\t"
            "adcs %10, %10, xzr\n\t"
            "adcs %11, %11, xzr\n\t"
            "adcs %12, %12, xzr\n\t"
            "adcs %13, %13, xzr\n\t"
            "adcs %14, %14, xzr\n\t"
            "adc  %15, %15, xzr\n\t"
            : "=&r"(dst[0]),
              "=&r"(dst[1]),
              "=&r"(dst[2]),
              "=&r"(dst[3]),
              "=&r"(dst[4]),
              "=&r"(dst[5]),
              "=&r"(dst[6]),
              "=&r"(dst[7]),
              "=&r"(dst[8]),
              "=&r"(dst[9]),
              "=&r"(dst[10]),
              "=&r"(dst[11]),
              "=&r"(dst[12]),
              "=&r"(dst[13]),
              "=&r"(dst[14]),
              "=&r"(dst[15])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[16]>(lhs))
            : "cc");
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<16, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    __asm__("ldp  %0, %1, [%[src], #0]\n\t"
            "ldp  %2, %3, [%[src], #16]\n\t"
            "ldp  %4, %5, [%[src], #32]\n\t"
            "ldp  %6, %7, [%[src], #48]\n\t"
            "ldp  %8, %9, [%[src], #64]\n\t"
            "ldp  %10, %11, [%[src], #80]\n\t"
            "ldp  %12, %13, [%[src], #96]\n\t"
            "ldp  %14, %15, [%[src], #112]\n\t"
            "subs %0, %0, %[rhs]\n\t"
            "sbcs %1, %1, xzr\n\t"
            "sbcs %2, %2, xzr\n\t"
            "sbcs %3, %3, xzr\n\t"
            "sbcs %4, %4, xzr\n\t"
            "sbcs %5, %5, xzr\n\t"
            "sbcs %6, %6, xzr\n\t"
            "sbcs %7, %7, xzr\n\t"
            "sbcs %8, %8, xzr\n\t"
            "sbcs %9, %9, xzr\n\t"
            "sbcs %10, %10, xzr\n\t"
            "sbcs %11, %11, xzr\n\t"
            "sbcs %12, %12, xzr\n\t"
            "sbcs %13, %13, xzr\n\t"
            "sbcs %14, %14, xzr\n\t"
            "sbc  %15, %15, xzr\n\t"
            : "=&r"(dst[0]),
              "=&r"(dst[1]),
              "=&r"(dst[2]),
              "=&r"(dst[3]),
              "=&r"(dst[4]),
              "=&r"(dst[5]),
              "=&r"(dst[6]),
              "=&r"(dst[7]),
              "=&r"(dst[8]),
              "=&r"(dst[9]),
              "=&r"(dst[10]),
              "=&r"(dst[11]),
              "=&r"(dst[12]),
              "=&r"(dst[13]),
              "=&r"(dst[14]),
              "=&r"(dst[15])
            : [src] "r"(lhs), [rhs] "r"(rhs), "m"(*reinterpret_cast<const uint64_t(*)[16]>(lhs))
            : "cc");
}

#elif GINT_DETAIL_X86_64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ >= 5
template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<4, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    __asm__("{addq %[rhs], %0|add %0, %[rhs]}\n\t"
            "{adcq $0, %1|adc %1, 0}\n\t"
            "{adcq $0, %2|adc %2, 0}\n\t"
            "{adcq $0, %3|adc %3, 0}\n\t"
            : "+&r"(word0), "+&r"(word1), "+&r"(word2), "+&r"(word3)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<4, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    __asm__("{subq %[rhs], %0|sub %0, %[rhs]}\n\t"
            "{sbbq $0, %1|sbb %1, 0}\n\t"
            "{sbbq $0, %2|sbb %2, 0}\n\t"
            "{sbbq $0, %3|sbb %3, 0}\n\t"
            : "+&r"(word0), "+&r"(word1), "+&r"(word2), "+&r"(word3)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<8, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    uint64_t word4 = lhs[4];
    uint64_t word5 = lhs[5];
    uint64_t word6 = lhs[6];
    uint64_t word7 = lhs[7];
    __asm__("{addq %[rhs], %0|add %0, %[rhs]}\n\t"
            "{adcq $0, %1|adc %1, 0}\n\t"
            "{adcq $0, %2|adc %2, 0}\n\t"
            "{adcq $0, %3|adc %3, 0}\n\t"
            "{adcq $0, %4|adc %4, 0}\n\t"
            "{adcq $0, %5|adc %5, 0}\n\t"
            "{adcq $0, %6|adc %6, 0}\n\t"
            "{adcq $0, %7|adc %7, 0}\n\t"
            : "+&r"(word0), "+&r"(word1), "+&r"(word2), "+&r"(word3), "+&r"(word4), "+&r"(word5), "+&r"(word6), "+&r"(word7)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
    dst[4] = word4;
    dst[5] = word5;
    dst[6] = word6;
    dst[7] = word7;
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<8, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    uint64_t word4 = lhs[4];
    uint64_t word5 = lhs[5];
    uint64_t word6 = lhs[6];
    uint64_t word7 = lhs[7];
    __asm__("{subq %[rhs], %0|sub %0, %[rhs]}\n\t"
            "{sbbq $0, %1|sbb %1, 0}\n\t"
            "{sbbq $0, %2|sbb %2, 0}\n\t"
            "{sbbq $0, %3|sbb %3, 0}\n\t"
            "{sbbq $0, %4|sbb %4, 0}\n\t"
            "{sbbq $0, %5|sbb %5, 0}\n\t"
            "{sbbq $0, %6|sbb %6, 0}\n\t"
            "{sbbq $0, %7|sbb %7, 0}\n\t"
            : "+&r"(word0), "+&r"(word1), "+&r"(word2), "+&r"(word3), "+&r"(word4), "+&r"(word5), "+&r"(word6), "+&r"(word7)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
    dst[4] = word4;
    dst[5] = word5;
    dst[6] = word6;
    dst[7] = word7;
}

// Split into two eight-limb chains to fit in GPRs. SETC saves CF as 0 or 1.
// Adding 255 with ADDB restores CF for the second ADC or SBB chain.

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<16, false>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint8_t carry;
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    uint64_t word4 = lhs[4];
    uint64_t word5 = lhs[5];
    uint64_t word6 = lhs[6];
    uint64_t word7 = lhs[7];
    __asm__("{addq %[rhs], %0|add %0, %[rhs]}\n\t"
            "{adcq $0, %1|adc %1, 0}\n\t"
            "{adcq $0, %2|adc %2, 0}\n\t"
            "{adcq $0, %3|adc %3, 0}\n\t"
            "{adcq $0, %4|adc %4, 0}\n\t"
            "{adcq $0, %5|adc %5, 0}\n\t"
            "{adcq $0, %6|adc %6, 0}\n\t"
            "{adcq $0, %7|adc %7, 0}\n\t"
            "setc %[carry]"
            : "+&r"(word0),
              "+&r"(word1),
              "+&r"(word2),
              "+&r"(word3),
              "+&r"(word4),
              "+&r"(word5),
              "+&r"(word6),
              "+&r"(word7),
              [carry] "=q"(carry)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
    dst[4] = word4;
    dst[5] = word5;
    dst[6] = word6;
    dst[7] = word7;

    word0 = lhs[8];
    word1 = lhs[9];
    word2 = lhs[10];
    word3 = lhs[11];
    word4 = lhs[12];
    word5 = lhs[13];
    word6 = lhs[14];
    word7 = lhs[15];
    __asm__("{addb $-1, %[carry]|add %[carry], -1}\n\t"
            "{adcq $0, %0|adc %0, 0}\n\t"
            "{adcq $0, %1|adc %1, 0}\n\t"
            "{adcq $0, %2|adc %2, 0}\n\t"
            "{adcq $0, %3|adc %3, 0}\n\t"
            "{adcq $0, %4|adc %4, 0}\n\t"
            "{adcq $0, %5|adc %5, 0}\n\t"
            "{adcq $0, %6|adc %6, 0}\n\t"
            "{adcq $0, %7|adc %7, 0}\n\t"
            : "+&r"(word0),
              "+&r"(word1),
              "+&r"(word2),
              "+&r"(word3),
              "+&r"(word4),
              "+&r"(word5),
              "+&r"(word6),
              "+&r"(word7),
              [carry] "+&q"(carry)
            :
            : "cc");
    dst[8] = word0;
    dst[9] = word1;
    dst[10] = word2;
    dst[11] = word3;
    dst[12] = word4;
    dst[13] = word5;
    dst[14] = word6;
    dst[15] = word7;
}

template <>
GINT_FORCE_INLINE void scalar_add_sub_runtime<16, true>(uint64_t * dst, const uint64_t * lhs, uint64_t rhs) noexcept
{
    uint8_t carry;
    uint64_t word0 = lhs[0];
    uint64_t word1 = lhs[1];
    uint64_t word2 = lhs[2];
    uint64_t word3 = lhs[3];
    uint64_t word4 = lhs[4];
    uint64_t word5 = lhs[5];
    uint64_t word6 = lhs[6];
    uint64_t word7 = lhs[7];
    __asm__("{subq %[rhs], %0|sub %0, %[rhs]}\n\t"
            "{sbbq $0, %1|sbb %1, 0}\n\t"
            "{sbbq $0, %2|sbb %2, 0}\n\t"
            "{sbbq $0, %3|sbb %3, 0}\n\t"
            "{sbbq $0, %4|sbb %4, 0}\n\t"
            "{sbbq $0, %5|sbb %5, 0}\n\t"
            "{sbbq $0, %6|sbb %6, 0}\n\t"
            "{sbbq $0, %7|sbb %7, 0}\n\t"
            "setc %[carry]"
            : "+&r"(word0),
              "+&r"(word1),
              "+&r"(word2),
              "+&r"(word3),
              "+&r"(word4),
              "+&r"(word5),
              "+&r"(word6),
              "+&r"(word7),
              [carry] "=q"(carry)
            : [rhs] "r"(rhs)
            : "cc");
    dst[0] = word0;
    dst[1] = word1;
    dst[2] = word2;
    dst[3] = word3;
    dst[4] = word4;
    dst[5] = word5;
    dst[6] = word6;
    dst[7] = word7;

    word0 = lhs[8];
    word1 = lhs[9];
    word2 = lhs[10];
    word3 = lhs[11];
    word4 = lhs[12];
    word5 = lhs[13];
    word6 = lhs[14];
    word7 = lhs[15];
    __asm__("{addb $-1, %[carry]|add %[carry], -1}\n\t"
            "{sbbq $0, %0|sbb %0, 0}\n\t"
            "{sbbq $0, %1|sbb %1, 0}\n\t"
            "{sbbq $0, %2|sbb %2, 0}\n\t"
            "{sbbq $0, %3|sbb %3, 0}\n\t"
            "{sbbq $0, %4|sbb %4, 0}\n\t"
            "{sbbq $0, %5|sbb %5, 0}\n\t"
            "{sbbq $0, %6|sbb %6, 0}\n\t"
            "{sbbq $0, %7|sbb %7, 0}\n\t"
            : "+&r"(word0),
              "+&r"(word1),
              "+&r"(word2),
              "+&r"(word3),
              "+&r"(word4),
              "+&r"(word5),
              "+&r"(word6),
              "+&r"(word7),
              [carry] "+&q"(carry)
            :
            : "cc");
    dst[8] = word0;
    dst[9] = word1;
    dst[10] = word2;
    dst[11] = word3;
    dst[12] = word4;
    dst[13] = word5;
    dst[14] = word6;
    dst[15] = word7;
}
#endif

template <size_t L>
constexpr bool use_limb_sub_for_small_rhs() noexcept
{
    return L == 4 && GINT_DETAIL_X86_64_GCC;
}

GINT_FORCE_INLINE
bool mul_limbs4_try_small_operand(
    uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
#if GINT_GCC_TUNED_PATHS && !GINT_ARCH_X86_64
    using u128 = unsigned __int128;
    if ((rhs[1] | rhs[2] | rhs[3]) == 0)
    {
        if ((lhs[1] | lhs[2] | lhs[3]) == 0)
        {
            u128 p = u128(lhs[0]) * rhs[0];
            res[0] = static_cast<uint64_t>(p);
            res[1] = static_cast<uint64_t>(p >> 64);
            res[2] = 0;
            res[3] = 0;
        }
        else
        {
            mul_limbs4_by_limb(res, lhs, rhs[0]);
        }
        return true;
    }
    if ((lhs[1] | lhs[2] | lhs[3]) == 0)
    {
        mul_limbs4_by_limb(res, rhs, lhs[0]);
        return true;
    }
    if ((lhs[2] | lhs[3] | rhs[2] | rhs[3]) == 0)
    {
        const u128 a0 = lhs[0];
        const u128 a1 = lhs[1];
        const u128 b0 = rhs[0];
        const u128 b1 = rhs[1];

        u128 p00 = a0 * b0;
        u128 p01 = a0 * b1;
        u128 p10 = a1 * b0;
        u128 p11 = a1 * b1;

        res[0] = static_cast<uint64_t>(p00);
        u128 sum = (p00 >> 64) + static_cast<uint64_t>(p01) + static_cast<uint64_t>(p10);
        res[1] = static_cast<uint64_t>(sum);
        u128 carry = sum >> 64;

        u128 high = p11;
        high += (p01 >> 64);
        high += (p10 >> 64);
        high += carry;

        res[2] = static_cast<uint64_t>(high);
        res[3] = static_cast<uint64_t>(high >> 64);
        return true;
    }
#else
    (void)res;
    (void)lhs;
    (void)rhs;
#endif
    return false;
}

#if GINT_DETAIL_X86_64_GCC
inline GINT_NOINLINE GINT_COLD void mul_limbs4_u64(uint64_t * GINT_RESTRICT res, uint64_t lhs, uint64_t rhs) noexcept
{
    const unsigned __int128 p = static_cast<unsigned __int128>(lhs) * rhs;
    res[0] = static_cast<uint64_t>(p);
    res[1] = static_cast<uint64_t>(p >> 64);
    res[2] = 0;
    res[3] = 0;
}
#endif

// Perform fixed-width multiplication using the generic schoolbook method.
// Only the low L limbs are retained.
template <size_t L>
GINT_FORCE_INLINE void mul_limbs(uint64_t * res, const uint64_t * lhs, const uint64_t * rhs) noexcept
{
    // Generic O(n^2) schoolbook multiplication.
    for (size_t i = 0; i < L; ++i)
    {
        unsigned __int128 carry = 0;
        for (size_t j = 0; j + i < L; ++j)
        {
            unsigned __int128 cur = static_cast<unsigned __int128>(res[i + j]) + static_cast<unsigned __int128>(lhs[i]) * rhs[j] + carry;
            res[i + j] = static_cast<uint64_t>(cur);
            carry = cur >> 64;
        }
    }
}

GINT_FORCE_INLINE void
mul_limbs4_general(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    using u128 = unsigned __int128;
#if GINT_ARCH_X86_64
    const u128 a01 = (u128(lhs[1]) << 64) | lhs[0];
    const u128 a23 = (u128(lhs[3]) << 64) | lhs[2];
    const u128 a0 = lhs[0];
    const u128 a1 = lhs[1];

    const u128 b01 = (u128(rhs[1]) << 64) | rhs[0];
    const u128 b23 = (u128(rhs[3]) << 64) | rhs[2];
    const uint64_t b0 = rhs[0];
    const uint64_t b1 = rhs[1];

    u128 r23 = a23 * b01 + a01 * b23 + a1 * b1;
    const u128 r01 = a0 * b0;
    u128 r12 = (r01 >> 64) + (r23 << 64);
    u128 r12_x = a1 * b0;

    res[0] = static_cast<uint64_t>(r01);
    res[3] = static_cast<uint64_t>(r23 >> 64);

    const u128 r12_y = a0 * b1;
    r12_x += r12_y;
    if (r12_x < r12_y)
        ++res[3];

    r12 += r12_x;
    if (r12 < r12_x)
        ++res[3];

    res[1] = static_cast<uint64_t>(r12);
    res[2] = static_cast<uint64_t>(r12 >> 64);
#else
    const uint64_t a0 = lhs[0], a1 = lhs[1], a2 = lhs[2], a3 = lhs[3];
    const uint64_t b0 = rhs[0], b1 = rhs[1], b2 = rhs[2], b3 = rhs[3];

    u128 carry = 0;

    {
        u128 p00 = u128(a0) * b0;
        u128 lo_acc = u128(static_cast<uint64_t>(carry)) + static_cast<uint64_t>(p00);
        uint64_t lo = static_cast<uint64_t>(lo_acc);
        u128 hi_acc = (carry >> 64) + (p00 >> 64) + (lo_acc >> 64);
        res[0] = lo;
        carry = hi_acc;
    }

    {
        u128 p01 = u128(a0) * b1;
        u128 p10 = u128(a1) * b0;
        uint64_t c = 0;
        uint64_t lo = detail::addc64(static_cast<uint64_t>(carry), static_cast<uint64_t>(p01), c);
        lo = detail::addc64(lo, static_cast<uint64_t>(p10), c);
        u128 hi_acc = (carry >> 64) + (p01 >> 64) + (p10 >> 64) + c;
        res[1] = lo;
        carry = hi_acc;
    }

    {
        u128 p02 = u128(a0) * b2;
        u128 p11 = u128(a1) * b1;
        u128 p20 = u128(a2) * b0;
        uint64_t c = 0;
        uint64_t lo = detail::addc64(static_cast<uint64_t>(carry), static_cast<uint64_t>(p02), c);
        lo = detail::addc64(lo, static_cast<uint64_t>(p11), c);
        lo = detail::addc64(lo, static_cast<uint64_t>(p20), c);
        u128 hi_acc = (carry >> 64) + (p02 >> 64) + (p11 >> 64) + (p20 >> 64) + c;
        res[2] = lo;
        carry = hi_acc;
    }

    {
        u128 p03 = u128(a0) * b3;
        u128 p12 = u128(a1) * b2;
        u128 p21 = u128(a2) * b1;
        u128 p30 = u128(a3) * b0;
        u128 lo_add = u128(static_cast<uint64_t>(p03)) + static_cast<uint64_t>(p12);
        lo_add += static_cast<uint64_t>(p21);
        lo_add += static_cast<uint64_t>(p30);
        u128 lo_acc = u128(static_cast<uint64_t>(carry)) + lo_add;
        res[3] = static_cast<uint64_t>(lo_acc);
    }
#endif
}

template <>
GINT_FORCE_INLINE void
mul_limbs<4>(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
#if GINT_DETAIL_X86_64_GCC
    if (GINT_LIKELY((lhs[3] | rhs[3]) == 0 && (lhs[2] | rhs[2] | lhs[1] | rhs[1]) == 0))
    {
        mul_limbs4_u64(res, lhs[0], rhs[0]);
        return;
    }
#endif
#if GINT_GCC_TUNED_PATHS && !GINT_ARCH_X86_64
    const bool lhs_above_128 = (lhs[2] | lhs[3]) != 0;
    const bool rhs_above_128 = (rhs[2] | rhs[3]) != 0;
    if (GINT_LIKELY(lhs_above_128 && rhs_above_128))
    {
        mul_limbs4_general(res, lhs, rhs);
        return;
    }
    if (mul_limbs4_try_small_operand(res, lhs, rhs))
        return;
#endif
    mul_limbs4_general(res, lhs, rhs);
}

template <size_t L>
GINT_NOINLINE bool
mul_try_single_limb_operand(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept;

template <size_t L>
GINT_FORCE_INLINE void
mul_limbs_schoolbook_result(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    for (size_t i = 0; i < L; ++i)
        res[i] = 0;
    mul_limbs<L>(res, lhs, rhs);
}

template <size_t L>
GINT_FORCE_INLINE void
mul_limbs_result(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
#if !GINT_DETAIL_X86_64_GCC
    if (L > 4 && GINT_UNLIKELY(lhs[L - 1] == 0 || rhs[L - 1] == 0) && mul_try_single_limb_operand<L>(res, lhs, rhs))
        return;
#endif
    mul_limbs_schoolbook_result<L>(res, lhs, rhs);
}

template <>
GINT_FORCE_INLINE void
mul_limbs_result<4>(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    mul_limbs<4>(res, lhs, rhs);
}

template <size_t L>
GINT_FORCE_INLINE bool limbs_zero_above(const uint64_t * data, size_t first) noexcept
{
    if (data[L - 1] != 0)
        return false;
    for (size_t i = first; i < L; ++i)
        if (data[i] != 0)
            return false;
    return true;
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
GINT_FORCE_INLINE void mul_limbs_by_limb_result(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, uint64_t rhs) noexcept
{
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < L; ++i)
    {
        unsigned __int128 cur = static_cast<unsigned __int128>(lhs[i]) * rhs + carry;
        res[i] = static_cast<uint64_t>(cur);
        carry = cur >> 64;
    }
}

template <size_t L>
GINT_NOINLINE bool
mul_try_single_limb_operand(uint64_t * GINT_RESTRICT res, const uint64_t * GINT_RESTRICT lhs, const uint64_t * GINT_RESTRICT rhs) noexcept
{
    if (GINT_UNLIKELY((lhs[L - 1] | rhs[L - 1]) == 0))
    {
        uint64_t high_or = 0;
        for (size_t i = 1; i < L; ++i)
            high_or |= lhs[i] | rhs[i];
        if (high_or == 0)
        {
            mul_single_limb_product<L>(res, lhs[0], rhs[0]);
            return true;
        }
    }
    if (limbs_zero_above<L>(rhs, 1))
    {
        if (limbs_zero_above<L>(lhs, 1))
            mul_single_limb_product<L>(res, lhs[0], rhs[0]);
        else
            mul_limbs_by_limb_result<L>(res, lhs, rhs[0]);
        return true;
    }
    if (limbs_zero_above<L>(lhs, 1))
    {
        mul_limbs_by_limb_result<L>(res, rhs, lhs[0]);
        return true;
    }
    return false;
}

template <size_t L>
inline void mul_limb(uint64_t * lhs, uint64_t rhs) noexcept
{
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < L; ++i)
    {
        unsigned __int128 cur = static_cast<unsigned __int128>(lhs[i]) * rhs + carry;
        lhs[i] = static_cast<uint64_t>(cur);
        carry = cur >> 64;
    }
}

#if GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
GINT_FORCE_INLINE void mul_limbs4_by_u64_in_place(uint64_t * lhs, uint64_t rhs) noexcept
{
    using u128 = unsigned __int128;
    const u128 p0 = u128(lhs[0]) * rhs;
    const u128 p1 = u128(lhs[1]) * rhs;
    const u128 p2 = u128(lhs[2]) * rhs;
    // Add the aligned product halves with a single carry chain.
    const uint64_t low[] = {static_cast<uint64_t>(p1), static_cast<uint64_t>(p2), lhs[3] * rhs};
    const uint64_t high[] = {static_cast<uint64_t>(p0 >> 64), static_cast<uint64_t>(p1 >> 64), static_cast<uint64_t>(p2 >> 64)};
    lhs[0] = static_cast<uint64_t>(p0);
    add_limbs_copy_runtime<3>(lhs + 1, low, high);
}
#endif

template <>
GINT_FORCE_INLINE void mul_limb<4>(uint64_t * lhs, uint64_t rhs) noexcept
{
    using u128 = unsigned __int128;
    u128 cur = u128(lhs[0]) * rhs;
    lhs[0] = static_cast<uint64_t>(cur);
    cur = u128(lhs[1]) * rhs + (cur >> 64);
    lhs[1] = static_cast<uint64_t>(cur);
    cur = u128(lhs[2]) * rhs + (cur >> 64);
    lhs[2] = static_cast<uint64_t>(cur);
    cur = u128(lhs[3]) * rhs + (cur >> 64);
    lhs[3] = static_cast<uint64_t>(cur);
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
std::string to_base_string(const integer<Bits, Signed> & value, unsigned base, bool uppercase);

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
        // Build the 128-bit two's complement representation of v (sign-extended
        // to 128 bits if T is signed), then perform a logical right shift. This
        // avoids implementation-defined behavior of shifting negative signed values.
        // Bound the shift even for sign-fill limbs where the branch is discarded.
        typedef __int128 wide_signed;
        typedef unsigned __int128 wide_unsigned;
        return I < (sizeof(T) * 8 + 63) / 64
            ? static_cast<limb_type>(
                  (detail::is_signed<T>::value ? static_cast<wide_unsigned>(static_cast<wide_signed>(v)) : static_cast<wide_unsigned>(v))
                  >> ((I % 2) * 64))
            : (detail::is_signed<T>::value && static_cast<wide_signed>(v) < 0 ? ~0ULL : 0ULL);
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

    bool has_fractional_bits(int shift) const noexcept
    {
        if (shift >= 0)
            return false;
        return shift < -fraction_bits ? !is_zero() : (significand() & ((word_type(1) << -shift) - 1)) != 0;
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
        __asm__ __volatile__("cvtsi2ss{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("cvtsi2sd{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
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

    // Select the inline unsigned 256-bit entry without changing its operand types.
    struct inactive_dividend;
    static constexpr bool inline_unsigned_division = GINT_DETAIL_AARCH64_GCC && limbs == 4 && std::is_same<Signed, unsigned>::value;
    using inline_dividend = typename std::conditional<inline_unsigned_division, integer, inactive_dividend &>::type;
    using inline_dividend_128 = typename std::conditional<Bits == 128, integer, inactive_dividend &&>::type;
    using regular_dividend = typename std::conditional<inline_unsigned_division || Bits == 128, const inactive_dividend &, integer>::type;
    using regular_mod_dividend = typename std::conditional<Bits == 128, inactive_dividend &, integer>::type;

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
    GINT_FORCE_INLINE integer(std::integral_constant<bool, Subtract>, const detail::integer_storage<B> & lhs, limb_type rhs) noexcept
        : storage_(uninitialized_tag{})
    {
        detail::scalar_add_sub_runtime<B / 64, Subtract>(storage_.words, lhs.words, rhs);
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer scalar_add_sub(const detail::integer_storage<B> & lhs, limb_type rhs) noexcept
    {
        if (B == 64)
            return integer(Subtract ? lhs.words[0] - rhs : lhs.words[0] + rhs);
        if (!detail::use_constexpr_limb_path())
            return integer(std::integral_constant<bool, Subtract>{}, lhs, rhs);
        integer<B, Signed> result;
        detail::scalar_add_sub_loop<B / 64, Subtract>(result.storage_.words, lhs.words, rhs);
        return result;
    }

    template <bool Subtract>
    static constexpr integer scalar_add_sub(const native_storage & lhs, limb_type rhs) noexcept
    {
        return Subtract ? integer(native_storage(detail::limb_pack{}, lhs.limb(0) - rhs, lhs.limb(1) - (lhs.limb(0) < rhs)))
                        : integer(lhs.value_ + rhs);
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

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    constexpr integer(T value) noexcept
        : storage_(value)
    {
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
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
        // Assemble up to the lower 128 bits from limbs
        u128 value = 0;
        const size_t t_limbs = (sizeof(T) + sizeof(limb_type) - 1) / sizeof(limb_type);
        for (size_t i = 0; i < limbs && i < t_limbs; ++i)
            value |= u128(storage.limb(i)) << (i * 64);

        const unsigned wbits = static_cast<unsigned>(sizeof(T) * 8);
        // Bound shift counts even in branches that older GCC versions diagnose before discarding.
        if (std::is_same<Signed, signed>::value && Bits < 128 && wbits > Bits && (storage.limb(limbs - 1) >> 63))
            value |= ~u128(0) << (Bits % 128);
        if (wbits < 128)
        {
            const u128 modulus = u128(1) << (wbits % 128);
            value &= modulus - 1;
            if (!detail::is_unsigned<T>::value && ((value >> (wbits - 1)) & 1))
                return static_cast<T>(static_cast<s128>(value) - static_cast<s128>(modulus));
            return static_cast<T>(value);
        }
        // GCC/Clang interpret a signed 128-bit target as two's complement.
        return detail::is_unsigned<T>::value ? static_cast<T>(value) : static_cast<T>(static_cast<s128>(value));
    }

public:
    // Assignment operators
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 integer & operator=(T v) noexcept
    {
        return *this = integer(v);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    integer & operator=(T v) noexcept
    {
        assign_float(v);
        return *this;
    }

    integer & operator=(const std::string & text)
    {
        *this = from_string<Bits, Signed>(text);
        return *this;
    }

    integer & operator=(const char * text)
    {
        *this = from_string<Bits, Signed>(text);
        return *this;
    }

    // Conversion operators
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 explicit operator T() const noexcept
    {
        return integral_cast<T>(storage_);
    }

    explicit operator long double() const noexcept { return to_binary_float<long double>(); }

    explicit operator double() const noexcept { return to_binary_float<double>(); }

    explicit operator float() const noexcept { return to_binary_float<float>(); }

    GINT_CONSTEXPR14 explicit operator bool() const noexcept { return !is_zero(); }

    // Arithmetic assignment operators
    GINT_CONSTEXPR14 integer & operator+=(const integer & rhs) noexcept
    {
        add_sub_assign<false>(storage_, rhs.storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer & operator-=(const integer & rhs) noexcept
    {
        add_sub_assign<true>(storage_, rhs.storage_);
        return *this;
    }

    integer & operator*=(const integer & rhs) noexcept
    {
        multiply_assign(storage_, rhs.storage_);
        return *this;
    }

    template <typename T, typename std::enable_if<is_limb_scalar<T>::value, int>::type = 0>
    integer & operator*=(T rhs) noexcept
    {
        multiply_limb_scalar(storage_, rhs, std::is_signed<T>{});
        return *this;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(const integer & rhs) { return *this = *this / rhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(T rhs)
    {
        return *this = *this / rhs;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(const integer & rhs) { return *this = *this % rhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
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
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator<<=(T n) noexcept
    {
        shift_assign<false>(storage_, n);
        return *this;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator>>=(T n) noexcept
    {
        shift_assign<true>(storage_, n);
        return *this;
    }

private:
    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_assign(native_storage & storage, T n) noexcept
    {
        storage.value_ = shift_native<Right>(storage.value_, n);
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_assign(detail::integer_storage<B> & storage, T n) noexcept
    {
        if (shift_amount_non_positive(n) || (B != 256 && n == 0))
            return;
        const limb_type fill = Right ? right_shift_fill(storage) : 0;
        if (shift_amount_reaches_width(n))
            fill_storage(storage, fill);
        else
            shift_array<Right>(storage, static_cast<unsigned>(n), fill);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 void shift_array(detail::integer_storage<64> & storage, unsigned n, limb_type) noexcept
    {
        if (!Right)
            storage.words[0] <<= n;
        else if (is_signed)
            storage.words[0] = limb_type(signed_limb_type(storage.words[0]) >> n);
        else
            storage.words[0] >>= n;
    }

    template <bool Right, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_array(detail::integer_storage<B> & storage, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_right_assign_wide(storage, n / 64, n % 64, fill);
        else
            shift_left_assign_wide(storage, n / 64, n % 64);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_array(detail::integer_storage<256> & storage, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_256_right(storage, n, fill);
        else
            shift_256_left(storage, n);
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_256_left(detail::integer_storage<256> & storage, unsigned n) noexcept
    {
        const unsigned limb_shift = n / 64;
        const unsigned bit_shift = n % 64;
        const uint64_t src0 = static_cast<uint64_t>(storage.words[0]);
        const uint64_t src1 = static_cast<uint64_t>(storage.words[1]);
        const uint64_t src2 = static_cast<uint64_t>(storage.words[2]);
        const uint64_t src3 = static_cast<uint64_t>(storage.words[3]);
        uint64_t out0 = 0;
        uint64_t out1 = 0;
        uint64_t out2 = 0;
        uint64_t out3 = 0;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - static_cast<unsigned>(bit_shift);
            switch (limb_shift)
            {
                case 0:
                    out0 = src0 << bit_shift;
                    out1 = (src1 << bit_shift) | (src0 >> inv_shift);
                    out2 = (src2 << bit_shift) | (src1 >> inv_shift);
                    out3 = (src3 << bit_shift) | (src2 >> inv_shift);
                    break;
                case 1:
                    out1 = src0 << bit_shift;
                    out2 = (src1 << bit_shift) | (src0 >> inv_shift);
                    out3 = (src2 << bit_shift) | (src1 >> inv_shift);
                    break;
                case 2:
                    out2 = src0 << bit_shift;
                    out3 = (src1 << bit_shift) | (src0 >> inv_shift);
                    break;
                default:
                    out3 = src0 << bit_shift;
                    break;
            }
        }
        else
        {
            switch (limb_shift)
            {
                case 0:
                    return;
                case 1:
                    out1 = src0;
                    out2 = src1;
                    out3 = src2;
                    break;
                case 2:
                    out2 = src0;
                    out3 = src1;
                    break;
                default:
                    out3 = src0;
                    break;
            }
        }
        storage.words[0] = static_cast<limb_type>(out0);
        storage.words[1] = static_cast<limb_type>(out1);
        storage.words[2] = static_cast<limb_type>(out2);
        storage.words[3] = static_cast<limb_type>(out3);
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_right(detail::integer_storage<256> & storage, unsigned n, limb_type fill) noexcept
    {
        const unsigned limb_shift = n / 64;
        const unsigned bit_shift = n % 64;
        const uint64_t src0 = static_cast<uint64_t>(storage.words[0]);
        const uint64_t src1 = static_cast<uint64_t>(storage.words[1]);
        const uint64_t src2 = static_cast<uint64_t>(storage.words[2]);
        const uint64_t src3 = static_cast<uint64_t>(storage.words[3]);
        const uint64_t fill_word = static_cast<uint64_t>(fill);
        uint64_t out0 = 0;
        uint64_t out1 = 0;
        uint64_t out2 = 0;
        uint64_t out3 = 0;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            switch (limb_shift)
            {
                case 0:
                    out0 = (src0 >> bit_shift) | (src1 << inv_shift);
                    out1 = (src1 >> bit_shift) | (src2 << inv_shift);
                    out2 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out3 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    break;
                case 1:
                    out0 = (src1 >> bit_shift) | (src2 << inv_shift);
                    out1 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out2 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out3 = fill_word;
                    break;
                case 2:
                    out0 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out1 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
                default:
                    out0 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out1 = fill_word;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
            }
        }
        else
        {
            switch (limb_shift)
            {
                case 0:
                    return;
                case 1:
                    out0 = src1;
                    out1 = src2;
                    out2 = src3;
                    out3 = fill_word;
                    break;
                case 2:
                    out0 = src2;
                    out1 = src3;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
                default:
                    out0 = src3;
                    out1 = fill_word;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
            }
        }
        storage.words[0] = static_cast<limb_type>(out0);
        storage.words[1] = static_cast<limb_type>(out1);
        storage.words[2] = static_cast<limb_type>(out2);
        storage.words[3] = static_cast<limb_type>(out3);
    }

    template <typename T>
    static constexpr bool shift_amount_non_positive(T n) noexcept
    {
        return detail::is_signed<T>::value && n <= 0;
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
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 bitwise_native(u128 lhs, u128 rhs = 0) noexcept
    {
#if (!GINT_ARCH_AARCH64 || defined(__ARM_NEON)) && (!GINT_ARCH_X86_64 || defined(__SSE2__))
        if (!detail::use_constexpr_limb_path())
        {
            using lanes = limb_type __attribute__((vector_size(16)));
            return u128(bitwise<Op>(lanes(lhs), lanes(rhs)));
        }
#endif
        return bitwise<Op>(lhs, rhs);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer bitwise_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(bitwise_native<Op>(lhs.value_, rhs.value_));
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    bitwise_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
#if __cplusplus >= 201402L
        integer<B, Signed> result;
#else
        integer<B, Signed> result(uninitialized_tag{});
#endif
        detail::bitwise_limbs<Op, limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <detail::bitwise_op Op>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & bitwise_assign(const integer & rhs) noexcept
    {
        bitwise_assign<Op>(storage_, rhs.storage_);
        return *this;
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 void bitwise_assign(native_storage & lhs, const native_storage & rhs) noexcept
    {
        lhs.value_ = bitwise_native<Op>(lhs.value_, rhs.value_);
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 void bitwise_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
            lhs.words[i] = bitwise<Op>(lhs.words[i], rhs.words[i]);
    }

    static GINT_CONSTEXPR14 void invert(native_storage & storage) noexcept
    {
        storage.value_ = bitwise_native<detail::bitwise_op::bit_not>(storage.value_);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 void invert(detail::integer_storage<B> & storage) noexcept
    {
        for (auto & word : storage.words)
            word = ~word;
    }

    template <size_t B>
    static constexpr limb_type right_shift_fill(const detail::integer_storage<B> & storage) noexcept
    {
        return is_signed && (storage.limb(B / 64 - 1) >> 63) ? ~limb_type(0) : limb_type(0);
    }

    static GINT_CONSTEXPR14 void fill_storage(native_storage & storage, limb_type fill) noexcept { storage.value_ = fill ? ~u128(0) : 0; }

    template <size_t B>
    static GINT_CONSTEXPR14 void fill_storage(detail::integer_storage<B> & storage, limb_type fill) noexcept
    {
        for (auto & word : storage.words)
            word = fill;
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shifted_out_value(const integer & value) noexcept
    {
        integer result;
        fill_storage(result.storage_, right_shift_fill(value.storage_));
        return result;
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_copy(integer value, int n) noexcept
    {
        if (Right)
            value >>= n;
        else
            value <<= n;
        return value;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 shift_native(u128 value, T n) noexcept
    {
        const T nonnegative = shift_amount_non_positive(n) ? T(0) : n;
        const bool overshift = shift_amount_reaches_width(nonnegative);
        const unsigned count = static_cast<unsigned>(nonnegative);
        if (Right && is_signed)
            return u128(s128(value) >> (overshift ? 127 : count));
        return overshift ? 0 : Right ? value >> count : value << count;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_unsigned_value(const integer<B, Signed> & lhs, unsigned n) noexcept
    {
#if !GINT_GCC_TUNED_PATHS || GINT_DETAIL_AARCH64_GCC
        if (limbs > 8)
            return shift_left_value_by_size(lhs, n);
#endif
        return shift_copy<false>(lhs, static_cast<int>(n));
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_unsigned_value(const integer<B, Signed> & lhs, unsigned n) noexcept
    {
        if (GINT_UNLIKELY(n >= Bits))
            return shifted_out_value(lhs);
        return shift_right_in_range(lhs, n);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_in_range(const integer<B, Signed> & lhs, size_t n) noexcept
    {
#if !GINT_GCC_TUNED_PATHS
        return shift_right_value(lhs, static_cast<int>(n));
#else
        return shift_copy<true>(lhs, static_cast<int>(n));
#endif
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_integral_value(const integer &, const native_storage & storage, T n) noexcept
    {
        return integer(shift_native<Right>(storage.value_, n));
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 integer shift_integral_value(const integer & lhs, const detail::integer_storage<B> &, T n) noexcept
    {
        if (shift_amount_non_positive(n))
            return lhs;
        if (shift_amount_reaches_width(n))
            return Right ? shifted_out_value(lhs) : integer();
        return Right ? shift_right_in_range(lhs, static_cast<size_t>(n)) : shift_left_unsigned_value(lhs, static_cast<unsigned>(n));
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_WIDE_SHIFT_INLINE void
    shift_left_assign_wide(detail::integer_storage<B> & storage, size_t limb_shift, unsigned bit_shift) noexcept
    {
        if (bit_shift)
        {
            const unsigned shift_bits = static_cast<unsigned>(bit_shift);
            const unsigned inv_shift = 64U - shift_bits;
            for (size_t i = limbs; i-- > 0;)
            {
                if (i < limb_shift)
                {
                    storage.words[i] = 0;
                    continue;
                }

                const size_t src = i - limb_shift;
                limb_type part = storage.words[src] << shift_bits;
                if (src)
                    part |= storage.words[src - 1] >> inv_shift;
                storage.words[i] = part;
            }
        }
        else if (limb_shift)
        {
            for (size_t i = limbs; i-- > limb_shift;)
                storage.words[i] = storage.words[i - limb_shift];
            for (size_t i = 0; i < limb_shift; ++i)
                storage.words[i] = 0;
        }
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_WIDE_SHIFT_INLINE void
    shift_right_assign_wide(detail::integer_storage<B> & storage, size_t limb_shift, unsigned bit_shift, limb_type fill) noexcept
    {
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            const size_t count = limbs - limb_shift;
            for (size_t i = 0; i < count; ++i)
            {
                const size_t src = i + limb_shift;
                limb_type part = storage.words[src] >> bit_shift;
                if (src + 1 < limbs)
                    part |= storage.words[src + 1] << inv_shift;
                else
                    part |= fill << inv_shift;
                storage.words[i] = part;
            }
            for (size_t i = count; i < limbs; ++i)
                storage.words[i] = fill;
        }
        else if (limb_shift)
        {
            const size_t count = limbs - limb_shift;
            for (size_t i = 0; i < count; ++i)
                storage.words[i] = storage.words[i + limb_shift];
            for (size_t i = count; i < limbs; ++i)
                storage.words[i] = fill;
        }
    }

#if !GINT_GCC_TUNED_PATHS || GINT_DETAIL_AARCH64_GCC
    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_value_by_size(const integer<B, Signed> & value, size_t shift) noexcept
    {
        if (shift >= Bits)
            return integer();
#    if __cplusplus >= 201402L
        integer<B, Signed> result;
#    else
        integer<B, Signed> result(uninitialized_tag{});
#    endif
        const size_t limb_shift = shift / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            for (size_t i = 0; i < limb_shift; ++i)
                result.storage_.words[i] = 0;

            const size_t count = limbs - limb_shift;
            limb_type carry = 0;
            for (size_t i = 0; i < count; ++i)
            {
                const limb_type cur = value.storage_.words[i];
                result.storage_.words[i + limb_shift] = (cur << bit_shift) | carry;
                carry = cur >> inv_shift;
            }
        }
        else
        {
            for (size_t i = 0; i < limb_shift; ++i)
                result.storage_.words[i] = 0;
            for (size_t i = limb_shift; i < limbs; ++i)
                result.storage_.words[i] = value.storage_.words[i - limb_shift];
        }
        return result;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_value(const integer<B, Signed> & value, int n) noexcept
    {
        if (n <= 0)
            return value;

        return shift_left_value_by_size(value, static_cast<size_t>(n));
    }

#endif

#if !GINT_GCC_TUNED_PATHS
    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_right_value_into(integer<B, Signed> & result, const integer<B, Signed> & value, size_t shift, limb_type fill) noexcept
    {
        if (shift >= Bits)
        {
            fill_storage(result.storage_, fill);
            return;
        }

        const size_t limb_shift = shift / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        const size_t count = limbs - limb_shift;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            result.storage_.words[0] = value.storage_.words[limb_shift] >> bit_shift;
            for (size_t i = 1; i < count; ++i)
            {
                const limb_type cur = value.storage_.words[limb_shift + i];
                result.storage_.words[i - 1] |= cur << inv_shift;
                result.storage_.words[i] = cur >> bit_shift;
            }
            result.storage_.words[count - 1] |= fill << inv_shift;
        }
        else
        {
            for (size_t i = 0; i < count; ++i)
                result.storage_.words[i] = value.storage_.words[i + limb_shift];
        }
        for (size_t i = count; i < limbs; ++i)
            result.storage_.words[i] = fill;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_value(const integer<B, Signed> & value, int n) noexcept
    {
        if (limbs == 4)
        {
            return shift_copy<true>(value, n);
        }
        if (n <= 0)
            return value;

        const limb_type fill = right_shift_fill(value.storage_);
        const size_t shift = static_cast<size_t>(n);
#    if GINT_HAS_IS_CONSTANT_EVALUATED && __cplusplus >= 201402L
        if (!__builtin_is_constant_evaluated())
        {
            integer result(uninitialized_tag{});
            shift_right_value_into(result, value, shift, fill);
            return result;
        }
        integer result;
#    elif __cplusplus >= 201402L
        integer result;
#    else
        integer result(uninitialized_tag{});
#    endif
        shift_right_value_into(result, value, shift, fill);
        return result;
    }
#endif

public:
    // Increment and decrement
    GINT_CONSTEXPR14 integer & operator++() noexcept
    {
        step<false>(storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer operator++(int) noexcept
    {
        integer old = *this;
        ++*this;
        return old;
    }

    GINT_CONSTEXPR14 integer & operator--() noexcept
    {
        step<true>(storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer operator--(int) noexcept
    {
        integer old = *this;
        --*this;
        return old;
    }

    // Friend operators
    GINT_CONSTEXPR14 friend integer operator+(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<false>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<false>(lhs.storage_, rhs);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(limb_type lhs, const integer & rhs) noexcept { return rhs + lhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator+(const integer & lhs, T rhs) noexcept
    {
        return lhs + integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator+(T lhs, const integer & rhs) noexcept
    {
        return rhs + lhs;
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<true>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<true>(lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator-(const integer & lhs, T rhs) noexcept
    {
        return lhs - integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator-(T lhs, const integer & rhs) noexcept
    {
        return subtract_from(lhs, rhs, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_and>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, T rhs) noexcept
    {
        return and_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator&(T lhs, const integer & rhs) noexcept
    {
        return rhs & lhs;
    }

    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_or>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, T rhs) noexcept
    {
        return lhs | integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator|(T lhs, const integer & rhs) noexcept
    {
        return rhs | lhs;
    }

    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_xor>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, T rhs) noexcept
    {
        return lhs ^ integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator^(T lhs, const integer & rhs) noexcept
    {
        return rhs ^ lhs;
    }

#if GINT_GCC_TUNED_PATHS
    GINT_CONSTEXPR14 friend integer operator<<(integer lhs, int n) noexcept
    {
        lhs <<= n;
        return lhs;
    }

    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, int n) noexcept
    {
        lhs >>= n;
        return lhs;
    }
#else
    template <size_t L = limbs, typename std::enable_if<(L <= 8), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(integer lhs, int n) noexcept
    {
        lhs <<= n;
        return lhs;
    }

    template <size_t L = limbs, typename std::enable_if<(L > 8), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, int n) noexcept
    {
        return shift_left_value(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L <= 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, int n) noexcept
    {
        lhs >>= n;
        return lhs;
    }

    template <size_t L = limbs, typename std::enable_if<(L > 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, int n) noexcept
    {
        return shift_right_value(lhs, n);
    }
#endif

    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<false>(lhs, lhs.storage_, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 2 && std::is_same<Signed, signed>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<true>(lhs, lhs.storage_, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L <= 4 && !(L == 2 && std::is_same<Signed, signed>::value)), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, unsigned n) noexcept
    {
        if (limbs == 2)
            return shift_integral_value<true>(lhs, lhs.storage_, n);
        const bool in_range = n < Bits;
        const unsigned clamped_shift = in_range ? n : (GINT_ARCH_X86_64 ? Bits : 0);
        lhs >>= static_cast<int>(clamped_shift);
        return GINT_ARCH_X86_64 || in_range ? lhs : shifted_out_value(lhs);
    }

    template <size_t L = limbs, typename std::enable_if<(L > 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, unsigned n) noexcept
    {
        return shift_right_unsigned_value(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 4 && !std::is_same<size_t, unsigned>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, size_t n) noexcept
    {
        if (GINT_UNLIKELY(n >= Bits))
            return shifted_out_value(lhs);
        return lhs >> static_cast<unsigned>(n);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value && !std::is_same<T, int>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<false>(lhs, lhs.storage_, n);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value && !std::is_same<T, int>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<true>(lhs, lhs.storage_, n);
    }

    // Multiplication is left non-constexpr due to helper internals
    friend integer operator*(const integer & lhs, const integer & rhs) noexcept { return multiply_value(lhs.storage_, rhs.storage_); }

    friend integer operator*(integer lhs, limb_type rhs) noexcept
    {
        lhs *= rhs;
        return lhs;
    }

    friend integer operator*(limb_type lhs, integer rhs) noexcept { return rhs * lhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_FORCE_INLINE integer operator*(integer lhs, T rhs) noexcept
    {
        return lhs.multiply_scalar(lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend integer operator*(integer lhs, T rhs) noexcept
    {
        lhs *= integer(rhs);
        return lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(inline_dividend lhs, const integer & rhs)
    {
        return Division::div_unsigned_256(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(inline_dividend_128 lhs, const integer & rhs)
    {
        return Division::template dispatch_scalar<false, is_signed, is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(regular_dividend lhs, const integer & rhs)
    {
#if !GINT_DETAIL_X86_64_CLANG
        limb_type positive_limb_divisor;
        if (Division::positive_single_limb_value(rhs, positive_limb_divisor))
        {
            GINT_DIVZERO_CHECK(positive_limb_divisor == 0);
            return Division::div_by_positive_limb(lhs, positive_limb_divisor);
        }
#endif

        int positive_pow_bit;
        if (Division::positive_power_of_two_fastpath_divisor(rhs, positive_pow_bit))
            return Division::div_by_positive_power_of_two(lhs, positive_pow_bit);

        bool lhs_neg = false;
        bool rhs_neg = false;
        bool lhs_is_min = false;
        bool rhs_is_min = false;
        integer divisor = rhs;
        if (std::is_same<Signed, signed>::value)
        {
            lhs_neg = lhs.storage_.limb(limbs - 1) >> 63;
            rhs_neg = divisor.storage_.limb(limbs - 1) >> 63;
            const limb_type min_magnitude = static_cast<limb_type>(1ULL << 63);
            // Check the full min pattern only after the high limb matches it.
            if (lhs_neg)
            {
                if (GINT_UNLIKELY(lhs.storage_.limb(limbs - 1) == min_magnitude && is_min_value(lhs)))
                    lhs_is_min = true;
                else
                    negate_in_place(lhs);
            }
            // Apply the same high-limb gate to the divisor.
            if (rhs_neg)
            {
                if (GINT_UNLIKELY(divisor.storage_.limb(limbs - 1) == min_magnitude && is_min_value(divisor)))
                    rhs_is_min = true;
                else
                    negate_in_place(divisor);
            }
            if (GINT_UNLIKELY(lhs_is_min || rhs_is_min))
                return Division::div_unsigned_path(lhs, divisor, lhs_neg != rhs_neg);
        }
        integer result;
        size_t divisor_limbs = limbs;
        while (divisor_limbs > 0 && divisor.storage_.limb(divisor_limbs - 1) == 0)
            --divisor_limbs;
        GINT_DIVZERO_CHECK(divisor_limbs == 0);
        bool small_divisor = divisor_limbs == 1;
        if (small_divisor)
        {
            // single-limb divisor: use fast division/remainder routine
            Division::div_mod_small(lhs, divisor.storage_.limb(0), result);
        }
        else
        {
            int pow_bit;
            if (Division::is_power_of_two(divisor, pow_bit))
            {
                // power-of-two divisor turns into a simple shift
                result = lhs >> pow_bit;
            }
            else if (divisor_limbs == 2)
            {
                // Specialized fast path: two-limb divisor
                result = Division::div_large_2(lhs, divisor);
            }
            else if (divisor_limbs == 3)
            {
                // Specialized fast path: three-limb divisor
                result = Division::div_large_3(lhs, divisor);
            }
            else if (limbs == 4 && divisor_limbs == 4)
            {
                // Specialized fast path: full-width 256-bit divisor produces a single quotient limb.
                result = Division::div_large_4(lhs, divisor);
            }
            else
            {
                // Dispatch general multi-limb division, including equal-length quotient estimation.
                result = Division::div_large(lhs, divisor, divisor_limbs);
            }
        }
        if (std::is_same<Signed, signed>::value && lhs_neg != rhs_neg)
            negate_in_place(result);
        return result;
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, limb_type rhs) { return Division::divide(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, signed_limb_type rhs) { return Division::divide(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(inline_dividend_128 lhs, const integer & rhs)
    {
        return Division::template dispatch_scalar<true, is_signed, is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(limb_type lhs, integer rhs)
    {
        return Division::template reverse_scalar<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator%(regular_mod_dividend lhs, const integer & rhs) { return Division::modulo(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, limb_type rhs) { return Division::remainder(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, signed_limb_type rhs) { return Division::remainder(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(limb_type lhs, integer rhs)
    {
        return Division::template reverse_scalar<true>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        return Division::divide(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        return Division::template reverse_scalar<false>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<false>(rhs))
            return integer(); // finite / ±inf -> 0
        integer div(rhs);
        GINT_DIVZERO_CHECK(div.is_zero());
        return lhs / div;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<false>(lhs))
            GINT_THROW(std::domain_error("infinite dividend"));
        GINT_DIVZERO_CHECK(rhs.is_zero());
        return integer(lhs) / rhs;
    } // LCOV_EXCL_LINE

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, T rhs)
    {
        return Division::remainder(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        return Division::template reverse_scalar<true>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<true>(rhs))
            return lhs; // finite % ±inf -> lhs
        integer div(rhs);
        GINT_MODZERO_CHECK(div.is_zero());
        return lhs % div;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<true>(lhs))
            GINT_THROW(std::domain_error("infinite dividend in modulo"));
        return integer(lhs) % rhs;
    } // LCOV_EXCL_LINE

    friend constexpr bool operator==(const integer & lhs, const integer & rhs) noexcept
    {
        return equal_storage(lhs.storage_, rhs.storage_);
    }

    friend constexpr bool operator!=(const integer & lhs, const integer & rhs) noexcept { return !(lhs == rhs); }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator==(const integer & lhs, T rhs) noexcept
    {
        return equal_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs == rhs);
    }

    // Compare a non-negative wide integer against a non-negative floating point
    // value by aligning exponents and comparing significands:
    // 1) Decompose rhs_abs = m * 2^e via frexp, with 0.5 <= m < 1.
    // 2) Let hb be the highest set bit of lhs_abs; compare hb with e-1. If they
    //    differ, the one with larger exponent wins.
    // 3) Use the leading p bits of lhs_abs as its significand (p = digits),
    //    or left-align its low limbs if it has fewer than p bits.
    // 4) Compare the significands. On a tie, a fractional tail makes rhs_abs
    //    larger, or any discarded low bit makes lhs_abs larger.
    template <typename T>
    static int compare_with_float_abs(const integer & lhs_abs, T rhs_abs) noexcept
    {
        // Both are non-negative.
        if (lhs_abs.is_zero())
            return rhs_abs == T(0) ? 0 : -1;
        int e = 0;
        T m = std::frexp(rhs_abs, &e); // rhs_abs = m * 2^e, 0.5<=m<1
        if (m == T(0))
            return 1; // lhs_abs > 0 > rhs_abs
        int hb = lhs_abs.highest_bit();
        int k = e - 1; // index of highest set bit of rhs_abs
        if (hb != k)
            return hb < k ? -1 : 1;
        const int p = std::numeric_limits<T>::digits;
        int shift = hb - (p - 1);
        unsigned __int128 sigA;
        if (shift > 0)
            sigA = binary_float_significand<T>(lhs_abs, shift);
        else
        {
            if (limbs >= 2)
                sigA = (static_cast<unsigned __int128>(lhs_abs.storage_.limb(1)) << 64) | lhs_abs.storage_.limb(0);
            else
                sigA = lhs_abs.storage_.limb(0);
            if (shift < 0)
                sigA <<= -shift;
        }
        if (p < 128)
            sigA &= ((static_cast<unsigned __int128>(1) << p) - 1);
        T scaled_rhs = std::ldexp(m, p);
        unsigned __int128 sigB = static_cast<unsigned __int128>(scaled_rhs);
        if (sigA < sigB)
            return -1;
        if (sigA > sigB)
            return 1;
        if (shift <= 0)
        {
            // If rhs has any fractional beyond p bits, then rhs > lhs.
            T frac = scaled_rhs - std::floor(scaled_rhs);
            return (frac > T(0)) ? -1 : 0;
        }
        return has_any_bit_below(lhs_abs, shift) ? 1 : 0;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator==(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) != float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return rhs != lhs;
    }

    GINT_CONSTEXPR14 friend bool operator<(const integer & lhs, const integer & rhs) noexcept
    {
        return less_storage(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend bool operator>(const integer & lhs, const integer & rhs) noexcept { return rhs < lhs; }

    GINT_CONSTEXPR14 friend bool operator<=(const integer & lhs, const integer & rhs) noexcept { return !(rhs < lhs); }

    GINT_CONSTEXPR14 friend bool operator>=(const integer & lhs, const integer & rhs) noexcept { return !(lhs < rhs); }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<(const integer & lhs, T rhs) noexcept
    {
        return less_scalar<false>(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<(T lhs, const integer & rhs) noexcept
    {
        return less_scalar<true>(rhs, rhs.storage_, lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>(const integer & lhs, T rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<=(const integer & lhs, T rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_FORCE_INLINE bool operator<(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::less;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<(T lhs, const integer & rhs) noexcept
    {
        return rhs > lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::greater;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::less || order == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return rhs >= lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::greater || order == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return rhs <= lhs;
    }

    GINT_CONSTEXPR14 friend integer operator~(integer v) noexcept
    {
        invert(v.storage_);
        return v;
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & v) noexcept { return negate(v.storage_); }

    GINT_CONSTEXPR14 friend integer operator+(const integer & v) noexcept { return v; }

    template <size_t OtherBits, typename OtherSigned>
    friend divmod_result<integer<OtherBits, OtherSigned>>
    divmod(const integer<OtherBits, OtherSigned> &, const integer<OtherBits, OtherSigned> &);

    friend std::string to_string<>(const integer & v);
    friend std::string detail::to_base_string<>(const integer & v, unsigned base, bool uppercase);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> from_string(const std::string & text, unsigned base);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_string_range(const char * begin, const char * end, unsigned base);
    template <unsigned BitsPerDigit, size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_power_of_two_range(const char * begin, const char * end);

private:
    template <typename T>
    static GINT_FORCE_INLINE integer multiply_scalar(native_storage & storage, T rhs) noexcept
    {
        return integer(storage.value_ * static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    GINT_FORCE_INLINE integer multiply_scalar(detail::integer_storage<B> & storage, T rhs) noexcept
    {
        if (!is_limb_scalar<T>::value)
            return *this * integer(rhs);
        multiply_limb_scalar(storage, rhs, std::is_signed<T>{});
        return *this;
    }

    template <typename T, typename IsSigned>
    static GINT_FORCE_INLINE void multiply_limb_scalar(native_storage & storage, T rhs, IsSigned) noexcept
    {
        storage.value_ *= static_cast<u128>(rhs);
    }

    template <size_t B, typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, T rhs, std::false_type) noexcept
    {
#if GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
        if (limbs == 4 && sizeof(T) == sizeof(limb_type))
        {
            detail::mul_limbs4_by_u64_in_place(storage.words, rhs);
            return;
        }
#endif
        detail::mul_limb<limbs>(storage.words, rhs);
    }

    template <size_t B>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, int64_t rhs, std::true_type) noexcept
    {
        if (limbs == 1)
            storage.words[0] *= static_cast<limb_type>(rhs);
        else
        {
            if (limbs > 4 && GINT_UNLIKELY(detail::limbs_zero_above<limbs>(storage.words, 1)))
            {
                // An unsigned limb times a signed 64-bit scalar fits in 128 bits.
                const auto product = static_cast<unsigned __int128>(storage.words[0]) * static_cast<unsigned __int128>(rhs);
                detail::store_u128(storage.words, product);
                if (rhs < 0)
                {
                    const limb_type fill = limb_type(0) - static_cast<limb_type>(product >> 127);
                    for (size_t i = 2; i < limbs; ++i)
                        storage.words[i] = fill;
                }
                return;
            }
            const limb_type bits = static_cast<limb_type>(rhs);
            // Taking the magnitude in the unsigned domain also handles INT64_MIN.
            const limb_type magnitude = rhs < 0 ? limb_type(0) - bits : bits;
            multiply_limb_scalar(storage, magnitude, std::false_type{});
            if (rhs < 0)
                negate_in_place(storage);
        }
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

    static inline integer parse_decimal_range(const char * begin, const char * end, bool negative);
    static integer parse_multiply_add_range(const char * begin, const char * end, unsigned base, bool negative);

    template <typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return integer(lhs.value_ & static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer & lhs, const detail::integer_storage<B> &, T rhs) noexcept
    {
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
    static GINT_CONSTEXPR14 void add_sub_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        if (Subtract)
            detail::sub_limbs<limbs>(lhs.words, rhs.words);
        else
            detail::add_limbs<limbs>(lhs.words, rhs.words);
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
        if (!Subtract)
            detail::add_limbs_copy<limbs>(result.storage_.words, lhs.words, rhs.words);
        else if (
            detail::use_limb_sub_for_small_rhs<limbs>()
            && (rhs.words[limbs >= 4 ? 1 : 0] | rhs.words[limbs >= 4 ? 2 : 0] | rhs.words[limbs >= 4 ? 3 : 0]) == 0)
            detail::sub_limbs4_by_limb(result.storage_.words, lhs.words, rhs.words[0]);
        else
            detail::sub_limbs_copy<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Subtract>
    static constexpr integer add_sub_copy(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_);
    }

    static void multiply_assign(native_storage & lhs, const native_storage & rhs) noexcept { lhs.value_ *= rhs.value_; }

    template <size_t B>
    void multiply_assign(detail::integer_storage<B> &, const detail::integer_storage<B> & rhs) noexcept
    {
        *this = multiply_value(storage_, rhs);
    }

    static integer multiply_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(lhs.value_ * rhs.value_);
    }

    template <size_t B>
    static integer multiply_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result(uninitialized_tag{});
#if GINT_DETAIL_X86_64_GCC
        if (limbs > 4 && GINT_UNLIKELY(lhs.words[limbs - 1] == 0 || rhs.words[limbs - 1] == 0)
            && detail::mul_try_single_limb_operand<limbs>(result.storage_.words, lhs.words, rhs.words))
            return result;
#endif
        // Dispatch to the limb-wise multiplication routine which selects the
        // appropriate algorithm based on operand size.
        detail::mul_limbs_result<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Decrement, size_t B>
    static GINT_CONSTEXPR14 void step(detail::integer_storage<B> & storage) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
        {
            if (Decrement ? storage.words[i]-- != 0 : ++storage.words[i] != 0)
                break;
        }
    }

    template <bool Decrement>
    static GINT_CONSTEXPR14 void step(native_storage & storage) noexcept
    {
        storage.value_ = Decrement ? storage.value_ - 1 : storage.value_ + 1;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 integer negate(const detail::integer_storage<B> & storage) noexcept
    {
        integer<B, Signed> result(storage);
        negate_in_place(result.storage_);
        return result;
    }

    static constexpr integer negate(const native_storage & storage) noexcept { return integer(-storage.value_); }

    static constexpr bool equal_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return lhs.value_ == rhs.value_;
    }

    template <size_t B>
    static constexpr bool equal_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
#if GINT_HAS_IS_CONSTANT_EVALUATED && __cplusplus >= 201402L && !GINT_GCC_TUNED_PATHS
        if (!__builtin_is_constant_evaluated() && limbs == 16)
            return detail::limbs_equal_runtime_1024(lhs.words, rhs.words);
#endif
        return detail::limbs_equal<limbs - 1>::eval(lhs, rhs);
    }

    template <typename T>
    static constexpr bool equal_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return lhs.value_ == static_cast<u128>(rhs) && (!is_signed || !std::is_same<T, u128>::value || static_cast<s128>(lhs.value_) >= 0);
    }

    template <size_t B, typename T>
    static constexpr bool equal_scalar(const integer & lhs, const detail::integer_storage<B> & storage, T rhs) noexcept
    {
        return is_int64_with_int128<T>()
            ? static_cast<signed_limb_type>(storage.words[0]) == static_cast<s128>(rhs)
            : !outside_uint64_operand_range(rhs) && !needs_unsigned_signed_promotion(rhs) && lhs == integer(rhs);
    }

    static GINT_CONSTEXPR14 bool less_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC
        // Bias signed values into unsigned order, then read the borrow.
        // GCC lowers a plain 128-bit comparison to branches.
        constexpr u128 bias = is_signed ? u128(1) << 127 : 0;
        u128 difference = 0;
        return __builtin_sub_overflow(lhs.value_ ^ bias, rhs.value_ ^ bias, &difference);
#else
        return static_cast<native128>(lhs.value_) < static_cast<native128>(rhs.value_);
#endif
    }

    template <size_t B>
    static GINT_CONSTEXPR14 bool less_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        if (std::is_same<Signed, signed>::value)
        {
            bool lhs_neg = lhs.words[limbs - 1] >> 63;
            bool rhs_neg = rhs.words[limbs - 1] >> 63;
            if (lhs_neg != rhs_neg)
                return lhs_neg;
        }
        for (size_t i = limbs; i-- > 0;)
        {
            if (lhs.words[i] != rhs.words[i])
                return lhs.words[i] < rhs.words[i];
        }
        return false;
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
        if (is_int64_with_int128<T>())
        {
            const s128 extended = static_cast<signed_limb_type>(storage.limb(0));
            return Reverse ? s128(scalar) < extended : extended < s128(scalar);
        }
        if (outside_uint64_operand_range(scalar))
            return Reverse ? detail::is_signed<T>::value && s128(scalar) < 0 : scalar > 0;
        if (needs_unsigned_signed_promotion(scalar))
            return Reverse ? promoted_signed_type(scalar) < promoted_signed_type(value)
                           : promoted_signed_type(value) < promoted_signed_type(scalar);
        return Reverse ? integer(scalar) < value : value < integer(scalar);
    }

    enum class float_order
    {
        less = -1,
        equal,
        greater,
        unordered
    };

    template <typename Float>
    using use_ieee_binary = std::integral_constant<bool, Bits == 128 && detail::ieee_binary<Float>::enabled>;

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

        const u128 raw = lhs.storage_.value_;
        const bool lhs_negative = is_signed && static_cast<s128>(raw) < 0;
        const bool rhs_negative = fields.negative() && !fields.is_zero();
        if (lhs_negative != rhs_negative)
            return lhs_negative ? float_order::less : float_order::greater;

        const int shift = fields.significand_shift();
        const u128 magnitude = lhs_negative ? -raw : raw;
        int order = -1;
        if (shift < 128 - format::fraction_bits)
        {
            const u128 truncated = fields.truncated_magnitude(shift);
            order = magnitude < truncated || (magnitude == truncated && fields.has_fractional_bits(shift)) ? -1 : magnitude != truncated;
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
        const u128 magnitude = fields.truncated_magnitude(fields.significand_shift());
        storage_.value_ = fields.negative() ? -magnitude : magnitude;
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
        for (size_t i = 0; i < limbs; ++i)
            if (storage_.limb(i) != 0)
                return false;
        return true;
    }

    int highest_bit() const noexcept
    {
        for (int i = static_cast<int>(limbs) - 1; i >= 0; --i)
        {
            if (storage_.limb(i))
                return i * 64 + 63 - __builtin_clzll(storage_.limb(i));
        }
        return -1;
    }

    static bool test_bit(const integer & value, int bit) noexcept
    {
        return bit >= 0 && bit < static_cast<int>(Bits) && ((value.storage_.limb(static_cast<size_t>(bit) / 64) >> (bit % 64)) & 1);
    }

    static bool has_any_bit_below(const integer & value, int bit) noexcept
    {
        if (bit <= 0)
            return false;
        size_t full_limbs = static_cast<size_t>(bit) / 64;
        const unsigned rem = static_cast<unsigned>(bit % 64);
        if (full_limbs > limbs)
            full_limbs = limbs;
        for (size_t i = 0; i < full_limbs; ++i)
            if (value.storage_.limb(i))
                return true;
        if (full_limbs < limbs && rem != 0)
        {
            const limb_type mask = (limb_type(1) << rem) - 1;
            return (value.storage_.limb(full_limbs) & mask) != 0;
        }
        return false;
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
    Float to_binary_float() const noexcept
    {
#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
        return to_binary_float<Float>(use_ieee_binary<Float>{});
#else
        return to_binary_float<Float>(std::false_type{});
#endif
    }

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
    template <typename Float>
    Float to_binary_float(std::true_type) const noexcept
    {
        const u128 raw = storage_.value_;
        // Complementing a negative value gives its magnitude minus one, the
        // bound needed to fit the packed value in the signed hardware input.
        const u128 bound = is_signed ? raw ^ u128(static_cast<s128>(raw) >> 127) : raw;
        const auto low = static_cast<limb_type>(raw);
        const auto high = static_cast<limb_type>(bound >> 64);
        if (bound <= u128(std::numeric_limits<int64_t>::max()))
            return detail::round_i64_to_binary<Float>(static_cast<int64_t>(low));

        const int scale = high ? 65 - __builtin_clzll(high) : 1;
        // Jam inexact results to the odd neighbor. For a negative input,
        // arithmetic shift starts at the lower neighbor, so setting the low
        // bit selects the same odd integer as truncating the magnitude first.
        const u128 shifted = is_signed ? u128(static_cast<s128>(raw) >> scale) : raw >> scale;
        const bool sticky = is_signed ? (low << (64 - scale)) != 0 : (raw & ((u128(1) << scale) - 1)) != 0;
        const auto packed = static_cast<int64_t>(static_cast<limb_type>(shifted) | sticky);
        return detail::scale_binary(detail::round_i64_to_binary<Float>(packed), detail::ieee_binary<Float>::power_of_two(scale));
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

            Float res = 0;
            for (size_t i = limbs; i-- > 0;)
            {
                res = std::ldexp(res, 64);
                res += static_cast<Float>(mag.storage_.limb(i));
            }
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

    template <typename T>
    static constexpr bool fits_signed_limb(T value) noexcept
    {
        return sizeof(T) <= sizeof(limb_type)
            && (!detail::is_unsigned<T>::value || value <= static_cast<T>(std::numeric_limits<signed_limb_type>::max()));
    }

    template <typename T>
    static constexpr bool uses_unsigned_limb_divisor() noexcept
    {
        return GINT_ARCH_X86_64 && limbs > 2 && std::is_same<Signed, unsigned>::value && detail::is_unsigned<T>::value
            && sizeof(T) <= sizeof(limb_type);
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE bool infinite_divmod_operand(T value)
    {
        if (std::isnan(value))
            GINT_THROW(std::domain_error(Remainder ? "modulo by NaN" : "division by NaN"));
        return std::isinf(value);
    }

    template <typename T>
    static constexpr bool outside_uint64_operand_range(T value) noexcept
    {
        return Bits == 64 && std::is_same<Signed, unsigned>::value && sizeof(T) > sizeof(limb_type)
            && value != static_cast<T>(static_cast<limb_type>(value));
    }

    template <typename T>
    static constexpr bool is_int64_with_int128() noexcept
    {
        return Bits == 64 && std::is_same<Signed, signed>::value && std::is_same<T, __int128>::value;
    }

    static constexpr size_t promoted_signed_bits = Bits < 256 ? 256 : Bits;
    using promoted_signed_type = integer<promoted_signed_bits, signed>;

    template <typename T>
    static constexpr bool needs_unsigned_signed_promotion(T value) noexcept
    {
        return std::is_same<Signed, signed>::value && detail::is_unsigned<T>::value && Bits < 256
            && static_cast<unsigned __int128>(value) >= detail::signed_promotion_limit<Bits>::value();
    }

    static GINT_FORCE_INLINE void negate_in_place(integer & v) noexcept { negate_in_place(v.storage_); }

    static GINT_CONSTEXPR14 void negate_in_place(native_storage & storage) noexcept { storage.value_ = -storage.value_; }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void negate_in_place(detail::integer_storage<B> & storage) noexcept
    {
        limb_type carry = 1;
        for (size_t i = 0; i < limbs; ++i)
        {
            const limb_type inv = ~storage.words[i];
            const limb_type sum = inv + carry;
            storage.words[i] = sum;
            carry = carry && (sum == 0);
        }
    }

    static bool is_min_value(const integer & v) noexcept
    {
        if (!std::is_same<Signed, signed>::value)
            return false;
        if (v.storage_.limb(limbs - 1) != static_cast<limb_type>(1ULL << 63))
            return false;
        for (size_t i = 0; i + 1 < limbs; ++i)
        {
            if (v.storage_.limb(i) != 0)
                return false;
        }
        return true;
    }

    storage_type storage_;
};

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint

// Division and remainder kernels.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

namespace detail
{
template <size_t Bits, typename Signed>
struct division_ops
{
    using Int = integer<Bits, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;
    using signed_limb_type = typename Int::signed_limb_type;
    using Unsigned = integer<Bits, unsigned>;
    using Promoted = typename Int::promoted_signed_type;
    using scalar_mod_dividend = typename Int::scalar_mod_dividend;
    using UnsignedOps = division_ops<Bits, unsigned>;
    static constexpr size_t limbs = Int::limbs;

    static Int divide(Int lhs, limb_type rhs)
    {
        GINT_DIVZERO_CHECK(rhs == 0);
        if (Int::template uses_unsigned_limb_divisor<limb_type>())
            return rhs == 0 ? Int() : div_by_positive_limb(lhs, rhs);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) / Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs / static_cast<signed_limb_type>(rhs);
        return lhs / Int(rhs);
    }

    static Int divide(Int lhs, signed_limb_type rhs)
    {
        GINT_DIVZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return Int();
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && rhs < 0)
            return lhs / Int(rhs);
        Int q;
        div_mod_small(lhs, rhs, q);
        return q;
    }

    template <typename T>
    static Int divide(Int lhs, T rhs)
    {
        if (Int::template uses_unsigned_limb_divisor<T>())
            return lhs / static_cast<limb_type>(rhs);
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<false>(static_cast<signed_limb_type>(lhs.storage_.limb(0)), rhs);
        if (Int::outside_uint64_operand_range(rhs))
            return Int(static_cast<T>(lhs.storage_.limb(0)) / rhs);
        GINT_DIVZERO_CHECK(rhs == 0);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) / Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs / static_cast<signed_limb_type>(rhs);
        return lhs / Int(rhs);
    }

    static Int remainder(scalar_mod_dividend lhs, limb_type rhs)
    {
        GINT_MODZERO_CHECK(rhs == 0);
        if (Int::template uses_unsigned_limb_divisor<limb_type>())
            return rhs == 0 ? lhs : rem_by_positive_limb(lhs, rhs);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) % Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs % static_cast<signed_limb_type>(rhs);
        return lhs % Int(rhs);
    }

    static Int remainder(scalar_mod_dividend lhs, signed_limb_type rhs)
    {
        GINT_MODZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return lhs;
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && rhs < 0)
            return lhs % Int(rhs);
#if GINT_ARCH_X86_64
        if (limbs > 2)
        {
            const limb_type divisor = static_cast<limb_type>(rhs);
            return rem_by_positive_limb(lhs, rhs < 0 ? limb_type(0) - divisor : divisor);
        }
#endif
        Int q;
        signed_limb_type r = div_mod_small(lhs, rhs, q);
        return Int(r);
    }

    template <typename T>
    static Int remainder(scalar_mod_dividend lhs, T rhs)
    {
        if (Int::template uses_unsigned_limb_divisor<T>())
            return lhs % static_cast<limb_type>(rhs);
        if (limbs == 4 && std::is_same<Signed, unsigned>::value && detail::is_unsigned<T>::value && sizeof(T) <= sizeof(uint32_t))
        {
            GINT_MODZERO_CHECK(rhs == 0);
            return rhs == 0 ? lhs : rem_by_positive_limb(lhs, static_cast<uint32_t>(rhs));
        }
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<true>(static_cast<signed_limb_type>(lhs.storage_.limb(0)), rhs);
        if (Int::outside_uint64_operand_range(rhs))
            return Int(static_cast<T>(lhs.storage_.limb(0)) % rhs);
        GINT_MODZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return lhs;
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) % Promoted(rhs));
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && detail::is_signed<T>::value && static_cast<__int128>(rhs) < 0)
            return lhs % Int(rhs);
        if (Int::fits_signed_limb(rhs))
            return lhs % static_cast<signed_limb_type>(rhs);
        return lhs % Int(rhs);
    }

    template <bool Remainder, typename T>
    static Int reverse_scalar(T lhs, const Int & rhs)
    {
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<Remainder>(lhs, static_cast<signed_limb_type>(rhs.storage_.limb(0)));
        if (Int::outside_uint64_operand_range(lhs) && rhs.storage_.limb(0) != 0)
        {
            const T divisor = static_cast<T>(rhs.storage_.limb(0));
            return Int(Remainder ? lhs % divisor : lhs / divisor);
        }
        if (Int::needs_unsigned_signed_promotion(lhs))
            return Int(Remainder ? Promoted(lhs) % Promoted(rhs) : Promoted(lhs) / Promoted(rhs));
        return Remainder ? Int(lhs) % rhs : Int(lhs) / rhs;
    }

    // Keep the 256-bit unsigned dispatch and its bounded shift in the caller.
    // The single-limb and multi-limb kernels retain their own inline boundaries.
    static GINT_FORCE_INLINE Int div_unsigned_256(const Int & lhs, const Int & rhs)
    {
        const size_t n = Int::used_limbs(rhs);
        if (n <= 1)
        {
            GINT_DIVZERO_CHECK(n == 0);
            return n == 0 ? Int() : div_by_positive_limb(lhs, rhs.storage_.words[0]);
        }
        const limb_type top = rhs.storage_.words[n - 1];
        if ((top & (top - 1)) == 0)
        {
            limb_type lower = 0;
            for (size_t i = 0; i < n - 1; ++i)
                lower |= rhs.storage_.words[i];
            if (lower == 0)
                return Int::shift_right_in_range(lhs, (n - 1) * 64 + __builtin_ctzll(top));
        }
        if (n == 2)
            return div_large_2(lhs, rhs);
        if (n == 3)
            return div_large_3(lhs, rhs);
        return div_large_4(lhs, rhs);
    }

    static Int modulo(const Int & lhs, const Int & rhs)
    {
        GINT_MODZERO_CHECK(rhs.is_zero());
        if (limbs == 1)
        {
            const limb_type divisor = rhs.storage_.words[0];
            if (GINT_UNLIKELY(divisor == 0))
                return lhs;
            if (std::is_same<Signed, signed>::value)
            {
                const bool negative = lhs.storage_.words[0] >> 63;
                const limb_type magnitude = negative ? -lhs.storage_.words[0] : lhs.storage_.words[0];
                const limb_type remainder = magnitude % ((divisor >> 63) ? -divisor : divisor);
                return Int(negative ? -remainder : remainder);
            }
            return Int(lhs.storage_.words[0] % divisor);
        }
        limb_type positive_limb_divisor;
        if (positive_single_limb_value(rhs, positive_limb_divisor))
            return rem_by_positive_limb(lhs, positive_limb_divisor);

        if (std::is_same<Signed, signed>::value)
        {
            const bool rhs_neg = rhs.storage_.words[limbs - 1] >> 63;
            // Keep the positive 512-bit fast path separate from GCC's signed magnitude path.
            if (GINT_DETAIL_AARCH64_GCC && limbs == 8 && ((lhs.storage_.words[limbs - 1] | rhs.storage_.words[limbs - 1]) >> 63) == 0)
                return rem_unsigned_magnitude_with_large_direct<true>(lhs, rhs);
            if ((GINT_DETAIL_AARCH64_GCC && (limbs == 4 || limbs == 8)) || rhs_neg || (lhs.storage_.words[limbs - 1] >> 63))
                return rem_signed_magnitude(lhs, rhs, rhs_neg);
        }

        return rem_unsigned_magnitude_with_large_direct<std::is_same<Signed, signed>::value>(lhs, rhs);
    }

    static bool positive_single_limb_value(const Int & v, limb_type & value) noexcept
    {
        value = v.storage_.words[0];
        if (std::is_same<Signed, signed>::value && limbs == 1 && (value >> 63))
            return false;
        if (value == 0)
            return false;
        if (limbs == 1)
            return true;
        if (limbs == 4)
            return v.storage_.limb(3) == 0 && v.storage_.limb(2) == 0 && v.storage_.limb(1) == 0;

        limb_type high_or = 0;
        for (size_t i = 1; i < limbs; ++i)
            high_or |= v.storage_.words[i];
        return high_or == 0;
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

    static bool is_power_of_two(const Int & v, int & bit_index) noexcept
    {
        bit_index = -1;
        bool found = false;
        for (size_t i = 0; i < limbs; ++i)
        {
            limb_type limb = v.storage_.words[i];
            if (limb)
            {
                if (limb & (limb - 1))
                    return false;
                if (found)
                    return false;
                bit_index = static_cast<int>(i * 64 + __builtin_ctzll(limb));
                found = true;
            }
        }
        return found;
    }

    // With an incoming remainder below div, each reciprocal estimate needs at most one correction.
    static GINT_FORCE_INLINE uint32_t divrem_reciprocal_half(uint32_t word, uint32_t div, uint64_t inv, uint64_t & rem) noexcept
    {
        const uint64_t numerator = (rem << 32) | word;
        uint64_t q = static_cast<uint64_t>((u128(numerator) * inv) >> 64);
        rem = numerator - q * div;
        if (rem >= div)
        {
            ++q;
            rem -= div;
        }
        return static_cast<uint32_t>(q);
    }

    static GINT_FORCE_INLINE u128 divrem_reciprocal(u128 numerator, limb_type div, u128 inv, u128 & rem) noexcept
    {
        u128 q = detail::mulhi_u128_no_middle_wrap(numerator, inv);
        rem = numerator - q * div;
        if (rem >= div)
        {
            ++q;
            rem -= div;
        }
        return q;
    }

    static GINT_FORCE_INLINE limb_type divrem_reciprocal_limb(limb_type word, limb_type div, u128 inv, u128 & rem) noexcept
    {
        return static_cast<limb_type>(divrem_reciprocal((rem << 64) | word, div, inv, rem));
    }

    // Store quotient limbs only for callers that request them.
#if GINT_ARCH_X86_64
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_divq(const Int & self, size_t n, limb_type div, Int * quotient) noexcept
    {
        limb_type rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = detail::divrem_u128_u64(self.storage_.words[i], div, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return rem;
    }
#else
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_half(const Int & self, size_t n, uint32_t div, Int * quotient) noexcept
    {
        const uint64_t inv = ~uint64_t(0) / static_cast<uint64_t>(div);
        uint64_t rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type cur = self.storage_.words[i];
            const uint32_t hi = divrem_reciprocal_half(static_cast<uint32_t>(cur >> 32), div, inv, rem);
            const uint32_t lo = divrem_reciprocal_half(static_cast<uint32_t>(cur), div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = (limb_type(hi) << 32) | lo;
        }
        return static_cast<limb_type>(rem);
    }
#endif

    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_limb(const Int & self, size_t n, limb_type div, u128 inv, Int * quotient) noexcept
    {
        u128 rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = divrem_reciprocal_limb(self.storage_.words[i], div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return static_cast<limb_type>(rem);
    }

    template <size_t L = limbs, limb_type FixedDivisor = 0>
    static typename std::enable_if<(L == 1), limb_type>::type div_mod_small(const Int & self, limb_type div, Int & quotient) noexcept
    {
        if (FixedDivisor != 0)
            div = FixedDivisor;
        // SFINAE provides a dedicated implementation for single-limb integers,
        // avoiding multi-limb code that would trigger -Warray-bounds warnings.
        quotient = Int();
        if (self.storage_.words[0] == 0)
            return 0;
        quotient.storage_.words[0] = static_cast<limb_type>(self.storage_.words[0] / div);
        return static_cast<limb_type>(self.storage_.words[0] % div);
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L == 1), limb_type>::type mod_small(const Int & self, limb_type div) noexcept
    {
        return static_cast<limb_type>(self.storage_.words[0] % div);
    }

    template <size_t L = limbs, limb_type FixedDivisor = 0>
    static typename std::enable_if<(L > 2), limb_type>::type div_mod_small(const Int & self, limb_type div, Int & quotient) noexcept
    {
        if (FixedDivisor != 0)
            div = FixedDivisor;
        // This overload is only instantiated for multi-limb integers, preventing
        // compilers from inspecting out-of-bounds accesses in single-limb cases.
        quotient = Int();
        const size_t n = Int::used_limbs(self);
        if (n == 0)
            return 0;
        // Callers handle zero divisors. Powers of two use a shift and mask.
        if ((div & (div - 1)) == 0)
        {
            const unsigned s = static_cast<unsigned>(__builtin_ctzll(div));
            if (s == 0)
            {
                quotient = self;
            }
            else
            {
                const limb_type mask = (limb_type(1) << s) - 1;
                limb_type carry = 0;
                for (size_t i = limbs; i-- > 0;)
                {
                    const limb_type cur = self.storage_.words[i];
                    quotient.storage_.words[i] = (cur >> s) | (carry << (64 - s));
                    carry = cur & mask;
                }
            }
            return static_cast<limb_type>(self.storage_.words[0] & (div - 1));
        }
#if GINT_ARCH_X86_64
        // Unknown single-limb divisors use hardware divq. Fixed divisors such
        // as 10^19 use a compile-time reciprocal, including at 1024 bits.
        if (FixedDivisor == 0)
            return scan_divq<true>(self, n, div, &quotient);
#else
        // Use a reciprocal estimate in base 2^32 for a 32-bit divisor.
        if (div <= 0xFFFFFFFFULL)
            return scan_reciprocal_half<true>(self, n, static_cast<uint32_t>(div), &quotient);
#endif
        // Use a reciprocal estimate with one correction for 64-bit divisors.
        const u128 inv = ~u128(0) / static_cast<u128>(FixedDivisor != 0 ? FixedDivisor : div);
        // Unroll for common 256-bit case (4 limbs) to reduce loop overhead
        if (limbs == 4)
        {
            switch (n)
            {
                case 1: {
                    u128 rem;
                    const u128 q = divrem_reciprocal(self.storage_.words[0], div, inv, rem);
                    quotient.storage_.words[0] = static_cast<limb_type>(q);
                    return static_cast<limb_type>(rem);
                }
                case 2: {
                    u128 rem;
                    const u128 q
                        = divrem_reciprocal((static_cast<u128>(self.storage_.words[1]) << 64) | self.storage_.words[0], div, inv, rem);
                    quotient.storage_.words[0] = static_cast<limb_type>(q);
                    quotient.storage_.words[1] = static_cast<limb_type>(q >> 64);
                    return static_cast<limb_type>(rem);
                }
                case 3: {
                    u128 rem = 0;
                    quotient.storage_.words[2] = divrem_reciprocal_limb(self.storage_.words[2], div, inv, rem);
                    quotient.storage_.words[1] = divrem_reciprocal_limb(self.storage_.words[1], div, inv, rem);
                    quotient.storage_.words[0] = divrem_reciprocal_limb(self.storage_.words[0], div, inv, rem);
                    return static_cast<limb_type>(rem);
                }
                case 4:
                default: {
                    u128 rem = 0;
                    quotient.storage_.words[3] = divrem_reciprocal_limb(self.storage_.words[3], div, inv, rem);
                    quotient.storage_.words[2] = divrem_reciprocal_limb(self.storage_.words[2], div, inv, rem);
                    quotient.storage_.words[1] = divrem_reciprocal_limb(self.storage_.words[1], div, inv, rem);
                    quotient.storage_.words[0] = divrem_reciprocal_limb(self.storage_.words[0], div, inv, rem);
                    return static_cast<limb_type>(rem);
                }
            }
        }
        return scan_reciprocal_limb<true>(self, n, div, inv, &quotient);
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        return div_mod_small<limbs, Divisor>(self, Divisor, quotient);
    }

    template <size_t L = limbs, typename Divisor>
    static typename std::enable_if<(L > 1), limb_type>::type mod_small(const Int & self, Divisor div) noexcept
    {
        const size_t n = Int::used_limbs(self);
        if (n == 0)
            return 0;

        if ((div & (div - 1)) == 0)
            return static_cast<limb_type>(self.storage_.words[0] & (div - 1));

#if GINT_ARCH_X86_64
        return scan_divq<false>(self, n, div, nullptr);
#else
        if (sizeof(Divisor) <= 4 || div <= 0xFFFFFFFFULL)
            return scan_reciprocal_half<false>(self, n, static_cast<uint32_t>(div), nullptr);

        const u128 inv = ~u128(0) / static_cast<u128>(div);
        return scan_reciprocal_limb<false>(self, n, div, inv, nullptr);
#endif
    }

    static signed_limb_type div_mod_small(const Int & self, signed_limb_type div, Int & quotient) noexcept
    {
        Int tmp = self;
        bool lhs_neg = false;
        if (std::is_same<Signed, signed>::value && (tmp.storage_.words[limbs - 1] >> 63))
        {
            Int::negate_in_place(tmp);
            lhs_neg = true;
        }
        bool div_neg = div < 0;
        limb_type abs_div = static_cast<limb_type>(div);
        if (div_neg)
            abs_div = limb_type(0) - abs_div;
        signed_limb_type rem = static_cast<signed_limb_type>(div_mod_small(tmp, abs_div, quotient));
        if (lhs_neg)
            rem = -rem;
        if (lhs_neg != div_neg)
            Int::negate_in_place(quotient);
        return rem;
    }

    // The operands already hold their magnitudes. A signed minimum has
    // the same bit pattern as its magnitude in the unsigned domain.
    static GINT_HIDDEN_VISIBILITY Int div_unsigned_path(const Int & lhs_value, const Int & rhs_value, bool negative)
    {
        const Unsigned lhs_mag(lhs_value);
        const Unsigned divisor_mag(rhs_value);
        Unsigned quotient_mag;
        size_t divisor_limbs = Unsigned::used_limbs(divisor_mag);
        GINT_DIVZERO_CHECK(divisor_limbs == 0);
        if (divisor_limbs == 1)
        {
            UnsignedOps::div_mod_small(lhs_mag, divisor_mag.storage_.words[0], quotient_mag);
        }
        else
        {
            int pow_bit;
            if (UnsignedOps::is_power_of_two(divisor_mag, pow_bit))
            {
                quotient_mag = lhs_mag >> pow_bit;
            }
            else if (divisor_limbs == 2)
            {
                quotient_mag = UnsignedOps::div_large_2(lhs_mag, divisor_mag);
            }
            else if (divisor_limbs == 3)
            {
                quotient_mag = UnsignedOps::div_large_3(lhs_mag, divisor_mag);
            }
            else
            {
                quotient_mag = UnsignedOps::div_large(lhs_mag, divisor_mag, divisor_limbs);
            }
        }

        return restore_sign(quotient_mag, negative);
    } // LCOV_EXCL_LINE

    template <bool WantRemainder>
    static Int divmod_int64_int128(__int128 lhs, __int128 rhs)
    {
        const signed_limb_type a = static_cast<signed_limb_type>(lhs);
        const signed_limb_type b = static_cast<signed_limb_type>(rhs);
        // For a zero divisor or -1, the low word of lhs determines the fixed-width result.
        // Handling both here keeps the native 128-bit operations below defined at INT128_MIN.
        if ((lhs == a && rhs == b) || rhs == 0 || rhs == -1)
            return WantRemainder ? Int(a) % b : Int(a) / b;
        return WantRemainder ? Int(lhs % rhs) : Int(lhs / rhs);
    }

    static bool positive_power_of_two_value(const Int & v, int & bit_index) noexcept
    {
        if (std::is_same<Signed, signed>::value && (v.storage_.words[limbs - 1] >> 63))
            return false;
        return is_power_of_two(v, bit_index);
    }

    template <size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L >= 16), bool>::type
    positive_power_of_two_fastpath_divisor(const Int & v, int & bit_index) noexcept
    {
        return v.storage_.words[0] == 0 && positive_power_of_two_value(v, bit_index);
    }

    template <size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L < 16), bool>::type
    positive_power_of_two_fastpath_divisor(const Int &, int &) noexcept
    {
        return false;
    }

    static GINT_FORCE_INLINE Int div_by_positive_power_of_two(Int lhs, int pow_bit) noexcept
    {
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            const limb_type min_magnitude = static_cast<limb_type>(1ULL << 63);
            if (GINT_UNLIKELY(lhs.storage_.words[limbs - 1] == min_magnitude && Int::is_min_value(lhs)))
                return div_unsigned_path(lhs, Int(1) << pow_bit, true);
            Int::negate_in_place(lhs);
            Int result = lhs >> pow_bit;
            Int::negate_in_place(result);
            return result;
        }
        return lhs >> pow_bit;
    }

    static Int div_by_positive_limb(Int lhs, limb_type divisor) noexcept
    {
        Int result;
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            Int::negate_in_place(lhs);
            div_mod_small(lhs, divisor, result);
            Int::negate_in_place(result);
            return result;
        }

        div_mod_small(lhs, divisor, result);
        return result;
    }

    template <typename Divisor>
    static Int rem_by_positive_limb(const Int & lhs, Divisor divisor) noexcept
    {
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            return -Int(UnsignedOps::mod_small(magnitude(lhs, true), divisor));
        }

        return Int(mod_small(lhs, divisor));
    }

    static GINT_FORCE_INLINE Int rem_signed_magnitude(const Int & lhs, const Int & rhs, bool rhs_neg) noexcept
    {
        const bool lhs_neg = lhs.storage_.words[limbs - 1] >> 63;
        const Unsigned lhs_mag = magnitude(lhs, lhs_neg);
        const Unsigned rhs_mag = magnitude(rhs, rhs_neg);

        // x86-64 GCC favors quotient reconstruction for 1024-bit signed magnitudes.
        const Unsigned rem_mag = GINT_DETAIL_X86_64_GCC && limbs == 16
            ? UnsignedOps::rem_unsigned_magnitude(lhs_mag, rhs_mag)
            : UnsignedOps::template rem_unsigned_magnitude_with_large_direct<true>(lhs_mag, rhs_mag);
        return restore_sign(rem_mag, lhs_neg);
    }

    static Int rem_unsigned_magnitude(const Int & lhs, const Int & divisor) noexcept
    {
        Int result(typename Int::uninitialized_tag{});
        size_t divisor_limbs = Int::used_limbs(divisor);

        if (divisor_limbs == 1)
        {
            for (size_t i = 1; i < limbs; ++i)
                result.storage_.words[i] = 0;
            result.storage_.words[0] = mod_small(lhs, divisor.storage_.words[0]);
            return result;
        }

        int pow_bit;
        if (is_power_of_two(divisor, pow_bit))
        {
            result = lhs & (divisor - Int(1));
            return result;
        }

        if (limbs == 4 && divisor_limbs == 4)
            return rem_large_4(lhs, divisor);

        Int quotient;
        if (divisor_limbs == 2)
            quotient = div_large_2(lhs, divisor);
        else if (divisor_limbs == 3)
            quotient = div_large_3(lhs, divisor);
        else
            quotient = div_large(lhs, divisor, divisor_limbs);

        result = lhs;
        quotient *= divisor;
        result -= quotient;
        return result;
    }

    // Keep separate instantiations for signed magnitudes and regular unsigned modulo.
    // Sharing one instantiation regresses GCC code generation at 1024 bits.
    template <bool SignedOperands>
    static Int rem_unsigned_magnitude_with_large_direct(const Int & lhs, const Int & divisor) noexcept
    {
        constexpr size_t next_high = limbs >= 2 ? limbs - 2 : 0;
        if ((limbs >= 8 || (GINT_DETAIL_AARCH64_GCC && limbs == 4))
            && GINT_UNLIKELY((divisor.storage_.words[limbs - 1] | divisor.storage_.words[next_high]) != 0))
        {
            const size_t divisor_limbs = Int::used_limbs(divisor);
            int pow_bit;
            if (is_power_of_two(divisor, pow_bit))
                return lhs & (divisor - Int(1));
            return rem_large(lhs, divisor, divisor_limbs);
        }
        return rem_unsigned_magnitude(lhs, divisor);
    }

    // Left-shift an array of limbs by 'shift' bits (0..63) into dst, returning the carry-out limb.
    // The source and destination may alias; the operation proceeds from low to high.
    template <bool CopyUnshifted = true>
    static GINT_FORCE_INLINE limb_type lshift_limbs_to(const limb_type * src, size_t n, limb_type * dst, int shift) noexcept
    {
        if (CopyUnshifted && !shift)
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
            carry = shift ? static_cast<limb_type>(cur >> (64 - shift)) : 0;
        }
        return carry;
    }

    static GINT_FORCE_INLINE limb_type left_shifted_limb_at(const limb_type * src, size_t i, int shift) noexcept
    {
        limb_type cur = src[i];
        if (shift == 0)
            return cur;
        limb_type prev = i == 0 ? 0 : src[i - 1];
        return static_cast<limb_type>((cur << shift) | (prev >> (64 - shift)));
    }

    static bool mul_by_limb_greater_than(const Int & lhs, const Int & divisor, size_t div_limbs, limb_type q) noexcept
    {
        if (q == 0)
            return false;

        std::array<limb_type, limbs + 1> product;
        unsigned __int128 carry = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 p = static_cast<unsigned __int128>(divisor.storage_.words[i]) * q + carry;
            product[i] = static_cast<limb_type>(p);
            carry = p >> 64;
        }
        if (carry != 0)
            return true;

        for (size_t i = div_limbs; i-- > 0;)
        {
            if (product[i] != lhs.storage_.words[i])
                return product[i] > lhs.storage_.words[i];
        }
        return false;
    }

    // Estimate a one-limb quotient for operands with the same used length of at least two limbs.
    static GINT_FORCE_INLINE limb_type estimate_single_limb_quotient(const Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const int shift = __builtin_clzll(divisor.storage_.words[div_limbs - 1]);
        const limb_type vtop = left_shifted_limb_at(divisor.storage_.words, div_limbs - 1, shift);
        const limb_type vnext = left_shifted_limb_at(divisor.storage_.words, div_limbs - 2, shift);
        const limb_type utop = shift ? static_cast<limb_type>(lhs.storage_.words[div_limbs - 1] >> (64 - shift)) : 0;
        const limb_type unext = left_shifted_limb_at(lhs.storage_.words, div_limbs - 1, shift);
        const limb_type uthird = left_shifted_limb_at(lhs.storage_.words, div_limbs - 2, shift);

        u128 numerator = (static_cast<u128>(utop) << 64) | unext;
        u128 qhat = numerator / vtop;
        u128 rhat = numerator - qhat * vtop;
        while (qhat == (static_cast<u128>(1) << 64) || qhat * vnext > ((rhat << 64) | uthird))
        {
            --qhat;
            rhat += vtop;
            if (rhat >= (static_cast<u128>(1) << 64))
                break;
        }

        return static_cast<limb_type>(qhat);
    }

    static Int div_large_single_limb_quotient(const Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        Int quotient;
        if (div_limbs < 2)
            return quotient;

        limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        while (mul_by_limb_greater_than(lhs, divisor, div_limbs, q))
            --q;
        quotient.storage_.words[0] = q;
        return quotient;
    }

    enum class div_large_mode
    {
        quotient_only,
        remainder_only,
        quotient_and_remainder,
    };

    template <div_large_mode Mode>
    static GINT_FORCE_INLINE Int
    div_large_core(const Int & lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int * remainder) noexcept
    {
        Int result;
        if (GINT_UNLIKELY(v_limbs == 0) || u_limbs < v_limbs)
        {
            if (Mode == div_large_mode::quotient_and_remainder)
                *remainder = lhs;
            return Mode == div_large_mode::remainder_only ? lhs : result;
        }

        std::array<limb_type, limbs + 1> u;
        std::array<limb_type, limbs + 1> v;

        int shift = __builtin_clzll(divisor.storage_.words[v_limbs - 1]);
        limb_type carry = lshift_limbs_to(lhs.storage_.words, u_limbs, u.data(), shift);
        u[u_limbs] = carry;

        carry = lshift_limbs_to(divisor.storage_.words, v_limbs, v.data(), shift);

        for (int j = static_cast<int>(u_limbs - v_limbs); j >= 0; --j)
        {
            unsigned __int128 numerator = (static_cast<unsigned __int128>(u[j + v_limbs]) << 64) | u[j + v_limbs - 1];
            // Single 128/64 division: compute quotient, derive remainder by multiply-back
            unsigned __int128 qhat = numerator / v[v_limbs - 1];
            unsigned __int128 rhat = numerator - qhat * v[v_limbs - 1];

            if (v_limbs > 1)
            {
                while (qhat == (static_cast<unsigned __int128>(1) << 64) || qhat * v[v_limbs - 2] > ((rhat << 64) | u[j + v_limbs - 2]))
                {
                    --qhat;
                    rhat += v[v_limbs - 1];
                    if (rhat >= (static_cast<unsigned __int128>(1) << 64))
                        break;
                }
            }

            unsigned __int128 borrow = 0;
            for (size_t i = 0; i < v_limbs; ++i)
            {
                unsigned __int128 p = qhat * v[i] + borrow;
                if (u[j + i] < static_cast<limb_type>(p))
                {
                    u[j + i] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + i]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + i] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + i]) - p);
                    borrow = p >> 64;
                }
            }
            if (static_cast<unsigned __int128>(u[j + v_limbs]) < borrow)
            {
                unsigned __int128 carry2 = 0;
                for (size_t i = 0; i < v_limbs; ++i)
                {
                    unsigned __int128 t2 = static_cast<unsigned __int128>(u[j + i]) + v[i] + carry2;
                    u[j + i] = static_cast<limb_type>(t2);
                    carry2 = t2 >> 64;
                }
                u[j + v_limbs] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + v_limbs]) + carry2);
                --qhat;
            }
            else
            {
                u[j + v_limbs] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + v_limbs]) - borrow);
            }
            if (Mode != div_large_mode::remainder_only)
                result.storage_.words[j] = static_cast<limb_type>(qhat);
        }

        if (Mode != div_large_mode::quotient_only)
        {
            Int & output = Mode == div_large_mode::remainder_only ? result : *remainder;
            if (shift == 0)
            {
                for (size_t i = 0; i < v_limbs; ++i)
                    output.storage_.words[i] = u[i];
            }
            else
            {
                const int inv_shift = 64 - shift;
                for (size_t i = 0; i < v_limbs; ++i)
                {
                    const limb_type next = (i + 1 < v_limbs) ? u[i + 1] : 0;
                    output.storage_.words[i] = (u[i] >> shift) | (next << inv_shift);
                }
            }
            if (Mode == div_large_mode::quotient_and_remainder)
            {
                for (size_t i = v_limbs; i < limbs; ++i)
                    output.storage_.words[i] = 0;
            }
        }
        return result;
    }

    template <bool WantRemainder>
    static GINT_NOINLINE Int div_or_rem_large_core(Int lhs, const Int & divisor, size_t v_limbs, size_t u_limbs) noexcept
    {
        constexpr div_large_mode mode = WantRemainder ? div_large_mode::remainder_only : div_large_mode::quotient_only;
        return div_large_core<mode>(lhs, divisor, v_limbs, u_limbs, nullptr);
    }

    static GINT_NOINLINE Int divmod_large_core(Int lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int & remainder) noexcept
    {
        return div_large_core<div_large_mode::quotient_and_remainder>(lhs, divisor, v_limbs, u_limbs, &remainder);
    }

    static Int div_large(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const size_t dividend_limbs = Int::used_limbs(lhs);
#if !GINT_DETAIL_X86_64_CLANG
        if (dividend_limbs == div_limbs && div_limbs >= 2)
            return div_large_single_limb_quotient(lhs, divisor, div_limbs);
#endif
        return div_or_rem_large_core<false>(lhs, divisor, div_limbs, dividend_limbs);
    }

    static GINT_FORCE_INLINE bool rem_sub_mul_limb(Int & lhs, const Int & divisor, size_t div_limbs, limb_type q) noexcept
    {
        unsigned __int128 carry = 0;
        limb_type borrow = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 p = static_cast<unsigned __int128>(divisor.storage_.words[i]) * q + carry;
            carry = p >> 64;

            unsigned __int128 subtrahend = static_cast<unsigned __int128>(static_cast<limb_type>(p)) + borrow;
            limb_type next_borrow = static_cast<unsigned __int128>(lhs.storage_.words[i]) < subtrahend;
            lhs.storage_.words[i] = static_cast<limb_type>(static_cast<unsigned __int128>(lhs.storage_.words[i]) - subtrahend);
            borrow = next_borrow;
        }
        return carry != 0 || borrow != 0;
    }

    static bool rem_sub_mul_limb_full_width(Int & lhs, const Int & divisor, limb_type q) noexcept
    {
        return rem_sub_mul_limb(lhs, divisor, limbs, q);
    }

    static GINT_FORCE_INLINE void rem_add_divisor(Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        unsigned __int128 carry = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 sum = static_cast<unsigned __int128>(lhs.storage_.words[i]) + divisor.storage_.words[i] + carry;
            lhs.storage_.words[i] = static_cast<limb_type>(sum);
            carry = sum >> 64;
        }
    }

    static void rem_add_divisor_full_width(Int & lhs, const Int & divisor) noexcept { rem_add_divisor(lhs, divisor, limbs); }

    static Int rem_large_single_limb_quotient(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        if (div_limbs < 2)
            return lhs;

        const limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        if (div_limbs == limbs)
        {
            if (rem_sub_mul_limb_full_width(lhs, divisor, q))
                rem_add_divisor_full_width(lhs, divisor);
        }
        else if (rem_sub_mul_limb(lhs, divisor, div_limbs, q))
        {
            rem_add_divisor(lhs, divisor, div_limbs);
        }
        return lhs;
    }

#if GINT_DETAIL_X86_64_GCC
    // Keep wide remainder code out of callers to preserve inlining elsewhere.
    GINT_NOINLINE
#endif
    static Int rem_large(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const size_t dividend_limbs = Int::used_limbs(lhs);
        if (dividend_limbs == div_limbs && div_limbs >= 2)
            return rem_large_single_limb_quotient(lhs, divisor, div_limbs);
        return div_or_rem_large_core<true>(lhs, divisor, div_limbs, dividend_limbs);
    }

    static GINT_FORCE_INLINE u128 sub_product(limb_type & word, u128 product) noexcept
    {
        const limb_type low = static_cast<limb_type>(product);
        word = static_cast<limb_type>(u128(word) - product);
        return (product >> 64) + (word > ~low);
    }

    // Full-width 256-bit divisors produce one quotient limb.
    template <bool WantRemainder>
    static GINT_FORCE_INLINE limb_type div_large_4_core(const Int & lhs, const Int & divisor, Int * remainder) noexcept
    {
        if (lhs.storage_.words[3] == 0)
        {
            if (WantRemainder)
                *remainder = lhs;
            return 0;
        }

        const int shift = __builtin_clzll(divisor.storage_.words[3]);
        limb_type u0;
        limb_type u1;
        limb_type u2;
        limb_type u3;
        limb_type u4;
        limb_type v0;
        limb_type v1;
        limb_type v2;
        limb_type v3;

        if (shift == 0)
        {
            u0 = lhs.storage_.words[0];
            u1 = lhs.storage_.words[1];
            u2 = lhs.storage_.words[2];
            u3 = lhs.storage_.words[3];
            u4 = 0;
            v0 = divisor.storage_.words[0];
            v1 = divisor.storage_.words[1];
            v2 = divisor.storage_.words[2];
            v3 = divisor.storage_.words[3];
        }
        else
        {
            const int inv_shift = 64 - shift;
            u0 = lhs.storage_.words[0] << shift;
            u1 = (lhs.storage_.words[1] << shift) | (lhs.storage_.words[0] >> inv_shift);
            u2 = (lhs.storage_.words[2] << shift) | (lhs.storage_.words[1] >> inv_shift);
            u3 = (lhs.storage_.words[3] << shift) | (lhs.storage_.words[2] >> inv_shift);
            u4 = lhs.storage_.words[3] >> inv_shift;
            v0 = divisor.storage_.words[0] << shift;
            v1 = (divisor.storage_.words[1] << shift) | (divisor.storage_.words[0] >> inv_shift);
            v2 = (divisor.storage_.words[2] << shift) | (divisor.storage_.words[1] >> inv_shift);
            v3 = (divisor.storage_.words[3] << shift) | (divisor.storage_.words[2] >> inv_shift);
        }

        const u128 numerator = (static_cast<u128>(u4) << 64) | u3;
        u128 qhat;
        u128 rhat;
        // One or zero normalization bits bound the estimate to three.
        if (shift <= 1)
        {
            qhat = 0;
            rhat = numerator;
            const u128 twice = u128(v3) << 1;
            if (rhat >= twice)
            {
                qhat = 2;
                rhat -= twice;
            }
            if (rhat >= v3)
            {
                ++qhat;
                rhat -= v3;
            }
        }
        else
        {
            qhat = numerator / v3;
            rhat = numerator - qhat * v3;
        }

        while (qhat == (static_cast<u128>(1) << 64) || qhat * v2 > ((rhat << 64) | u2))
        {
            --qhat;
            rhat += v3;
            if (rhat >= (static_cast<u128>(1) << 64))
                break;
        }

        u128 borrow = sub_product(u0, qhat * v0);
        borrow = sub_product(u1, qhat * v1 + borrow);
        borrow = sub_product(u2, qhat * v2 + borrow);
        borrow = sub_product(u3, qhat * v3 + borrow);

        const bool add_back = u128(u4) < borrow;
        if (add_back)
            --qhat;
        if (WantRemainder)
        {
            if (add_back)
            {
                u128 sum = u128(u0) + v0;
                u0 = static_cast<limb_type>(sum);
                sum = u128(u1) + v1 + (sum >> 64);
                u1 = static_cast<limb_type>(sum);
                sum = u128(u2) + v2 + (sum >> 64);
                u2 = static_cast<limb_type>(sum);
                sum = u128(u3) + v3 + (sum >> 64);
                u3 = static_cast<limb_type>(sum);
            }
            // The corrected normalized remainder is strictly below divisor << shift < 2^256,
            // so the fifth limb is zero and only u0..u3 contribute after unshifting.
            if (shift == 0)
            {
                remainder->storage_.words[0] = u0;
                remainder->storage_.words[1] = u1;
                remainder->storage_.words[2] = u2;
                remainder->storage_.words[3] = u3;
            }
            else
            {
                const int inv_shift = 64 - shift;
                remainder->storage_.words[0] = (u0 >> shift) | (u1 << inv_shift);
                remainder->storage_.words[1] = (u1 >> shift) | (u2 << inv_shift);
                remainder->storage_.words[2] = (u2 >> shift) | (u3 << inv_shift);
                remainder->storage_.words[3] = u3 >> shift;
            }
        }
        return static_cast<limb_type>(qhat);
    }

    template <size_t L = limbs, bool WantRemainder = false>
    static GINT_NOINLINE typename std::enable_if<(L == 4), Int>::type
    div_large_4(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        return Int(div_large_4_core<WantRemainder>(lhs, divisor, remainder));
    }

    static GINT_NOINLINE Int rem_large_4_impl(Int lhs, const Int & divisor) noexcept
    {
        Int result(typename Int::uninitialized_tag{});
        div_large_4_core<true>(lhs, divisor, &result);
        return result;
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L == 4), Int>::type rem_large_4(Int lhs, const Int & divisor) noexcept
    {
        return rem_large_4_impl(lhs, divisor);
    }

    // Stub for non-256-bit instantiations to keep dependent calls well-formed.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L != 4), Int>::type div_large_4(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return div_large(lhs, divisor, 4);
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L != 4), Int>::type rem_large_4(const Int & lhs, const Int &) noexcept
    {
        return lhs;
    }

    template <size_t N>
    static GINT_FORCE_INLINE void store_remainder(Int & remainder, const limb_type * normalized, int shift) noexcept
    {
        remainder = Int();
        for (size_t i = 0; i < N; ++i)
        {
            const limb_type high = i + 1 < N ? normalized[i + 1] : 0;
            remainder.storage_.words[i] = shift ? (normalized[i] >> shift) | (high << (64 - shift)) : normalized[i];
        }
    }

    template <bool HalfBase>
    static GINT_FORCE_INLINE limb_type
    div_step_2(limb_type & uj0, limb_type & uj1, limb_type & uj2, limb_type v0, limb_type v1, u128 inv128) noexcept
    {
        u128 numerator = (static_cast<u128>(uj2) << 64) | uj1;
        // 1) Initial estimate via reciprocal multiply
        u128 qhat = HalfBase ? (numerator >> 63) : detail::mulhi_u128_no_middle_wrap(numerator, inv128);
        u128 qhat_v1 = HalfBase ? (qhat << 63) : qhat * v1;
        // The reciprocal estimate cannot overshoot; correct only the
        // possible one-step underestimate.
        if ((numerator - qhat_v1) >= v1)
        {
            ++qhat;
            qhat_v1 += v1;
        }
        // Second test (Knuth): at most one adjust in practice for two-limb divisor
        u128 rhat = numerator - qhat_v1;
        if (qhat == (static_cast<u128>(1) << 64) || qhat * v0 > ((rhat << 64) | uj0))
        {
            --qhat;
            rhat += v1;
        }
        // Reuse high-limb product
        qhat_v1 = numerator - rhat;

        unsigned __int128 borrow = 0;
        {
            unsigned __int128 p = qhat * v0 + borrow;
            if (uj0 < static_cast<limb_type>(p))
            {
                uj0 = static_cast<limb_type>(static_cast<unsigned __int128>(uj0) - p);
                borrow = (p >> 64) + 1;
            }
            else
            {
                uj0 = static_cast<limb_type>(static_cast<unsigned __int128>(uj0) - p);
                borrow = p >> 64;
            }
        }
        {
            unsigned __int128 p = static_cast<unsigned __int128>(qhat_v1) + borrow;
            if (uj1 < static_cast<limb_type>(p))
            {
                uj1 = static_cast<limb_type>(static_cast<unsigned __int128>(uj1) - p);
                borrow = (p >> 64) + 1;
            }
            else
            {
                uj1 = static_cast<limb_type>(static_cast<unsigned __int128>(uj1) - p);
                borrow = p >> 64;
            }
        }
        if (static_cast<unsigned __int128>(uj2) < borrow)
        {
            unsigned __int128 carry2 = 0;
            unsigned __int128 t0 = static_cast<unsigned __int128>(uj0) + v0 + carry2;
            uj0 = static_cast<limb_type>(t0);
            carry2 = t0 >> 64;
            unsigned __int128 t1 = static_cast<unsigned __int128>(uj1) + v1 + carry2;
            uj1 = static_cast<limb_type>(t1);
            carry2 = t1 >> 64;
            uj2 = static_cast<limb_type>(static_cast<unsigned __int128>(uj2) + carry2);
            --qhat;
        }
        else
        {
            uj2 = static_cast<limb_type>(static_cast<unsigned __int128>(uj2) - borrow);
        }
        return static_cast<limb_type>(qhat);
    }

    template <bool HalfBase>
    static GINT_FORCE_INLINE void
    div_steps_2(Int & quotient, std::array<limb_type, limbs + 1> & u, size_t n, limb_type v0, limb_type v1, u128 inv128) noexcept
    {
        if (limbs >= 4 && n == 4)
        {
            quotient.storage_.words[2] = div_step_2<HalfBase>(u[2], u[3], u[4], v0, v1, inv128);
            quotient.storage_.words[1] = div_step_2<HalfBase>(u[1], u[2], u[3], v0, v1, inv128);
            quotient.storage_.words[0] = div_step_2<HalfBase>(u[0], u[1], u[2], v0, v1, inv128);
        }
        else
        {
            for (int j = static_cast<int>(n - 2); j >= 0; --j)
                quotient.storage_.words[j] = div_step_2<HalfBase>(u[j], u[j + 1], u[j + 2], v0, v1, inv128);
        }
    }

    // Optimized specialization: two-limb divisor (divisor_limbs == 2)
    template <size_t L = limbs, bool WantRemainder = false>
    static GINT_CLANG_NOINLINE typename std::enable_if<(L >= 2), Int>::type
    div_large_2(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        Int quotient;
        const size_t n = Int::used_limbs(lhs);
        if (n < 2)
        {
            if (WantRemainder)
                *remainder = lhs;
            return quotient;
        }

        std::array<limb_type, limbs + 1> u = {{}};

        // Normalize divisor so that the top limb has its MSB set.
        const limb_type d0 = divisor.storage_.words[0];
        const limb_type d1 = divisor.storage_.words[1];
        int shift = __builtin_clzll(d1);

        u[n] = lshift_limbs_to(lhs.storage_.words, n, u.data(), shift);

        limb_type v0 = (d0 << shift);
        limb_type v1 = (d1 << shift) | (shift ? static_cast<limb_type>(d0 >> (64 - shift)) : 0);
        // A normalized high limb equal to half the limb base needs no reciprocal.
        if (v1 == (limb_type(1) << 63))
            div_steps_2<true>(quotient, u, n, v0, v1, 0);
        else
            div_steps_2<false>(quotient, u, n, v0, v1, ~u128(0) / v1);
        if (WantRemainder)
            store_remainder<2>(*remainder, u.data(), shift);
        return quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a two-limb divisor. Normal operator dispatch never reaches this overload.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L < 2), Int>::type div_large_2(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    // Optimized specialization: three-limb divisor (divisor_limbs == 3)
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L >= 3), Int>::type div_large_3(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        Int quotient;
        const size_t n = Int::used_limbs(lhs);
        if (n < 3)
        {
            if (WantRemainder)
                *remainder = lhs;
            return quotient;
        }

        std::array<limb_type, limbs + 1> u = {{}};
        std::array<limb_type, 3> v = {{}};

        // Normalize divisor: ensure MSB of v[2] is set
        int shift = __builtin_clzll(divisor.storage_.words[2]);
        // GCC and Clang on x86 generate a shorter correction path when
        // normalization keeps the shift test in the dividend loop.
        u[n] = lshift_limbs_to<!GINT_ARCH_X86_64>(lhs.storage_.words, n, u.data(), shift);
        lshift_limbs_to(divisor.storage_.words, 3, v.data(), shift);

        for (int j = static_cast<int>(n - 3); j >= 0; --j)
        {
            unsigned __int128 numerator = (static_cast<unsigned __int128>(u[j + 3]) << 64) | u[j + 2];
            u128 qhat;
            u128 rhat;
#if GINT_ARCH_X86_64
            limb_type high = u[j + 3];
            if (high < v[2])
            {
                qhat = detail::divrem_u128_u64(u[j + 2], v[2], high);
                rhat = high;
            }
            else
#endif
            {
                qhat = numerator / v[2];
                rhat = numerator - qhat * v[2];
            }

            while (qhat == (static_cast<unsigned __int128>(1) << 64) || qhat * v[1] > ((rhat << 64) | u[j + 1]))
            {
                --qhat;
                rhat += v[2];
                if (rhat >= (static_cast<unsigned __int128>(1) << 64))
                    break;
            }

            // Reuse high-limb product: qhat*v[2] = numerator - rhat
            const unsigned __int128 qhat_v2 = numerator - rhat;

            unsigned __int128 borrow = 0;
            {
                unsigned __int128 p = qhat * v[0] + borrow;
                if (u[j + 0] < static_cast<limb_type>(p))
                {
                    u[j + 0] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 0]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 0] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 0]) - p);
                    borrow = p >> 64;
                }
            }
            {
                unsigned __int128 p = qhat * v[1] + borrow;
                if (u[j + 1] < static_cast<limb_type>(p))
                {
                    u[j + 1] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 1]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 1] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 1]) - p);
                    borrow = p >> 64;
                }
            }
            {
                unsigned __int128 p = qhat_v2 + borrow;
                if (u[j + 2] < static_cast<limb_type>(p))
                {
                    u[j + 2] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 2]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 2] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 2]) - p);
                    borrow = p >> 64;
                }
            }

            if (static_cast<unsigned __int128>(u[j + 3]) < borrow)
            {
                unsigned __int128 carry2 = 0;
                for (size_t i = 0; i < 3; ++i)
                {
                    unsigned __int128 t2 = static_cast<unsigned __int128>(u[j + i]) + v[i] + carry2;
                    u[j + i] = static_cast<limb_type>(t2);
                    carry2 = t2 >> 64;
                }
                u[j + 3] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 3]) + carry2);
                --qhat;
            }
            else
            {
                u[j + 3] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 3]) - borrow);
            }
            quotient.storage_.words[j] = static_cast<limb_type>(qhat);
        }
        if (WantRemainder)
            store_remainder<3>(*remainder, u.data(), shift);
        return quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a three-limb divisor. Normal operator dispatch never reaches this overload.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L < 3), Int>::type div_large_3(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    static GINT_NOINLINE Int divmod_large_single_limb_quotient(Int lhs, const Int & divisor, size_t div_limbs, Int & remainder) noexcept
    {
        if (div_limbs < 2)
        {
            remainder = lhs;
            return Int();
        }

        // For equal-length magnitudes with lhs > divisor, the estimate is exact or one too large.
        limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        if (div_limbs == limbs)
        {
            if (rem_sub_mul_limb_full_width(lhs, divisor, q))
            {
                --q;
                rem_add_divisor_full_width(lhs, divisor);
            }
        }
        else if (rem_sub_mul_limb(lhs, divisor, div_limbs, q))
        {
            --q;
            rem_add_divisor(lhs, divisor, div_limbs);
        }
        // Limbs above div_limbs were zero on entry and remain untouched.
        remainder = lhs;
        return Int(q);
    }

    static divmod_result<Int> divmod_signed_wide(const Int & dividend, const Int & divisor)
    {
        const bool lhs_neg = dividend.storage_.words[limbs - 1] >> 63;
        const bool rhs_neg = divisor.storage_.words[limbs - 1] >> 63;
        const auto result = gint::divmod(magnitude(dividend, lhs_neg), magnitude(divisor, rhs_neg));
        return {restore_sign(result.quotient, lhs_neg != rhs_neg), restore_sign(result.remainder, lhs_neg)};
    }
    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & dividend, const Int & divisor)
    {
        if (Bits < 256)
        {
            if (GINT_UNLIKELY(divisor.is_zero()))
            {
                GINT_DIVZERO_CHECK(true);
                return {Int(), dividend};
            }
            const Int quotient = dividend / divisor;
            return {quotient, dividend - quotient * divisor};
        }

        if (std::is_same<Signed, signed>::value)
            return divmod_signed_wide(dividend, divisor);

        // Keep the unsigned dispatch visible when the caller knows the divisor shape.
        if (limbs == 4 && dividend.storage_.words[limbs - 1] < divisor.storage_.words[limbs - 1])
            return {Int(), dividend};

        const size_t divisor_limbs = Int::used_limbs(divisor);
        if (GINT_UNLIKELY(divisor_limbs == 0))
        {
            GINT_DIVZERO_CHECK(true);
            return {Int(), dividend};
        }

        size_t different = limbs;
        while (different != 0 && dividend.storage_.words[different - 1] == divisor.storage_.words[different - 1])
            --different;
        if (different == 0)
            return {Int(1), Int()};
        if (dividend.storage_.words[different - 1] < divisor.storage_.words[different - 1])
            return {Int(), dividend};

        // Reuse the fixed-width power-of-two path for 256 bits to limit dispatch expansion.
        if (limbs == 4)
        {
            int shift;
            if (is_power_of_two(divisor, shift))
                return {dividend >> shift, dividend & (divisor - Int(1))};
        }

        divmod_result<Int> result;
        if (divisor_limbs == 1)
        {
            result.remainder = Int(div_mod_small(dividend, divisor.storage_.words[0], result.quotient));
            return result;
        }

        if (limbs != 4)
        {
            const limb_type top = divisor.storage_.words[divisor_limbs - 1];
            if ((top & (top - 1)) == 0)
            {
                limb_type lower = 0;
                for (size_t i = 0; i < divisor_limbs - 1; ++i)
                    lower |= divisor.storage_.words[i];
                if (lower == 0)
                {
                    const size_t shift = (divisor_limbs - 1) * 64 + __builtin_ctzll(top);
                    return {Int::shift_right_in_range(dividend, shift), dividend & (divisor - Int(1))};
                }
            }
        }

        if (divisor_limbs == 2)
            result.quotient = div_large_2<limbs, true>(dividend, divisor, &result.remainder);
        else if (divisor_limbs == 3)
            result.quotient = div_large_3<limbs, true>(dividend, divisor, &result.remainder);
        else if (limbs == 4)
            result.quotient = div_large_4<limbs, true>(dividend, divisor, &result.remainder);
        else
        {
            const size_t dividend_limbs = Int::used_limbs(dividend);
            if (dividend_limbs == divisor_limbs)
                result.quotient = divmod_large_single_limb_quotient(dividend, divisor, divisor_limbs, result.remainder);
            else
                result.quotient = divmod_large_core(dividend, divisor, divisor_limbs, dividend_limbs, result.remainder);
        }
        return result;
    }
};

template <typename Signed>
struct division_ops<128, Signed>
{
    using Int = integer<128, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;

    enum class div128_output
    {
        quotient,
        remainder,
        both
    };

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 select(u128 quotient, u128 remainder, u128 & remainder_out) noexcept
    {
        if (Output == div128_output::both)
            remainder_out = remainder;
        return Output == div128_output::remainder ? remainder : quotient;
    }

#if GINT_ARCH_X86_64
    template <div128_output Output>
    static GINT_FORCE_INLINE u128
    div_or_mod_128_two_limbs_kernel(u128 dividend, u128 divisor, limb_type high, u128 & remainder_out) noexcept
    {
        if (dividend < divisor)
            return select<Output>(0, dividend, remainder_out);
        const int shift = __builtin_clzll(high);
        const limb_type normalized_high = static_cast<limb_type>((divisor << shift) >> 64);
        // Discarding the low word of the normalized divisor rounds it down.
        // The resulting quotient is exact or one too large. Start one below
        // that estimate so its product fits, then correct using the remainder.
        // The normalized divisor is at least 2^63, above the high word of dividend >> 1.
        const u128 half = dividend >> 1;
        limb_type hi = static_cast<limb_type>(half >> 64);
        const limb_type estimate = detail::divrem_u128_u64(static_cast<limb_type>(half), normalized_high, hi) >> (63 - shift);
        const limb_type lower = estimate - 1;
        const u128 remainder = dividend - lower * divisor;
        const bool adjust = remainder >= divisor;
        return select<Output>(lower + adjust, adjust ? remainder - divisor : remainder, remainder_out);
    }

#endif

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 div128_native(u128 dividend, u128 divisor, u128 & remainder) noexcept
    {
        if (Output == div128_output::remainder)
            return dividend % divisor;
        u128 quotient = dividend / divisor;
        if (Output == div128_output::both)
        {
#if GINT_DETAIL_AARCH64_GCC
            // GCC can turn the multiply-back into a second wide runtime division.
            if (!__builtin_constant_p(divisor))
                __asm__("" : "+r"(quotient));
#endif
            remainder = dividend - quotient * divisor;
        }
        return quotient;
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

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 div128_signed_power_of_two_constant(u128 lhs, u128 rhs, u128 & remainder) noexcept
    {
        // Use the signed expression so the compiler can select the bias and
        // shift directly. Handle -1 in the unsigned domain to wrap the minimum.
        using s128 = __int128;
        if (rhs == u128(-1))
            return select<Output>(-lhs, 0, remainder);
        if (Output == div128_output::remainder)
            return u128(s128(lhs) % s128(rhs));
        const u128 quotient = u128(s128(lhs) / s128(rhs));
        if (Output == div128_output::both)
            remainder = lhs - quotient * rhs;
        return quotient;
    }

    template <div128_output Output>
    static GINT_NOINLINE u128 div_or_mod_128_by_two_limbs(u128 dividend, u128 divisor, u128 & remainder) noexcept
    {
#if GINT_ARCH_X86_64
        return div_or_mod_128_two_limbs_kernel<Output>(dividend, divisor, static_cast<limb_type>(divisor >> 64), remainder);
#else
        return div128_native<Output>(dividend, divisor, remainder);
#endif
    }

    static GINT_FORCE_INLINE bool div128_try_subtract(u128 & dividend, u128 divisor) noexcept
    {
#if GINT_DETAIL_HAS_BUILTIN(__builtin_sub_overflow) || (!GINT_DETAIL_CLANG_FRONTEND && __GNUC__ >= 5)
        // Reuse the borrow from the subtraction for both outputs.
        u128 reduced;
        const bool fits = !__builtin_sub_overflow(dividend, divisor, &reduced);
        dividend = fits ? reduced : dividend;
#else
        const bool fits = dividend >= divisor;
        if (fits)
            dividend -= divisor;
#endif
        return fits;
    }

    template <div128_output Output, bool SignedDividend>
    static GINT_FORCE_INLINE u128
    div128_power_of_two(u128 lhs, u128 mask, limb_type low, limb_type high, bool rhs_negative, u128 & remainder) noexcept
    {
        if (Output != div128_output::quotient)
        {
            const u128 tail = lhs & mask;
            remainder = SignedDividend && static_cast<__int128>(lhs) < 0 && tail != 0 ? tail - mask - 1 : tail;
        }
        if (Output == div128_output::remainder)
            return remainder;
        // Exactly one limb contains the set bit.
        const int shift = __builtin_ctzll(low | high) + (low == 0 ? 64 : 0);
        // Bias a negative dividend before shifting toward zero.
        const u128 bias = SignedDividend ? u128(static_cast<__int128>(lhs) >> 127) & mask : 0;
        const u128 biased = lhs + bias;
        const u128 quotient = SignedDividend ? u128(static_cast<__int128>(biased) >> shift) : biased >> shift;
        return rhs_negative ? -quotient : quotient;
    }

    template <div128_output Output, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE u128 div_or_mod_128_dispatch(u128 lhs_bits, u128 rhs_bits, u128 & remainder)
    {
        constexpr bool WantRemainder = Output == div128_output::remainder;
        constexpr bool WantBoth = Output == div128_output::both;
        const limb_type rhs_low = static_cast<limb_type>(rhs_bits);
        const limb_type rhs_high = static_cast<limb_type>(rhs_bits >> 64);
        const limb_type lhs_high = static_cast<limb_type>(lhs_bits >> 64);
        if (GINT_UNLIKELY((SmallDivisor ? rhs_low : rhs_low | rhs_high) == 0))
        {
            if (WantRemainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return select<Output>(0, lhs_bits, remainder);
        }

        const bool rhs_neg = SignedDivisor && (rhs_high >> 63);
        const u128 divisor = rhs_neg ? -rhs_bits : rhs_bits;
        const limb_type low = static_cast<limb_type>(divisor);
        const limb_type high = SmallDivisor ? 0 : static_cast<limb_type>(divisor >> 64);
        const limb_type mask_low = low - 1;
        const limb_type mask_high = SmallDivisor ? 0 : high - (low == 0);
        const u128 mask = (u128(mask_high) << 64) | mask_low;
        const bool power_of_two = ((low & mask_low) | (high & mask_high)) == 0;

        // A const initializer can fold __builtin_constant_p before inlining.
        bool known_divisor = __builtin_constant_p(rhs_low) && __builtin_constant_p(rhs_high);
        if (known_divisor)
        {
            // Test the narrow dividend directly so GCC can fold a zero-extended
            // load before it needs to reason about the combined 128-bit value.
            if (high != 0 && lhs_high == 0)
                return select<Output>(0, lhs_bits, remainder);
            if (!SignedDividend && !SignedDivisor)
            {
                return WantRemainder ? div128_constant_remainder(lhs_bits, rhs_bits) : div128_native<Output>(lhs_bits, rhs_bits, remainder);
            }
            if (power_of_two)
            {
                if (SignedDividend && (SignedDivisor || (high >> 63) == 0))
                    return div128_signed_power_of_two_constant<Output>(lhs_bits, rhs_bits, remainder);
                return div128_power_of_two<Output, SignedDividend>(lhs_bits, mask, low, high, rhs_neg, remainder);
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
                    return u128(negative ? (tail > 0 ? tail - int64_t(low) : tail) : residue);
                }
                const u128 magnitude = negative ? -lhs_bits : lhs_bits;
                const limb_type tail = static_cast<limb_type>(div128_constant_remainder(magnitude, low));
                return u128(static_cast<int64_t>(negative ? -tail : tail));
            }
        }
        else if (power_of_two)
            return div128_power_of_two<Output, SignedDividend>(lhs_bits, mask, low, high, rhs_neg, remainder);

        // Unsigned negation also gives the magnitude of the signed minimum without overflow.
        const bool lhs_neg = SignedDividend && (lhs_high >> 63);
        const u128 dividend = lhs_neg ? -lhs_bits : lhs_bits;
        u128 result;
        if (known_divisor)
            result = div128_native<Output>(dividend, divisor, remainder);
        else if (high == 0)
            result = div128_native<Output>(dividend, low, remainder);
        else if (lhs_high == 0)
            return select<Output>(0, lhs_bits, remainder);
        // A signed dividend cannot fit twice any non-power-of-two divisor in this band.
        else if (SignedDividend ? (high >> 62) != 0 : (high >> 63) != 0)
        {
            const bool fits = dividend >= divisor;
            result = select<Output>(fits, fits ? dividend - divisor : dividend, remainder);
        }
        else if (high >> 62)
        {
            u128 tail = dividend;
            const bool twice = div128_try_subtract(tail, divisor << 1);
            const bool once = div128_try_subtract(tail, divisor);
            result = select<Output>(2 * unsigned(twice) + unsigned(once), tail, remainder);
        }
        else
        {
#if GINT_ARCH_X86_64
            if (WantBoth)
                result = div_or_mod_128_two_limbs_kernel<Output>(dividend, divisor, high, remainder);
            else
#endif
                result = div_or_mod_128_by_two_limbs<Output>(dividend, divisor, remainder);
        }

        if (WantBoth && lhs_neg)
            remainder = -remainder;
        const bool negative = WantRemainder ? lhs_neg : lhs_neg != rhs_neg;
        return negative ? -result : result;
    }

    template <bool WantRemainder, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE Int dispatch_scalar(u128 lhs, u128 rhs)
    {
        u128 unused = 0;
        constexpr auto output = WantRemainder ? div128_output::remainder : div128_output::quotient;
        return Int(div_or_mod_128_dispatch<output, SignedDividend, SignedDivisor, SmallDivisor>(lhs, rhs, unused));
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        constexpr bool SignedScalar = detail::is_signed<T>::value;
        constexpr bool SmallDivisor = sizeof(T) <= sizeof(limb_type);
        const u128 divisor = static_cast<u128>(rhs);
        if (SmallDivisor && !Int::is_signed && SignedScalar && static_cast<__int128>(divisor) < 0)
            return dispatch_scalar<WantRemainder, false, false>(lhs.storage_.value_, divisor);
        return dispatch_scalar < WantRemainder, Int::is_signed, Int::is_signed && SignedScalar,
               SmallDivisor > (lhs.storage_.value_, divisor);
    }

    template <typename T>
    static GINT_FORCE_INLINE Int divide(const Int & lhs, T rhs)
    {
        return scalar_rhs<false>(lhs, rhs);
    }

    template <typename T>
    static GINT_FORCE_INLINE Int remainder(const Int & lhs, T rhs)
    {
        return scalar_rhs<true>(lhs, rhs);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int reverse_scalar(T lhs, const Int & rhs)
    {
        return dispatch_scalar < WantRemainder, Int::is_signed && detail::is_signed<T>::value,
               Int::is_signed > (static_cast<u128>(lhs), rhs.storage_.value_);
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & lhs, const Int & rhs)
    {
        u128 remainder = 0;
        const u128 quotient = div_or_mod_128_dispatch<div128_output::both, Int::is_signed, Int::is_signed>(
            lhs.storage_.value_, rhs.storage_.value_, remainder);
        return {Int(quotient), Int(remainder)};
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

/// Quotient and remainder produced by a single public division operation.
template <typename Integer>
struct divmod_result
{
    Integer quotient;
    Integer remainder;
};

/// Compute quotient and remainder while sharing the expensive quotient work.
///
/// At widths of 128 bits and above, retain the remainder from the division
/// kernel when available. For 64 bits, rebuild it from the quotient.
template <size_t Bits, typename Signed>
inline divmod_result<integer<Bits, Signed>> divmod(const integer<Bits, Signed> & dividend, const integer<Bits, Signed> & divisor)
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

    static bool is_min_value(const Int & value) noexcept { return Int::is_min_value(value); }

    static Int div_unsigned_path(const Int & lhs, const Int & rhs, bool negative)
    {
        return Division::div_unsigned_path(lhs, rhs, negative);
    }

    static Int div_large(Int lhs, const Int & rhs, size_t div_limbs) noexcept { return Division::div_large(lhs, rhs, div_limbs); }

    static Int rem_large(Int lhs, const Int & rhs, size_t div_limbs) noexcept { return Division::rem_large(lhs, rhs, div_limbs); }

    static Int div_large_2(Int lhs, const Int & rhs) noexcept { return Division::div_large_2(lhs, rhs); }

    static Int div_large_3(Int lhs, const Int & rhs) noexcept { return Division::div_large_3(lhs, rhs); }

    static Int div_large_4(Int lhs, const Int & rhs) noexcept { return Division::div_large_4(lhs, rhs); }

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
        size_t seed = 0;
        for (size_t i = 0; i < Int::limbs; ++i)
        {
            const size_t h = std::hash<typename Int::limb_type>()(value.storage_.limb(i));
            seed ^= h + static_cast<size_t>(0x9e3779b97f4a7c15ULL) + (seed << 6) + (seed >> 2);
        }
        return seed;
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
template <unsigned Width>
GINT_FORCE_INLINE char * write_decimal_chunk(char * end, uint64_t value) noexcept
{
    char * pos = end;
    do
    {
        *--pos = static_cast<char>('0' + (value % 10));
        value /= 10;
    } while (Width == 0 ? value != 0 : pos != end - Width);
    return pos;
}
} // namespace detail

template <size_t Bits, typename Signed>
inline std::string to_string(const integer<Bits, Signed> & v)
{
    using Int = integer<Bits, unsigned>;
    using Division = detail::division_ops<Bits, unsigned>;
    const bool neg = std::is_same<Signed, signed>::value && (v.storage_.limb(Int::limbs - 1) >> 63);
    Int tmp(v);
    if (neg)
        tmp = -tmp;
    if (!tmp)
        return "0";

    const typename Int::limb_type base = 10000000000000000000ULL; // 1e19
    const unsigned chunk_digits = 19;

    constexpr size_t max_chunks = (Bits + 62) / 63; // 10^19 exceeds 2^63.
    std::array<typename Int::limb_type, max_chunks> chunks = {{}};
    size_t chunk_count = 0;
    while (tmp)
    {
        Int q;
        const typename Int::limb_type rem = Division::template div_mod_small_constant<base>(tmp, q);
        chunks[chunk_count++] = rem;
        tmp = q;
    }

    // Write least significant chunks first into the tail of the final buffer.
    char digits[max_chunks * chunk_digits + 1];
    char * const end = digits + sizeof(digits);
    char * pos = end;
    for (size_t i = 0; i + 1 < chunk_count; ++i)
        pos = detail::write_decimal_chunk<chunk_digits>(pos, chunks[i]);
    pos = detail::write_decimal_chunk<0>(pos, chunks[chunk_count - 1]);
    if (neg)
        *--pos = '-';
    return std::string(pos, static_cast<size_t>(end - pos));
}

namespace detail
{
inline unsigned string_digit_value(char c) noexcept
{
    const unsigned value = static_cast<unsigned>(static_cast<unsigned char>(c));
    const unsigned decimal = value - static_cast<unsigned>('0');
    if (decimal <= 9u)
        return decimal;
    const unsigned alpha = (value | 0x20u) - static_cast<unsigned>('a');
    return alpha < 26u ? alpha + 10u : 36u;
}

inline unsigned hexadecimal_digit_value(unsigned value) noexcept
{
    // Full byte-domain table keeps validation and decoding to one load and one
    // range check. Constant initialization emits read-only data with no guard.
    static const unsigned char digits[256] = {
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0,    1,    2,    3,    4,    5,    6,    7,    8,    9,    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 10,
        11,   12,   13,   14,   15,   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 10,   11,   12,   13,   14,   15,   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    return digits[value];
}

inline void detect_parse_base(const char * end, const char *& pos, unsigned & base)
{
    if (base != 0 && (base < 2 || base > 36))
        GINT_THROW(std::invalid_argument("gint::from_string invalid base"));

    if (base == 0)
    {
        if (end - pos >= 2 && pos[0] == '0' && (pos[1] == 'x' || pos[1] == 'X'))
        {
            base = 16;
            pos += 2;
        }
        else if (end - pos >= 2 && pos[0] == '0' && (pos[1] == 'b' || pos[1] == 'B'))
        {
            base = 2;
            pos += 2;
        }
        else if (end - pos >= 2 && pos[0] == '0')
        {
            base = 8;
        }
        else
        {
            base = 10;
        }
        return;
    }

    if (base == 16 && end - pos >= 2 && pos[0] == '0' && (pos[1] == 'x' || pos[1] == 'X'))
        pos += 2;
    else if (base == 2 && end - pos >= 2 && pos[0] == '0' && (pos[1] == 'b' || pos[1] == 'B'))
        pos += 2;
}

inline char format_digit(unsigned digit, bool uppercase) noexcept
{
    return static_cast<char>((digit < 10) ? ('0' + digit) : ((uppercase ? 'A' : 'a') + (digit - 10)));
}

inline std::streamsize stream_padding_offset(const std::string & text, std::ios_base::fmtflags align) noexcept
{
    if (align == std::ios_base::left)
        return static_cast<std::streamsize>(text.size());
    if (align != std::ios_base::internal || text.empty())
        return 0;
    if (text[0] == '-' || text[0] == '+')
        return 1;
    if (text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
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

inline std::ostream & write_formatted_string(std::ostream & out, const std::string & text)
{
    const std::streamsize width = out.width(0);
    const std::streamsize size = static_cast<std::streamsize>(text.size());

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
        const std::streamsize before = padding ? stream_padding_offset(text, out.flags() & std::ios_base::adjustfield) : 0;
        std::streambuf & buffer = *out.rdbuf();
        if ((before && buffer.sputn(text.data(), before) != before) || (padding && !write_stream_padding(buffer, padding, out.fill()))
            || (before != size && buffer.sputn(text.data() + before, size - before) != size - before))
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

template <size_t Bits, typename Signed>
inline std::string to_base_string(const integer<Bits, Signed> & value, unsigned base, bool uppercase)
{
    if (base == 10)
        return to_string(value);

    const int high_bit = value.highest_bit();
    if (high_bit < 0)
        return "0";

    const unsigned bits_per_digit = (base == 16) ? 4 : (base == 8) ? 3 : 1;
    const unsigned mask = (1u << bits_per_digit) - 1u;
    const size_t digit_count = static_cast<size_t>(high_bit) / bits_per_digit + 1;
    std::string out(digit_count, '\0');
    char * next_digit = &out[0];

    for (size_t digit_index = digit_count; digit_index-- > 0;)
    {
        const size_t bit = digit_index * bits_per_digit;
        const size_t limb_index = bit / 64;
        const unsigned shift = static_cast<unsigned>(bit % 64);
        unsigned digit = static_cast<unsigned>((value.storage_.limb(limb_index) >> shift) & mask);
        if (shift + bits_per_digit > 64 && limb_index + 1 < integer<Bits, Signed>::limbs)
            digit |= static_cast<unsigned>(value.storage_.limb(limb_index + 1) << (64 - shift)) & mask;

        *next_digit++ = format_digit(digit, uppercase);
    }

    return out;
}

template <size_t Bits, typename Signed>
inline std::string format_stream_value(const integer<Bits, Signed> & value, const std::ios_base::fmtflags flags)
{
    const std::ios_base::fmtflags basefield = flags & std::ios_base::basefield;
    const bool uppercase = (flags & std::ios_base::uppercase) != 0;
    unsigned base = 10;
    if (basefield == std::ios_base::hex)
        base = 16;
    else if (basefield == std::ios_base::oct)
        base = 8;

    std::string text = to_base_string(value, base, uppercase);
    if (base == 10)
    {
        if ((flags & std::ios_base::showpos) && (text.empty() || text[0] != '-'))
            text.insert(text.begin(), '+');
        return text;
    }

    if ((flags & std::ios_base::showbase) && text != "0")
    {
        if (base == 16)
            text.insert(0, uppercase ? "0X" : "0x");
        else if (base == 8 && text[0] != '0')
            text.insert(text.begin(), '0');
    }
    return text;
}

template <size_t Limbs, unsigned Shift>
GINT_FORCE_INLINE void append_power_of_two_chunk(uint64_t * data, uint64_t chunk, std::true_type) noexcept
{
    for (size_t i = Limbs; i-- > 1;)
        data[i] = data[i - 1];
    data[0] = chunk;
}

template <size_t Limbs, unsigned Shift>
GINT_FORCE_INLINE void append_power_of_two_chunk(uint64_t * data, uint64_t chunk, std::false_type) noexcept
{
    const unsigned inv_shift = 64u - Shift;
    for (size_t i = Limbs; i-- > 1;)
        data[i] = (data[i] << Shift) | (data[i - 1] >> inv_shift);
    data[0] = (data[0] << Shift) | chunk;
}

template <unsigned Shift, size_t Bits>
GINT_FORCE_INLINE void append_power_of_two_chunk(integer_storage<Bits> & storage, uint64_t chunk) noexcept
{
    append_power_of_two_chunk<Bits / 64, Shift>(storage.words, chunk, std::integral_constant<bool, Shift == 64>{});
}

template <unsigned Shift>
GINT_FORCE_INLINE void append_power_of_two_chunk(native_storage & storage, uint64_t chunk) noexcept
{
    storage.value_ = (storage.value_ << Shift) | chunk;
}

template <unsigned BitsPerDigit>
GINT_FORCE_INLINE unsigned power_of_two_digit_value(char c) noexcept
{
    const unsigned value = static_cast<unsigned>(static_cast<unsigned char>(c));
    return BitsPerDigit == 4u ? hexadecimal_digit_value(value) : value - static_cast<unsigned>('0');
}

template <unsigned BitsPerDigit>
GINT_FORCE_INLINE uint64_t parse_power_of_two_digits(const char *& cursor, const char * end, uint64_t chunk = 0)
{
    constexpr unsigned base = 1u << BitsPerDigit;
    while (cursor != end)
    {
        const unsigned digit = power_of_two_digit_value<BitsPerDigit>(*cursor++);
        if (digit >= base)
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        chunk = (chunk << BitsPerDigit) | digit;
    }
    return chunk;
}

template <unsigned BitsPerDigit>
GINT_FORCE_INLINE uint64_t parse_power_of_two_chunk(const char *& cursor, size_t count)
{
    const char * const end = cursor + count;
    uint64_t chunk = 0;
    const char * const groups_end = end - count % 4u;
    while (cursor != groups_end)
    {
        unsigned digits;
        if (BitsPerDigit < 4u)
        {
            constexpr unsigned mask = (1u << BitsPerDigit) - 1u;
            constexpr unsigned byte_masks = mask * 0x01010101u;
            constexpr unsigned pair_masks = mask * 0x00010001u;
            constexpr unsigned low_pair_mask = (1u << (2u * BitsPerDigit)) - 1u;
            // On supported little-endian targets the first digit is in the low byte.
            uint32_t bytes;
            std::memcpy(&bytes, cursor, sizeof(bytes));
            if ((bytes & ~byte_masks) != static_cast<unsigned>('0') * 0x01010101u)
                GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
            const unsigned pairs = ((bytes & pair_masks) << BitsPerDigit) | ((bytes >> 8u) & pair_masks);
            digits = ((pairs & low_pair_mask) << (2u * BitsPerDigit)) | (pairs >> 16u);
        }
        else
        {
            const unsigned first = power_of_two_digit_value<BitsPerDigit>(cursor[0]);
            const unsigned second = power_of_two_digit_value<BitsPerDigit>(cursor[1]);
            const unsigned third = power_of_two_digit_value<BitsPerDigit>(cursor[2]);
            const unsigned last = power_of_two_digit_value<BitsPerDigit>(cursor[3]);
            if ((first | second | third | last) >= 16u)
                GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
            digits = (first << 12u) | (second << 8u) | (third << 4u) | last;
        }
        chunk = (chunk << (4u * BitsPerDigit)) | digits;
        cursor += 4;
    }
    return parse_power_of_two_digits<BitsPerDigit>(cursor, end, chunk);
}

template <unsigned BitsPerDigit, size_t Bits, typename Signed>
GINT_FORCE_INLINE integer<Bits, Signed> parse_power_of_two_range(const char * begin, const char * end)
{
    using Int = integer<Bits, Signed>;
    using limb_type = typename Int::limb_type;
    constexpr size_t chunk_digits = 64u / BitsPerDigit;

    Int result;
    const char * cursor = begin;
    size_t digits_left = static_cast<size_t>(end - begin);
    if (digits_left <= chunk_digits)
    {
        return Int(parse_power_of_two_digits<BitsPerDigit>(cursor, end));
    }

    size_t current_chunk_digits = digits_left % chunk_digits;
    if (current_chunk_digits == 0)
        current_chunk_digits = chunk_digits;
    bool first_chunk = true;

    while (digits_left != 0)
    {
        const limb_type chunk = parse_power_of_two_chunk<BitsPerDigit>(cursor, current_chunk_digits);

        digits_left -= current_chunk_digits;
        if (Int::limbs <= 4)
        {
            if (first_chunk)
            {
                result = chunk;
                first_chunk = false;
            }
            else
            {
                constexpr unsigned shift = static_cast<unsigned>(chunk_digits * BitsPerDigit);
                append_power_of_two_chunk<shift>(result.storage_, chunk);
            }
        }
        else if (digits_left <= Bits / BitsPerDigit)
        {
            const size_t bit_offset = digits_left * BitsPerDigit;
            if (bit_offset < Bits)
            {
                const size_t limb_index = bit_offset / 64u;
                const unsigned shift = static_cast<unsigned>(bit_offset % 64u);
                result.storage_.set_limb(limb_index, result.storage_.limb(limb_index) | (chunk << shift));
                if (shift && limb_index + 1 < Int::limbs)
                    result.storage_.set_limb(limb_index + 1, result.storage_.limb(limb_index + 1) | (chunk >> (64u - shift)));
            }
        }
        current_chunk_digits = chunk_digits;
    }
    return result;
}

template <unsigned BitsPerDigit, size_t Bits, typename Signed>
GINT_WIDE_PARSE_INLINE integer<Bits, Signed> parse_wide_power_of_two_range(const char * begin, const char * end)
{
    // GCC/x86 is sensitive to the layout of this large parser when it is
    // merged into parse_string_range. Keep wide power-of-two parsing in its
    // own code-generation unit; other compiler/architecture pairs inline it.
    return parse_power_of_two_range<BitsPerDigit, Bits, Signed>(begin, end);
}

template <unsigned BitsPerDigit, size_t Bits, typename Signed>
GINT_FORCE_INLINE integer<Bits, Signed> parse_signed_power_of_two_range(const char * begin, const char * end, bool negative)
{
    const auto result = integer<Bits, Signed>::limbs > 4 ? parse_wide_power_of_two_range<BitsPerDigit, Bits, Signed>(begin, end)
                                                         : parse_power_of_two_range<BitsPerDigit, Bits, Signed>(begin, end);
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

    // Fixed-width parsing of power-of-two bases is pure bit packing. Work from
    // 64-bit digit chunks and place them directly into the destination limbs,
    // so over-width input naturally wraps modulo 2^Bits.
    if (base == 2)
        return parse_signed_power_of_two_range<1, Bits, Signed>(pos, end, negative);
    if (base == 8)
        return parse_signed_power_of_two_range<3, Bits, Signed>(pos, end, negative);
    if (base == 16)
        return parse_signed_power_of_two_range<4, Bits, Signed>(pos, end, negative);

    // Keep digit packing and chunked multiplication in separate code-generation units.
    return Int::parse_multiply_add_range(pos, end, base, negative);
}

GINT_FORCE_INLINE uint64_t parse_decimal_chunk(const char *& cursor, size_t count)
{
    uint64_t chunk = 0;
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
GINT_FORCE_INLINE integer<Bits, Signed> integer<Bits, Signed>::parse_decimal_range(const char * cursor, const char * end, bool negative)
{
    constexpr limb_type decimal_chunk_base = UINT64_C(10000000000000000000);
    constexpr size_t decimal_chunk_digits = 19u;

    const size_t digits_left = static_cast<size_t>(end - cursor);
    const size_t first_digits = 1u + (digits_left - 1u) % decimal_chunk_digits;
    const limb_type first = detail::parse_decimal_chunk(cursor, first_digits);

    integer result(first);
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
    if (base == 10)
        return parse_decimal_range(pos, end, negative);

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
    const std::string text = detail::format_stream_value(value, out.flags());
    return detail::write_formatted_string(out, text);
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
    static void apply_locale_grouping(std::string & digits, LocaleRef loc)
    {
#    if !defined(FMT_USE_LOCALE) || FMT_USE_LOCALE
        const std::locale locale = loc.template get<std::locale>();
        const std::numpunct<char> & punct = std::use_facet<std::numpunct<char>>(locale);
        const std::string grouping = punct.grouping();
        if (grouping.empty() || digits.size() < 2)
            return;

        const char separator = punct.thousands_sep();
        std::string grouped;
        grouped.reserve(digits.size() + digits.size() / 3);

        size_t end = digits.size();
        size_t grouping_index = 0;
        while (end > 0)
        {
            const int group_size = grouping[grouping_index];
            if (group_size <= 0 || group_size == (std::numeric_limits<char>::max)())
                break;
            if (static_cast<size_t>(group_size) >= end)
                break;

            const size_t begin = end - group_size;
            if (!grouped.empty())
                grouped.insert(grouped.begin(), separator);
            grouped.insert(0, digits, begin, group_size);
            end = begin;
            if (grouping_index + 1 < grouping.size())
                ++grouping_index;
        }

        if (end > 0)
        {
            if (!grouped.empty())
                grouped.insert(grouped.begin(), separator);
            grouped.insert(0, digits, 0, end);
        }
        digits.swap(grouped);
#    else
        (void)digits;
        (void)loc;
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
        std::string prefix;
        std::string digits;
        if (presentation == 'c')
        {
            const Int magnitude = negative ? -value : value;
            digits.assign(1, static_cast<char>(static_cast<unsigned char>(magnitude)));
        }
        else if (base == 10)
        {
            digits = gint::to_string(value);
            if (!digits.empty() && digits[0] == '-')
            {
                prefix = "-";
                digits.erase(digits.begin());
            }
        }
        else
        {
            const Int magnitude = negative ? -value : value;
            digits = gint::detail::to_base_string(magnitude, base, uppercase);
            if (negative)
                prefix = "-";
        }

        if (use_localized_digits)
            apply_locale_grouping(digits, ctx.locale());

        if (presentation != 'c' && prefix.empty())
        {
            if (sign == '+')
                prefix = "+";
            else if (sign == ' ')
                prefix = " ";
        }

        if (presentation != 'c' && alternate && (digits != "0" || base == 16 || base == 2))
        {
            if (base == 16)
                prefix += uppercase ? "0X" : "0x";
            else if (base == 2)
                prefix += uppercase ? "0B" : "0b";
            else if (base == 8 && digits[0] != '0')
                prefix += "0";
        }

        const size_t size = prefix.size() + digits.size();
        const size_t padding = resolved_width > size ? resolved_width - size : 0;
        const char effective_align = (presentation == 'c' && !explicit_align && align == '>') ? '<' : align;
        const size_t left = effective_align == '<' ? 0 : effective_align == '^' ? padding / 2 : padding;
        const bool pad_after_prefix = effective_align == '=' && !use_localized_digits;
        auto out = ctx.out();
        if (!pad_after_prefix)
            out = write_fill(out, left);
        out = std::copy(prefix.begin(), prefix.end(), out);
        if (pad_after_prefix)
            out = write_fill(out, left);
        out = std::copy(digits.begin(), digits.end(), out);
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
#undef GINT_CLANG_NOINLINE
#undef GINT_NOINLINE
#undef GINT_COLD
#undef GINT_HIDDEN_VISIBILITY
#undef GINT_RESTRICT
#undef GINT_DETAIL_HAS_BUILTIN
#undef GINT_HAS_IS_CONSTANT_EVALUATED
#undef GINT_ARCH_AARCH64
#undef GINT_ARCH_X86_64
#undef GINT_DETAIL_CLANG_FRONTEND
#undef GINT_DETAIL_APPLE_CLANG
#undef GINT_DETAIL_X86_64_GCC
#undef GINT_DETAIL_X86_64_CLANG
#undef GINT_DETAIL_X86_64_CARRY_INTRINSICS
#undef GINT_DETAIL_AARCH64_GCC
#undef GINT_DETAIL_AARCH64_CLANG
#undef GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
#undef GINT_WIDE_SHIFT_INLINE
#undef GINT_WIDE_PARSE_INLINE
#undef GINT_DETAIL_GCC_TUNED_POLICY
#undef GINT_DETAIL_CLANG_TUNED_POLICY
#undef GINT_DETAIL_AARCH64_ASM_POLICY
#undef GINT_DETAIL_CONFIG_NAMESPACE_I
#undef GINT_DETAIL_CONFIG_NAMESPACE_II
#undef GINT_DETAIL_CONFIG_NAMESPACE
