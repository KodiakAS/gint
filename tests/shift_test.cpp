#include <gint/gint.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace
{
template <typename Int>
using TestAccess = gint::detail::integer_test_access<Int::bits, typename Int::signed_tag>;

template <typename Int>
Int patterned_value(uint64_t salt)
{
    Int value = 0;
    for (std::size_t i = 0; i < Int::limbs; ++i)
    {
        uint64_t limb = 0x9e3779b97f4a7c15ULL * static_cast<uint64_t>(i + 1);
        limb ^= salt + (static_cast<uint64_t>(i) << 32);
        limb ^= limb >> 29;
        TestAccess<Int>::set_limb(value, i, limb);
    }
    return value;
}

template <typename Int>
Int reference_left_shift(const Int & input, std::size_t shift)
{
    Int result = 0;
    if (shift >= Int::bits)
        return result;

    const std::size_t limb_shift = shift / 64;
    const unsigned bit_shift = static_cast<unsigned>(shift % 64);
    for (std::size_t i = 0; i < Int::limbs; ++i)
    {
        typename Int::limb_type part = 0;
        if (i >= limb_shift)
        {
            const std::size_t src = i - limb_shift;
            part = TestAccess<Int>::limb(input, src);
            if (bit_shift)
            {
                part <<= bit_shift;
                if (src)
                    part |= TestAccess<Int>::limb(input, src - 1) >> (64U - bit_shift);
            }
        }
        TestAccess<Int>::set_limb(result, i, part);
    }
    return result;
}

template <typename Int>
Int reference_right_shift(const Int & input, std::size_t shift)
{
    const bool is_signed_t = std::is_same<typename Int::signed_tag, signed>::value;
    const bool neg = is_signed_t && (TestAccess<Int>::limb(input, Int::limbs - 1) >> 63);
    const typename Int::limb_type fill = neg ? ~typename Int::limb_type(0) : typename Int::limb_type(0);

    Int result = 0;
    if (shift >= Int::bits)
    {
        for (std::size_t i = 0; i < Int::limbs; ++i)
            TestAccess<Int>::set_limb(result, i, fill);
        return result;
    }

    const std::size_t limb_shift = shift / 64;
    const unsigned bit_shift = static_cast<unsigned>(shift % 64);
    for (std::size_t i = 0; i < Int::limbs; ++i)
    {
        const std::size_t src = i + limb_shift;
        typename Int::limb_type part = fill;
        if (src < Int::limbs)
        {
            part = TestAccess<Int>::limb(input, src);
            if (bit_shift)
            {
                part >>= bit_shift;
                if (src + 1 < Int::limbs)
                    part |= TestAccess<Int>::limb(input, src + 1) << (64U - bit_shift);
                else
                    part |= fill << (64U - bit_shift);
            }
        }
        TestAccess<Int>::set_limb(result, i, part);
    }
    return result;
}

template <typename Int, typename Count>
void expect_shift_operators(const Int & value, Count shift, std::size_t effective_shift)
{
    SCOPED_TRACE(::testing::Message() << "shift=" << shift << ", value=" << gint::to_string(value));
    const Int left = reference_left_shift(value, effective_shift);
    const Int right = reference_right_shift(value, effective_shift);
    EXPECT_EQ(value << shift, left);
    EXPECT_EQ(value >> shift, right);
    Int assigned = value;
    assigned <<= shift;
    EXPECT_EQ(assigned, left);
    assigned = value;
    assigned >>= shift;
    EXPECT_EQ(assigned, right);
}

template <typename Int>
void expect_shift_matches_reference(const Int & value)
{
    const std::size_t shifts[] = {0, 1, 31, 63, 64, 65, 73, 127, 191, 255, 319, 511, 512, 513, Int::bits - 1, Int::bits, Int::bits + 1};
    for (std::size_t distance : shifts)
    {
        SCOPED_TRACE(::testing::Message() << "bits=" << +Int::bits << ", value=" << gint::to_string(value));
        expect_shift_operators(value, static_cast<int>(distance), distance);
        volatile unsigned count = static_cast<unsigned>(distance);
        expect_shift_operators(value, count, distance);
    }
}
} // namespace

#if __cplusplus >= 201402L
constexpr bool constexpr_int128_shift_boundaries()
{
    using gint::Int128;
    using gint::UInt128;
    using u128 = unsigned __int128;
    const __int128 signed_value = -((static_cast<__int128>(1) << 100) + 7);
    const u128 bits = static_cast<u128>(signed_value);
    const unsigned shifts[] = {0, 1, 63, 64, 65, 127, 128, 192};
    for (unsigned shift : shifts)
    {
        const u128 left = shift < 128 ? bits << shift : 0;
        const u128 unsigned_right = shift < 128 ? bits >> shift : 0;
        const __int128 signed_right = shift < 128 ? signed_value >> shift : -1;
        if ((UInt128(bits) << shift) != UInt128(left) || (Int128(signed_value) << shift) != Int128(left)
            || (UInt128(bits) >> shift) != UInt128(unsigned_right) || (Int128(signed_value) >> shift) != Int128(signed_right))
            return false;
    }
    return true;
}
static_assert(constexpr_int128_shift_boundaries(), "128-bit shifts with unsigned counts must remain constexpr");

constexpr gint::integer<512, unsigned> constexpr_shift_512 = gint::integer<512, unsigned>(1) << 511;
constexpr gint::integer<1024, unsigned> constexpr_shift_1024 = gint::integer<1024, unsigned>(1) << 1000;
static_assert((constexpr_shift_512 >> 511) == gint::integer<512, unsigned>(1), "512-bit right shift should stay constexpr");
static_assert((constexpr_shift_1024 >> 999) == gint::integer<1024, unsigned>(2), "1024-bit right shift should stay constexpr");
#endif

TEST(WideIntegerShift, Basic)
{
    gint::integer<128, unsigned> a = 1;
    auto left = a << 100;
    EXPECT_EQ(gint::to_string(left), "1267650600228229401496703205376");
    auto b = gint::integer<128, unsigned>(1) << 127;
    auto right = b >> 64;
    EXPECT_EQ(gint::to_string(right), "9223372036854775808");
}

TEST(WideIntegerShift, Boundary)
{
    using U256 = gint::integer<256, unsigned>;
    U256 v = 1;
    EXPECT_EQ(v << 0, v);
    EXPECT_EQ(v >> 0, v);
    EXPECT_EQ(v << 256, U256(0));
    EXPECT_EQ(v >> 256, U256(0));
    EXPECT_EQ(v << -1, v);
    EXPECT_EQ(v >> -1, v);
}

TEST(WideIntegerShift, NonPositive)
{
    gint::integer<128, unsigned> a = 42;
    auto b = a;
    b <<= 0;
    EXPECT_EQ(b, a);
    b <<= -5;
    EXPECT_EQ(b, a);
    b >>= 0;
    EXPECT_EQ(b, a);
    b >>= -7;
    EXPECT_EQ(b, a);
}

TEST(WideIntegerShift, LargeShiftAmounts)
{
    using U256 = gint::integer<256, unsigned>;
    U256 v = U256(1) << 128;

    U256 tmp = v;
    tmp <<= 256;
    EXPECT_EQ(tmp, U256(0));
    tmp = v;
    tmp <<= 320;
    EXPECT_EQ(tmp, U256(0));

    tmp = v;
    tmp >>= 256;
    EXPECT_EQ(tmp, U256(0));
    tmp = v;
    tmp >>= 320;
    EXPECT_EQ(tmp, U256(0));

    using U128 = gint::integer<128, unsigned>;
    U128 small = U128(1);
    small <<= 192;
    EXPECT_EQ(small, U128(0));
    small = U128(1);
    small >>= 192;
    EXPECT_EQ(small, U128(0));
}

TEST(WideIntegerShift, ExactBoundaryBitCounts)
{
    using U128 = gint::integer<128, unsigned>;
    using S128 = gint::integer<128, signed>;
    using U256 = gint::integer<256, unsigned>;

    using Native = unsigned __int128;
    const Native bit63 = Native(1) << 63;
    const Native bit64 = Native(1) << 64;
    EXPECT_EQ(U128(1) << 63, U128(bit63));
    EXPECT_EQ(U128(1) << 64, U128(bit64));
    EXPECT_EQ(U256(1) << 63, U256(bit63));
    EXPECT_EQ(U256(1) << 64, U256(bit64));

    const U128 top = Native(1) << 127;
    EXPECT_EQ(top >> 63, U128(bit64));
    EXPECT_EQ(top >> 64, U128(bit63));
    EXPECT_EQ(top >> 127, U128(1));
    EXPECT_EQ(top >> 128, U128(0));

    // Signed arithmetic right shift should sign-extend at boundaries
    S128 minus_one = S128(-1);
    EXPECT_EQ(minus_one >> 63, S128(-1));
    EXPECT_EQ(minus_one >> 64, S128(-1));
    EXPECT_EQ(minus_one >> 127, S128(-1));
    EXPECT_EQ(minus_one >> 128, S128(-1));
}

TEST(WideIntegerShift, Int128IntAndUnsignedShiftAmountsMatchReference)
{
    using U128 = gint::integer<128, unsigned>;
    using S128 = gint::integer<128, signed>;

    U128 unsigned_value = patterned_value<U128>(0xbadc0ffee0ddf00dULL);
    S128 signed_value = patterned_value<S128>(0x13579bdf2468ace0ULL);
    TestAccess<S128>::set_limb(signed_value, S128::limbs - 1, TestAccess<S128>::limb(signed_value, S128::limbs - 1) | (uint64_t(1) << 63));

    const int shifts[] = {-1, 0, 1, 63, 64, 65, 73, 127, 128, 192};
    for (const int shift : shifts)
    {
        const auto effective_shift = static_cast<unsigned>(shift < 0 ? 0 : shift);
        expect_shift_operators(unsigned_value, shift, effective_shift);
        expect_shift_operators(signed_value, shift, effective_shift);
        if (shift >= 0)
        {
            expect_shift_operators(unsigned_value, effective_shift, effective_shift);
            expect_shift_operators(signed_value, effective_shift, effective_shift);
        }
    }
}

TEST(WideIntegerShift, Int128SizeTShiftAmountMatchesReference)
{
    using S128 = gint::integer<128, signed>;

    S128 signed_value = patterned_value<S128>(0x0f1e2d3c4b5a6978ULL);
    TestAccess<S128>::set_limb(signed_value, S128::limbs - 1, TestAccess<S128>::limb(signed_value, S128::limbs - 1) | (uint64_t(1) << 63));

    const std::size_t shifts[] = {0, 1, 63, 64, 65, 73, 127, 128, 192};
    for (std::size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); ++i)
    {
        const std::size_t shift = shifts[i];
        EXPECT_EQ(signed_value >> shift, reference_right_shift(signed_value, shift)) << "signed right shift " << shift;
    }
}

TEST(WideIntegerShift, LongShiftAmountMatchesReference)
{
    using S128 = gint::integer<128, signed>;

    S128 signed_value = patterned_value<S128>(0x1020304050607080ULL);
    TestAccess<S128>::set_limb(signed_value, S128::limbs - 1, TestAccess<S128>::limb(signed_value, S128::limbs - 1) | (uint64_t(1) << 63));

    const long shifts[] = {0, 1, 63, 64, 65, 127, 128};
    for (std::size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); ++i)
    {
        const long shift = shifts[i];
        EXPECT_EQ(signed_value >> shift, reference_right_shift(signed_value, static_cast<std::size_t>(shift)))
            << "signed right shift " << shift;
    }
}

TEST(WideIntegerShift, ConvertedUnsignedCountsDoNotChangeSign)
{
    enum Count : unsigned
    {
        large = std::numeric_limits<unsigned>::max()
    };
    EXPECT_EQ(gint::UInt128(1) << large, 0);
    EXPECT_EQ(gint::Int128(-8) >> large, -1);
    EXPECT_EQ(gint::UInt256(1) << large, 0);
    EXPECT_EQ(gint::Int256(-8) >> large, -1);
}

TEST(WideIntegerShift, NativeLargeUnsignedShiftAmountsDoNotNarrow)
{
    using U128 = gint::integer<128, unsigned>;
    using S128 = gint::integer<128, signed>;

    const std::size_t huge = std::numeric_limits<std::size_t>::max();
    const unsigned huge_unsigned = std::numeric_limits<unsigned>::max();

    EXPECT_EQ(U128(1) << huge, U128(0));
    EXPECT_EQ(U128(1) >> huge, U128(0));
    EXPECT_EQ(S128(-8) >> huge, S128(-1));
    EXPECT_EQ(U128(1) << huge_unsigned, U128(0));
    EXPECT_EQ(U128(1) >> huge_unsigned, U128(0));
    EXPECT_EQ(S128(-8) >> huge_unsigned, S128(-1));

    U128 unsigned_value = 1;
    unsigned_value <<= huge;
    EXPECT_EQ(unsigned_value, U128(0));
    unsigned_value = 1;
    unsigned_value >>= huge_unsigned;
    EXPECT_EQ(unsigned_value, U128(0));

    S128 signed_value = -8;
    signed_value >>= huge;
    EXPECT_EQ(signed_value, S128(-1));
    signed_value = -8;
    signed_value >>= huge_unsigned;
    EXPECT_EQ(signed_value, S128(-1));
}

TEST(WideIntegerShift, Shift256WithSeparateAndAliasedStorage)
{
    const auto value = patterned_value<gint::UInt256>(0x123456789abcdef0ULL);
    const auto negative = gint::Int256(value) | std::numeric_limits<gint::Int256>::min();
    for (unsigned shift : {0u, 1u, 63u, 64u, 65u, 127u, 128u, 129u, 191u, 192u, 193u, 255u, 256u})
    {
        expect_shift_operators(value, shift, shift);
        expect_shift_operators(negative, shift, shift);
    }
}

TEST(WideIntegerShift, UInt256ExactWholeLimbRightShifts)
{
    using U256 = gint::integer<256, unsigned>;

    U256 value = U256(0x1111111111111111ULL);
    value |= U256(0x2222222222222222ULL) << 64;
    value |= U256(0x3333333333333333ULL) << 128;
    value |= U256(0x4444444444444444ULL) << 192;

    U256 by64 = U256(0x2222222222222222ULL);
    by64 |= U256(0x3333333333333333ULL) << 64;
    by64 |= U256(0x4444444444444444ULL) << 128;
    EXPECT_EQ(value >> 64, by64);

    EXPECT_EQ(value >> 192, U256(0x4444444444444444ULL));
}

TEST(WideIntegerShift, SignedRightShiftWrapper)
{
    using S128 = gint::integer<128, signed>;
    S128 v = 8;
    auto r = v >> 2; // wrapper delegates to >>= internally
    EXPECT_EQ(r, S128(2));
}

TEST(WideIntegerShift, SignedArithmeticRightShift)
{
    using S128 = gint::integer<128, signed>;
    // Basic sign-propagation within a limb
    EXPECT_EQ(S128(-8) >> 1, S128(-4));
    EXPECT_EQ(S128(-8) >> 2, S128(-2));
    EXPECT_EQ(S128(-1) >> 1, S128(-1));

    // Cross-limb: for 256-bit, shifting negative values must fill with ones
    using S256 = gint::integer<256, signed>;
    EXPECT_EQ(S256(-1) >> 65, S256(-1));
}

TEST(WideIntegerShift, WideSignedShiftCounts)
{
    using S512 = gint::integer<512, signed>;
    using S1024 = gint::integer<1024, signed>;
    const S1024 negative = -(S1024(1) << 960) + 7;
    for (int shift : {-1, 0, 64, 192, 512, 600, 960, 1024, 1025})
    {
        const auto distance = static_cast<std::size_t>(shift > 0 ? shift : 0);
        expect_shift_operators(S512(42), shift, distance);
        expect_shift_operators(S512(-42), shift, distance);
        expect_shift_operators(negative, shift, distance);
    }
}

TEST(WideIntegerShift, GenericWideUnsignedMatchesReference)
{
    expect_shift_matches_reference(patterned_value<gint::integer<128, unsigned>>(0x123456789abcdef0ULL));
    expect_shift_matches_reference(patterned_value<gint::integer<512, unsigned>>(0x0fedcba987654321ULL));
    expect_shift_matches_reference(patterned_value<gint::integer<1024, unsigned>>(0xa5a5a5a55a5a5a5aULL));
}

TEST(WideIntegerShift, GenericWideSignedRightShiftMatchesReference)
{
    using S512 = gint::integer<512, signed>;
    S512 value = patterned_value<S512>(0x4242424242424242ULL);
    TestAccess<S512>::set_limb(value, S512::limbs - 1, TestAccess<S512>::limb(value, S512::limbs - 1) | (uint64_t(1) << 63));
    expect_shift_matches_reference(value);
    using S1024 = gint::integer<1024, signed>;
    expect_shift_matches_reference(S1024(value));
    expect_shift_matches_reference(~S1024(value));
}

TEST(WideIntegerShift, Int128ClampsCountsBeforeNarrowing)
{
    using U128 = unsigned __int128;
    using S128 = __int128;
    const gint::UInt128 unsigned_value(U128(1) << 127);
    const gint::Int128 signed_value(U128(1) << 127);
    for (S128 count : {S128(INT32_MIN), S128(-1), S128(0), S128(1), S128(63), S128(64), S128(127), S128(128), S128(129), S128(1) << 64})
    {
        const auto clamped = static_cast<unsigned>(count < 0 ? 0 : count > 127 ? 127 : count);
        const gint::UInt128 logical = count >= 128 ? 0 : (U128(1) << 127) >> clamped;
        const gint::Int128 arithmetic = static_cast<S128>(U128(1) << 127) >> clamped;
        const gint::UInt128 left = count >= 128 ? 0 : (U128(1) << 127) << clamped;
        SCOPED_TRACE(testing::Message() << "count=" << gint::Int128(count));
        EXPECT_EQ(unsigned_value >> count, logical);
        EXPECT_EQ(signed_value >> count, arithmetic);
        EXPECT_EQ(unsigned_value << count, left);
        auto u = unsigned_value;
        auto s = signed_value;
        EXPECT_EQ(u >>= count, logical);
        EXPECT_EQ(s >>= count, arithmetic);
        u = unsigned_value;
        EXPECT_EQ(u <<= count, left);
    }
    const U128 huge = (U128(1) << 100) | 1;
    EXPECT_EQ(unsigned_value >> huge, 0);
    EXPECT_EQ(signed_value >> huge, -1);
    EXPECT_EQ(signed_value << huge, 0);
}
