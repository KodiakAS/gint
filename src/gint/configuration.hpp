#pragma once

#include "prelude.hpp"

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
