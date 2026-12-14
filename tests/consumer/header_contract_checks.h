#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#if defined(GINT_DETAIL_CONFIG_NAMESPACE) || defined(GINT_FORCE_INLINE) || defined(GINT_X86_GCC_OUTLINE)
#    error "complete header leaked a private macro"
#endif

static_assert(GINT_VERSION_MAJOR == 0, "unexpected gint major version");
static_assert(GINT_VERSION_MINOR == 9, "unexpected gint minor version");
static_assert(GINT_VERSION_PATCH == 0, "unexpected gint patch version");
static_assert(GINT_VERSION == 900, "unexpected encoded gint version");

constexpr unsigned __int128 gint_uint128_sign_bit = static_cast<unsigned __int128>(1) << 127;
static_assert(gint::UInt128() == 0 && gint::Int128() == 0, "128-bit default construction must zero all bits");
static_assert(gint::UInt128(gint_uint128_sign_bit) == gint_uint128_sign_bit, "C++11 integer construction must preserve the high bit");
static_assert(gint::Int128(-1) != ~static_cast<unsigned __int128>(0), "signed equality must preserve both mathematical values");
static_assert(gint::Int128(-1) == -1 && gint::UInt128(-1) == -1, "C++11 scalar construction and comparison must support negative values");
static_assert(sizeof(gint::Int128) == 16 && sizeof(gint::UInt128) == 16, "128-bit integers must occupy exactly sixteen bytes");
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 5
static_assert(
    __has_trivial_copy(gint::Int128) && __has_trivial_assign(gint::Int128) && __has_trivial_destructor(gint::Int128)
        && __has_trivial_copy(gint::UInt128) && __has_trivial_assign(gint::UInt128) && __has_trivial_destructor(gint::UInt128),
    "128-bit integers must retain their trivial copy operations and destructor");
#else
static_assert(
    std::is_trivially_copyable<gint::Int128>::value && std::is_trivially_copyable<gint::UInt128>::value,
    "128-bit integers must remain trivially copyable");
#endif

static_assert(
    std::is_standard_layout<gint::Int128>::value && std::is_standard_layout<gint::UInt128>::value,
    "128-bit integers must have standard layout");
static_assert(alignof(gint::Int128) == 16 && alignof(gint::UInt128) == 16, "128-bit integers require sixteen-byte alignment");

template <typename Int>
struct GintAlignedMember
{
    char prefix;
    Int value;
};
using GintInt128Member = GintAlignedMember<gint::Int128>;
using GintUInt128Member = GintAlignedMember<gint::UInt128>;
static_assert(offsetof(GintInt128Member, value) == 16 && sizeof(GintInt128Member) == 32, "signed 128-bit struct layout");
static_assert(offsetof(GintUInt128Member, value) == 16 && sizeof(GintUInt128Member) == 32, "unsigned 128-bit struct layout");

template <std::size_t Bits, std::size_t Align>
struct GintWidthLayout
{
    using Signed = gint::integer<Bits, signed>;
    using Unsigned = gint::integer<Bits, unsigned>;
    static constexpr bool value
        = sizeof(Signed) == Bits / 8 && sizeof(Unsigned) == Bits / 8 && alignof(Signed) == Align && alignof(Unsigned) == Align;
};
#if defined(__aarch64__)
constexpr std::size_t gint_wide_alignment = alignof(std::uint64_t);
#else
constexpr std::size_t gint_wide_alignment = 16;
#endif
static_assert(GintWidthLayout<64, alignof(std::uint64_t)>::value, "64-bit layout");
static_assert(GintWidthLayout<256, gint_wide_alignment>::value, "256-bit layout");
static_assert(GintWidthLayout<512, gint_wide_alignment>::value, "512-bit layout");
static_assert(GintWidthLayout<1024, gint_wide_alignment>::value, "1024-bit layout");

static_assert(gint::Int256(gint::Int128(-99)) == -99, "C++11 cross-width sign extension");
static_assert(gint::UInt128(gint::Int128(-1)) == ~static_cast<unsigned __int128>(0), "C++11 same-width bit pattern");
static_assert(gint::UInt128(gint::integer<64, signed>(-1)) == ~static_cast<unsigned __int128>(0), "C++11 native sign extension");

#if __cplusplus >= 201402L
constexpr bool check_native_constexpr()
{
    gint::UInt128 value = gint::UInt128(0x5aU) << 80U;
    const gint::UInt128 high = value;
    value |= gint::UInt128(0xcU);
    value &= high | 0xfU;
    value ^= gint::UInt128(9U);
    value >>= 80U;
    gint::Int256 widened;
    widened = gint::Int128(-99);
    return value == 0x5aU && (~high & high) == 0 && widened == -99;
}
static_assert(check_native_constexpr(), "C++14 cross-width assignment and native shift and bitwise operations");
#endif

template <typename Wide>
inline bool check_bool_shift(bool bit)
{
    const Wide value = 6;
    Wide left = value;
    Wide right = value;
    left <<= bit;
    right >>= bit;
    return left == (bit ? 12 : 6) && right == (bit ? 3 : 6) && (value << bit) == left && (value >> bit) == right;
}

inline bool check_header_contract()
{
    if (!check_bool_shift<gint::UInt128>(false) || !check_bool_shift<gint::UInt128>(true) || !check_bool_shift<gint::UInt256>(false)
        || !check_bool_shift<gint::UInt256>(true))
        return false;
    const gint::UInt128 value = 42;
    const unsigned __int128 native_lhs = (static_cast<unsigned __int128>(0x1234) << 64) | 0x5678;
    const gint::UInt128 lhs = native_lhs;
    const gint::UInt128 rhs = (static_cast<unsigned __int128>(0x12ab) << 64) | 0x9abc;
    const gint::UInt128 expected = (static_cast<unsigned __int128>(0x009f) << 64) | 0xccc4;
    const gint::integer<64, signed> negative = -42;
    const gint::UInt128 narrow = 0x1ff;
    const gint::UInt256 x = 1;
    const auto y = x >> 1;
    return static_cast<unsigned __int128>(lhs) == native_lhs && static_cast<__int128>(negative) == -42
        && static_cast<signed char>(narrow) == -1 && static_cast<unsigned char>(narrow) == 0xff && static_cast<unsigned long long>(y) == 0
        && value == gint::UInt128(42) && gint::to_string(value) == "42" && (lhs ^ rhs) == expected;
}
