#include <random>
#include <gint/gint.h>
#include <gtest/gtest.h>

template <typename Int>
using TestAccess = gint::detail::integer_test_access<Int::bits, typename Int::signed_tag>;

namespace
{
using u128 = unsigned __int128;

template <typename Int, typename Native, typename Divisor>
void expect_native_128_divmod(Native dividend, const Divisor & divisor)
{
    const Int lhs = dividend;
    const Int rhs(divisor);
    const Native d = static_cast<Native>(divisor);
    SCOPED_TRACE(::testing::Message() << "lhs=" << gint::to_string(lhs) << ", rhs=" << gint::to_string(rhs));
    const Int expected_quotient(dividend / d);
    const Int expected_remainder(dividend % d);
    EXPECT_EQ(lhs / divisor, expected_quotient);
    EXPECT_EQ(lhs % divisor, expected_remainder);
    const auto result = gint::divmod(lhs, rhs);
    EXPECT_EQ(result.quotient, expected_quotient);
    EXPECT_EQ(result.remainder, expected_remainder);
    EXPECT_EQ(result.quotient * rhs + result.remainder, lhs);
    // Compare magnitudes in the unsigned domain, including a signed minimum divisor.
    const u128 remainder_bits = static_cast<u128>(result.remainder);
    const u128 divisor_bits = static_cast<u128>(rhs);
    EXPECT_LT(result.remainder < Int(0) ? -remainder_bits : remainder_bits, rhs < Int(0) ? -divisor_bits : divisor_bits);
}

u128 mulhi_u128_reference(u128 a, u128 b)
{
    const u128 a0 = static_cast<uint64_t>(a);
    const u128 a1 = a >> 64;
    const u128 b0 = static_cast<uint64_t>(b);
    const u128 b1 = b >> 64;
    const u128 t0 = a0 * b0;
    const u128 t1 = a0 * b1;
    const u128 t2 = a1 * b0;
    const u128 t3 = a1 * b1;
    const u128 mid = (t0 >> 64) + static_cast<uint64_t>(t1) + static_cast<uint64_t>(t2);
    return t3 + (t1 >> 64) + (t2 >> 64) + (mid >> 64);
}
} // namespace

TEST(WideIntegerDivision, NativeSmallRemainderMatchesWordOracle)
{
    using U256 = gint::integer<256, unsigned>;
    using S256 = gint::integer<256, signed>;
    const uint64_t all = ~uint64_t(0);
    const uint64_t inputs[][4]
        = {{0, 0, 0, 0},
           {17, 0, 0, 0},
           {all, all, all, all},
           {0, 0, 0, uint64_t(1) << 63},
           {all, all, all, all >> 1},
           {0x91e5f73b6a042d87ULL, 3, 0x6a035ef981d24421ULL, 0xb394d56c008172afULL}};
    const uint32_t divisors32[] = {1, 2, 3, 0x7fffffffU, 0xffffffffU};
    const int64_t divisors64[]
        = {1, -1, 3, -3, 0x10000000003LL, -0x10000000003LL, std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max()};
    for (const auto & words : inputs)
    {
        U256 unsigned_value;
        S256 signed_value;
        uint64_t magnitude[4];
        const bool negative = (words[3] >> 63) != 0;
        uint64_t carry = negative ? 1 : 0;
        for (size_t i = 0; i < 4; ++i)
        {
            TestAccess<U256>::set_limb(unsigned_value, i, words[i]);
            TestAccess<S256>::set_limb(signed_value, i, words[i]);
            const u128 value = u128(negative ? ~words[i] : words[i]) + carry;
            magnitude[i] = static_cast<uint64_t>(value);
            carry = static_cast<uint64_t>(value >> 64);
        }
        auto remainder = [](const uint64_t * value, uint64_t divisor)
        {
            u128 rem = 0;
            for (size_t i = 4; i-- > 0;)
                rem = ((rem << 64) | value[i]) % divisor;
            return static_cast<int64_t>(rem);
        };
        for (uint32_t divisor : divisors32)
        {
            EXPECT_EQ(unsigned_value % divisor, U256(remainder(words, divisor)));
            const int64_t rem = remainder(magnitude, divisor);
            EXPECT_EQ(signed_value % divisor, S256(negative ? -rem : rem));
            if (divisor <= 0x7fffffffU)
            {
                EXPECT_EQ(signed_value % -static_cast<int32_t>(divisor), S256(negative ? -rem : rem));
            }
        }
        for (int64_t divisor : divisors64)
        {
            const uint64_t abs_divisor = divisor < 0 ? uint64_t(0) - static_cast<uint64_t>(divisor) : static_cast<uint64_t>(divisor);
            const int64_t rem = remainder(magnitude, abs_divisor);
            EXPECT_EQ(signed_value % divisor, S256(negative ? -rem : rem));
            if (divisor > 0)
            {
                EXPECT_EQ(unsigned_value % divisor, U256(remainder(words, abs_divisor)));
            }
        }
    }
}

TEST(WideIntegerDivision, MulHiU128HandlesMiddleCarry)
{
    const u128 all_bits = ~u128(0);
    const u128 got = gint::detail::mulhi_u128(all_bits, all_bits);
    const u128 expected = mulhi_u128_reference(all_bits, all_bits);

    EXPECT_EQ(got, expected);
    EXPECT_EQ(static_cast<uint64_t>(got >> 64), UINT64_MAX);
    EXPECT_EQ(static_cast<uint64_t>(got), UINT64_MAX - 1);
}

TEST(WideIntegerDivision, SmallDivMod)
{
    using UInt256 = gint::integer<256, unsigned>;
    UInt256 a = (UInt256(1) << 128) + 5;
    UInt256 b = (a << 1) + a;
    EXPECT_EQ(b / 3ULL, a);
    EXPECT_EQ(b % 3ULL, UInt256(0));

    UInt256 c = UInt256(123456789);
    UInt256 d = UInt256(864197523);
    EXPECT_EQ(d / 7ULL, c);
    EXPECT_EQ(d % 7ULL, UInt256(0));
}

TEST(WideIntegerDivision, LargeLimbDivMod)
{
    using UInt256 = gint::integer<256, unsigned>;
    UInt256 u = UInt256(1);
    u <<= 64;
    uint64_t div = 1ULL << 63;
    EXPECT_EQ(u / div, UInt256(2));
    EXPECT_EQ(u % div, UInt256(0));

    using Int256 = gint::integer<256, signed>;
    Int256 s = Int256(1);
    s <<= 64;
    EXPECT_EQ(s / div, Int256(2));
    EXPECT_EQ(s % div, Int256(0));

    s = -s;
    EXPECT_EQ(s / div, Int256(-2));
    EXPECT_EQ(s % div, Int256(0));
}

TEST(WideIntegerDivision, SignedSmallDivMod)
{
    using Int256 = gint::integer<256, signed>;
    Int256 a = 123;
    EXPECT_EQ(a / 5, Int256(24));
    EXPECT_EQ(a % 5, Int256(3));
    EXPECT_EQ(a / -5, Int256(-24));
    EXPECT_EQ(a % -5, Int256(3));
    Int256 b = -123;
    EXPECT_EQ(b / 5, Int256(-24));
    EXPECT_EQ(b % 5, Int256(-3));
    EXPECT_EQ(b / -5, Int256(24));
    EXPECT_EQ(b % -5, Int256(-3));
}

TEST(WideIntegerDivision, PublicDivModMatchesIndependentOperators)
{
    using UInt1024 = gint::integer<1024, unsigned>;
    const UInt1024 dividend = (UInt1024(1) << 1000) | (UInt1024(1) << 701) | (UInt1024(1) << 129) | UInt1024(0x123456789ULL);
    const UInt1024 divisor = (UInt1024(1) << 700) | (UInt1024(1) << 127) | UInt1024(0xFEDCBA987ULL);

    const auto result = gint::divmod(dividend, divisor);
    EXPECT_EQ(result.quotient, dividend / divisor);
    EXPECT_EQ(result.remainder, dividend % divisor);
    EXPECT_EQ(result.quotient * divisor + result.remainder, dividend);
    EXPECT_LT(result.remainder, divisor);
}

namespace
{
template <typename Int>
void expect_divmod(const Int & dividend, const Int & divisor, const Int & quotient, const Int & remainder)
{
    SCOPED_TRACE(
        ::testing::Message() << "bits=" << Int::bits << ", dividend=" << gint::to_string(dividend)
                             << ", divisor=" << gint::to_string(divisor));
    const auto result = gint::divmod(dividend, divisor);
    EXPECT_EQ(dividend / divisor, quotient);
    EXPECT_EQ(dividend % divisor, remainder);
    EXPECT_EQ(result.quotient, quotient);
    EXPECT_EQ(result.remainder, remainder);
}

template <size_t Bits>
void check_signed_divmod_boundaries()
{
    using Int = gint::integer<Bits, signed>;
    const Int min = std::numeric_limits<Int>::min();
    expect_divmod(min, Int(-1), min, Int(0));
    expect_divmod(min, Int(1), min, Int(0));
    expect_divmod(min, min, Int(1), Int(0));
    expect_divmod(Int(123), min, Int(0), Int(123));
    expect_divmod(Int(0), Int(-7), Int(0), Int(0));

    const Int maximum = std::numeric_limits<Int>::max();
    for (unsigned k = 0; k < Bits - 1; ++k)
    {
        const Int power = Int(1) << k;
        const Int q = -(Int(1) << (Bits - 1 - k));
        expect_divmod(min, power, q, Int(0));
        expect_divmod(min, -power, -q, Int(0));
        expect_divmod(min + 1, power, q + 1, 1 - power);
        expect_divmod(min + 1, -power, -q - 1, 1 - power);
        expect_divmod(maximum, power, -q - 1, power - 1);
        expect_divmod(maximum, -power, q + 1, power - 1);
    }
    expect_divmod(min + 1, min, Int(0), min + 1);
    expect_divmod(maximum, min, Int(0), maximum);

    const Int divisor = (Int(1) << (Bits < 256 ? Bits - 4 : 192)) + Int(1);
    const Int dividend = divisor * Int(5) + Int(17);
    expect_divmod(dividend, divisor, Int(5), Int(17));
    expect_divmod(dividend, -divisor, Int(-5), Int(17));
    expect_divmod(-dividend, divisor, Int(-5), Int(-17));
    expect_divmod(-dividend, -divisor, Int(5), Int(-17));
}
} // namespace

TEST(WideIntegerDivision, PublicDivModPreservesSignedEdgeSemantics)
{
    check_signed_divmod_boundaries<64>();
    check_signed_divmod_boundaries<128>();
    check_signed_divmod_boundaries<256>();
    check_signed_divmod_boundaries<512>();
    check_signed_divmod_boundaries<1024>();
}

TEST(WideIntegerDivision, SignedSmallDivMod_NegativeDivisorRegression)
{
    using Int256 = gint::integer<256, signed>;
    Int256 lhs = -7;
    Int256 rhs = -3;
    EXPECT_EQ(lhs / rhs, Int256(2));
    EXPECT_EQ(lhs % rhs, Int256(-1));
    EXPECT_EQ((lhs / rhs) * rhs + (lhs % rhs), lhs);
}

TEST(WideIntegerDivision, SignedInt128DivMod)
{
    using Int256 = gint::integer<256, signed>;
    Int256 pos = 123;
    __int128 neg = -5;
    EXPECT_EQ(pos / neg, Int256(-24));
    EXPECT_EQ(pos % neg, Int256(3));
    Int256 neg_val = -123;
    EXPECT_EQ(neg_val / neg, Int256(24));
    EXPECT_EQ(neg_val % neg, Int256(-3));

    __int128 lhs = -123;
    Int256 rhs = 5;
    EXPECT_EQ(lhs / rhs, Int256(-24));
    EXPECT_EQ(lhs % rhs, Int256(-3));

    Int256 big = (Int256(1) << 200) + 12345;
    __int128 big_div = -((static_cast<__int128>(1) << 100) + 7);
    Int256 q = big / big_div;
    Int256 r = big % big_div;
    EXPECT_EQ(q * big_div + r, big);
}

TEST(WideIntegerDivision, LongDivisionCorrection)
{
    using UInt256 = gint::integer<256, unsigned>;
    UInt256 dividend = (UInt256(1ULL << 63) << 192) | (UInt256(12345) << 128) | (UInt256(98764) << 64) | UInt256(42);
    UInt256 divisor = (UInt256(1ULL << 63) << 128) | (UInt256(12345) << 64) | UInt256(98765);
    UInt256 expected_q = UInt256(0xFFFFFFFFFFFFFFFFULL);
    UInt256 expected_r = (UInt256(1ULL << 63) << 128) | (UInt256(12344) << 64) | UInt256(98807);
    EXPECT_EQ(dividend / divisor, expected_q);
    EXPECT_EQ(dividend % divisor, expected_r);
    EXPECT_EQ((dividend / divisor) * divisor + (dividend % divisor), dividend);
    expect_divmod(dividend, divisor, expected_q, expected_r);
    using UInt512 = gint::integer<512, unsigned>;
    using UInt1024 = gint::integer<1024, unsigned>;
    expect_divmod(UInt512(dividend), UInt512(divisor), UInt512(expected_q), UInt512(expected_r));
    expect_divmod(UInt1024(dividend), UInt1024(divisor), UInt1024(expected_q), UInt1024(expected_r));
}

// --- Division/mod algorithm coverage formerly in division_algorithms_test.cpp ---

TEST(WideIntegerDivision, NegativeOperands)
{
    using W = gint::integer<128, signed>;
    auto check = [](long long lhs, long long rhs)
    {
        W wl = lhs;
        W wr = rhs;
        W q = wl / wr;
        __int128 expected = static_cast<__int128>(lhs) / static_cast<__int128>(rhs);
        EXPECT_EQ(q, W(expected));
    };
    check(-7, 3);
    check(7, -3);
    check(-8, 2);
    check(-8, -2);
    check(-1, 2);
}

TEST(WideIntegerDivision, PowerOfTwoMultiLimb)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(1) << 200);
    U256 divisor = U256(1) << 130;
    U256 q = lhs / divisor;
    EXPECT_EQ(q, U256(1) << 70);
}

TEST(WideIntegerDivision, PowerOfTwoSigned)
{
    using S256 = gint::integer<256, signed>;
    S256 lhs = S256(1) << 200;
    S256 divisor = S256(1) << 130;
    S256 q = lhs / divisor;
    EXPECT_EQ(q, S256(1) << 70);
}

TEST(WideIntegerDivision, SignedPowerOfTwoMinValue)
{
    using S128 = gint::integer<128, signed>;
    const S128 min = std::numeric_limits<S128>::min();

    const S128 expected_half = -(S128(1) << 126);
    EXPECT_EQ(min / 2, expected_half);
    EXPECT_EQ(min % 2, S128(0));

    const S128 expected_shift = -(S128(1) << 120);
    const uint64_t divisor = 1ULL << 7; // 128
    EXPECT_EQ(min / static_cast<long long>(divisor), expected_shift);
    EXPECT_EQ(min % static_cast<long long>(divisor), S128(0));

    const S128 expected_large = S128(1) << 64;
    const long long min_divisor = std::numeric_limits<long long>::min();
    EXPECT_EQ(min / min_divisor, expected_large);
    EXPECT_EQ(min % min_divisor, S128(0));
}

TEST(WideIntegerDivision, SignedMinDividedByItself)
{
    using S128 = gint::integer<128, signed>;
    const S128 min = std::numeric_limits<S128>::min();

    // 回归覆盖：在修复前，此处会返回 -1，确保测试能够捕捉该缺陷。
    EXPECT_EQ(min / min, S128(1));
    EXPECT_EQ(min % min, S128(0));
}

TEST(WideIntegerDivision, SignedNegative128EarlyReturns)
{
    using gint::Int128;
    const Int128 min = std::numeric_limits<Int128>::min();
    const __int128 divisors[] = {-((__int128(1) << 80) + 7), static_cast<__int128>(min) + 7};
    for (const __int128 rhs : divisors)
    {
        expect_native_128_divmod<Int128>(rhs + 12338, Int128(rhs));
        expect_native_128_divmod<Int128>(rhs, Int128(rhs));
    }

    EXPECT_EQ(min / Int128(-1), min);
    EXPECT_EQ(min % Int128(-1), Int128(0));
    EXPECT_EQ(min / int64_t(-1), min);
    EXPECT_EQ(min % int64_t(-1), Int128(0));
}

TEST(WideIntegerDivision, SignedSmallDivisorInt64Min)
{
    using S256 = gint::integer<256, signed>;
    const long long divisor = std::numeric_limits<long long>::min();

    {
        S256 lhs = S256(1) << 130;
        S256 q = lhs / divisor;
        S256 r = lhs % divisor;
        EXPECT_EQ(q, -(S256(1) << 67));
        EXPECT_EQ(r, S256(0));
        EXPECT_EQ(q * S256(divisor) + r, lhs);
    }

    {
        S256 lhs = (S256(1) << 130) + S256(12345);
        S256 q = lhs / divisor;
        S256 r = lhs % divisor;
        EXPECT_EQ(q, -(S256(1) << 67));
        EXPECT_EQ(r, S256(12345));
        EXPECT_EQ(q * S256(divisor) + r, lhs);
    }
}

TEST(WideIntegerDivision, UInt128Operands)
{
    using U128 = gint::integer<128, unsigned>;
    unsigned __int128 a = (static_cast<unsigned __int128>(1) << 100) + 123;
    unsigned __int128 b = (static_cast<unsigned __int128>(1) << 80) + 7;
    U128 lhs = a;
    U128 rhs = b;
    U128 q = lhs / rhs;
    unsigned __int128 expected = a / b;
    EXPECT_EQ(q, U128(expected));
}

TEST(WideIntegerDivision, Int128NormalizedTwoLimbQuotientCorrection)
{
    using gint::Int128;
    using gint::UInt128;
    for (unsigned high_bit = 0; high_bit < 62; ++high_bit)
    {
        SCOPED_TRACE(::testing::Message() << "normalization shift=" << 63 - high_bit);
        const u128 power = u128(1) << (64 + high_bit);
        const u128 d = power + 1;
        // The normalized high word discards the +1, so both dividends give estimate 2.
        const u128 dividends[] = {2 * power + 3, 2 * power};
        for (unsigned correction = 0; correction < 2; ++correction)
        {
            SCOPED_TRACE(::testing::Message() << "correction=" << correction);
            const u128 n = dividends[correction];
            EXPECT_EQ(static_cast<uint64_t>(n / d), 2u - correction);
            expect_native_128_divmod<UInt128>(n, UInt128(d));
            expect_native_128_divmod<Int128>(-static_cast<__int128>(n), Int128(-static_cast<__int128>(d)));
        }
    }
}

TEST(WideIntegerDivision, TwoLimbDivisorBoundaries128)
{
    using gint::Int128;
    using gint::UInt128;
    const u128 low = (u128(1) << 64) + 1;
    const u128 quarter = u128(1) << 126;
    const u128 half = u128(1) << 127;
    const u128 max = ~u128(0);
    // Truncating the normalized low word gives the largest possible one-limb estimate.
    EXPECT_EQ(UInt128(max) / UInt128(low), UInt128(UINT64_MAX));
    expect_native_128_divmod<UInt128>(max, UInt128(low));
    expect_native_128_divmod<UInt128>(max, UInt128(quarter - 1));
    expect_native_128_divmod<UInt128>(low - 1, UInt128(low));
    expect_native_128_divmod<UInt128>(low, UInt128(low));

    // Straddle the 64-bit estimate threshold and exercise both corrections at a large quotient.
    const u128 threshold = u128(1) << 96;
    for (const u128 d : {threshold - 1, threshold + 1})
    {
        const u128 multiple = d * UINT32_MAX;
        expect_native_128_divmod<UInt128>(multiple - 1, UInt128(d));
        expect_native_128_divmod<UInt128>(multiple, UInt128(d));
    }

    const u128 large = quarter + 1;
    for (unsigned q = 0; q < 4; ++q)
        expect_native_128_divmod<UInt128>(q * large + 7, UInt128(large));

    const __int128 signed_large = static_cast<__int128>(large);
    expect_native_128_divmod<Int128>(signed_large + 7, Int128(signed_large));
    expect_native_128_divmod<Int128>(-signed_large - 7, Int128(signed_large));

    const u128 upper_divisors[] = {half + 1, max};
    for (const u128 d : upper_divisors)
    {
        expect_native_128_divmod<UInt128>(d - 1, UInt128(d));
        expect_native_128_divmod<UInt128>(max, UInt128(d));
    }
}

TEST(WideIntegerDivision, UInt128QuotientEstimateBoundaries)
{
    using gint::UInt128;
    const u128 max = ~u128(0);
    expect_native_128_divmod<UInt128>((u128(UINT64_MAX) << 64) | 1, UInt128((u128(1) << 64) + 1));
    for (uint64_t h : {1ULL, 2ULL, 3ULL, 0xFFFFFFFFULL, 0x100000000ULL})
    {
        for (int offset : {-1, 0, 1})
        {
            volatile uint64_t low = h * h + offset;
            const u128 d = (u128(h) << 64) | low;
            const u128 multiple = max / d * d;
            expect_native_128_divmod<UInt128>(d - 1, UInt128(d));
            expect_native_128_divmod<UInt128>(multiple - 1, UInt128(d));
            expect_native_128_divmod<UInt128>(multiple, UInt128(d));
            expect_native_128_divmod<UInt128>(max, UInt128(d));
        }
    }
}

TEST(WideIntegerDivision, UInt128DivmodRetainsBothHalves)
{
    using gint::UInt128;
    volatile uint64_t three = 3;
    const auto result = gint::divmod(std::numeric_limits<UInt128>::max(), UInt128(three));
    EXPECT_EQ(result.quotient, UInt128(~u128(0) / 3));
    EXPECT_EQ(result.remainder, 0);

    const u128 radix = u128(1) << 64;
    expect_native_128_divmod<UInt128>(radix, UInt128(radix + radix / 2));
    for (uint64_t h : {UINT64_C(1), UINT64_C(3), UINT64_C(0xffffffff)})
    {
        const u128 d = (u128(h) << 64) + h * h;
        for (u128 value : {d - 1, d, ~u128(0)})
        {
            expect_native_128_divmod<UInt128>(value, UInt128(d));
            expect_native_128_divmod<UInt128>(value, UInt128(d + 1));
        }
    }
}

TEST(WideIntegerDivision, SmallDivisorFoldRetainsCarry)
{
    // Public division by two uses a shift. Exercise the shared folding
    // kernel directly so its arithmetic does not depend on that shortcut.
    using Ops = gint::detail::division_ops<128, unsigned>;
    const auto qr = Ops::div128_by_limb(~u128(0), 2);
    EXPECT_EQ(gint::UInt128(qr.quotient), gint::UInt128(~u128(0) / 2));
    EXPECT_EQ(uint64_t(qr.remainder), 1u);
}

template <typename Int, uint64_t D>
void check_constant_division(const Int & x)
{
    const auto expected = gint::divmod(x, Int(D));
    EXPECT_EQ(x / D, expected.quotient);
    EXPECT_EQ(x % D, expected.remainder);
}

TEST(WideIntegerDivision, ConstantDivisorsPreserveHighCarries)
{
    using U = gint::UInt256;
    using Wide = gint::integer<1024, unsigned>;
    const U max = std::numeric_limits<U>::max();
    const uint64_t d = UINT64_C(4294967291);
    for (const U & x : {max, max - 1, U(d) << 192, (U(d - 1) << 192) + 1, U(UINT64_MAX), U(1) << 64})
    {
        check_constant_division<U, d>(x);
        check_constant_division<U, UINT32_MAX>(x);
        check_constant_division<U, UINT64_C(10000000000000000000)>(x);
        check_constant_division<gint::Int256, UINT64_C(1000000000)>(gint::Int256(x));
        check_constant_division<Wide, d>((Wide(x) << 768) | Wide(max));
    }
    check_constant_division<Wide, d>(std::numeric_limits<Wide>::max());
}

TEST(WideIntegerDivision, UInt128ReciprocalCorrectionBoundaries)
{
    using gint::UInt128;
    constexpr u128 maximum = ~u128(0);
    const UInt128 x(maximum);
    // A power of two uses the shift path even at the top of the domain.
    EXPECT_EQ((x - 1) / 2, x >> 1);
    EXPECT_EQ(x % (UINT64_C(1) << 63), UINT64_MAX >> 1);

    // The uncorrected remainder can need 65 bits above 2^63.
    constexpr uint64_t small = (UINT64_C(1) << 63) - 1;
    constexpr uint64_t large = UINT64_C(0xc000000000000001);
    EXPECT_EQ(x / small, UInt128(maximum / small));
    EXPECT_EQ(x % small, UInt128(maximum % small));
    EXPECT_EQ(x / large, UInt128(maximum / large));
    EXPECT_EQ(x % large, UInt128(maximum % large));
}

TEST(WideIntegerDivision, Int128DivModSignsAndMinimum)
{
    using gint::Int128;
    const __int128 d = (__int128(1) << 80) + 3;
    const __int128 n = 7 * d + 5;
    for (const __int128 dividend : {n, -n})
        for (const __int128 divisor : {d, -d})
            expect_native_128_divmod<Int128>(dividend, Int128(divisor));
    expect_native_128_divmod<Int128>(-n, Int128(-n - 1));

    const Int128 minimum = std::numeric_limits<Int128>::min();
    const Int128 minus_one(-1);
    const auto result = gint::divmod(minimum, minus_one);
    EXPECT_EQ(result.quotient, minimum);
    EXPECT_EQ(result.remainder, Int128(0));
    EXPECT_EQ(minimum / minus_one, minimum);
    EXPECT_EQ(minimum % minus_one, Int128(0));
    EXPECT_EQ(result.quotient * minus_one + result.remainder, minimum);
}

TEST(WideIntegerDivision, MaxUInt128WithNarrowDivisors)
{
    const u128 maximum = ~u128(0);
    for (unsigned i = 0; i <= 32; ++i)
    {
        const uint64_t power = UINT64_C(1) << i;
        for (uint64_t d : {power - 1, power, power + 1})
        {
            if (d == 0)
                continue;
            expect_native_128_divmod<gint::UInt128>(maximum, d);
            expect_native_128_divmod<gint::UInt128>(maximum, gint::UInt128(d));
            if (d <= UINT32_MAX)
                expect_native_128_divmod<gint::UInt128>(maximum, static_cast<uint32_t>(d));
        }
    }
}

TEST(WideIntegerDivision, WidePowersOfTwoAndNeighbors)
{
    using U = gint::UInt256;
    const U maximum = ~U(0);
    for (unsigned k = 0; k < U::bits; ++k)
    {
        const U d = U(1) << k;
        expect_divmod(maximum, d, maximum >> k, d - 1);
        if (k != 0)
        {
            const U other = d + (U(1) << (k % 64 == 0 ? 0 : k - 1));
            expect_divmod(other - 1, other, U(0), other - 1);
            expect_divmod(other, other, U(1), U(0));
        }
    }
}

TEST(WideIntegerDivision, Int128PowerOfTwoDivMod)
{
    using gint::Int128;
    using gint::UInt128;
    const __int128 min = -static_cast<__int128>((u128(1) << 127) - 1) - 1;
    const __int128 value = (static_cast<__int128>(1) << 126) + (static_cast<__int128>(1) << 64) + 7;
    const unsigned bits[] = {0, 1, 63, 64, 126};
    for (const unsigned bit : bits)
    {
        const __int128 d = static_cast<__int128>(1) << bit;
        expect_native_128_divmod<UInt128>(~u128(0), UInt128(d));
        expect_native_128_divmod<Int128>(value, Int128(d));
        expect_native_128_divmod<Int128>(value, Int128(-d));
        expect_native_128_divmod<Int128>(-value, Int128(d));
        expect_native_128_divmod<Int128>(-value, Int128(-d));
    }
    expect_native_128_divmod<UInt128>(~u128(0), UInt128(u128(1) << 127));
    expect_native_128_divmod<Int128>(-value, Int128(min));
    expect_native_128_divmod<Int128>(value, Int128(min));
    expect_native_128_divmod<Int128>(min, Int128(static_cast<__int128>(1) << 126));
}

TEST(WideIntegerDivision, Int128SingleLimbDivMod)
{
    using gint::Int128;
    using gint::UInt128;
    const __int128 value = (static_cast<__int128>(1) << 100) + 0x123456789ULL;
    const uint64_t divisors[] = {(uint64_t(1) << 31) + 3, (uint64_t(1) << 63) + 7};
    for (const uint64_t d : divisors)
    {
        expect_native_128_divmod<UInt128>(~u128(0), UInt128(d));
        expect_native_128_divmod<UInt128>(~u128(0), d);
        expect_native_128_divmod<Int128>(value, Int128(d));
        expect_native_128_divmod<Int128>(-value, Int128(d));
        expect_native_128_divmod<Int128>(value, d);
        expect_native_128_divmod<Int128>(-value, d);
    }
    const int64_t d = (int64_t(1) << 62) + 7;
    expect_native_128_divmod<Int128>(value, d);
    expect_native_128_divmod<Int128>(value, -d);
    expect_native_128_divmod<Int128>(-value, d);
    expect_native_128_divmod<Int128>(-value, -d);
}

TEST(WideIntegerDivision, SmallOperandsIn256Type)
{
    using U256 = gint::integer<256, unsigned>;
    unsigned __int128 a = (static_cast<unsigned __int128>(1) << 120) + 5;
    unsigned __int128 b = (static_cast<unsigned __int128>(1) << 90) + 3;
    U256 lhs = U256(a);
    U256 rhs = U256(b);
    U256 q = lhs / rhs;
    U256 r = lhs % rhs;
    EXPECT_EQ(q * rhs + r, lhs);
}

TEST(WideIntegerDivision, LargeDivisor256)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(1) << 200) + (U256(1) << 120) + 12345;
    U256 divisor = (U256(1) << 190) + (U256(1) << 10);
    U256 q = lhs / divisor;
    U256 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
}

// Additional coverage: 64-bit non power-of-two divisors using small-divisor path
TEST(WideIntegerDivision, SmallDivisor64_NonPowerOfTwo)
{
    using U256 = gint::integer<256, unsigned>;
    const uint64_t D = 0xF123456789ABCDEFULL; // > 2^32, non power-of-two

    // n = 1 limb
    {
        U256 a = U256(0xFFFFFFFFFFFFFFFFULL);
        U256 q = a / D;
        U256 r = a % D;
        uint64_t q_ref = 0xFFFFFFFFFFFFFFFFULL / D;
        uint64_t r_ref = 0xFFFFFFFFFFFFFFFFULL % D;
        EXPECT_EQ(q, U256(q_ref));
        EXPECT_EQ(r, U256(r_ref));
        EXPECT_LT(static_cast<uint64_t>(U256(r)), D);
        EXPECT_EQ(q * U256(D) + r, a);
    }

    // Two active limbs. Exercise leading quotient digits 0, 1 and 2.
    {
        const u128 original = (u128(0x0123456789ABCDEFULL) << 64) | 0x0FEDCBA987654321ULL;
        expect_native_128_divmod<U256>(original, D);
        volatile uint64_t runtime_divisor = (uint64_t(1) << 62) + 3;
        const uint64_t d = runtime_divisor;
        for (uint64_t high : {d - 1, d, 2 * d - 1, 2 * d})
        {
            const u128 value = (u128(high) << 64) | UINT64_MAX;
            expect_native_128_divmod<U256>(value, d);
            expect_native_128_divmod<gint::integer<512, unsigned>>(value, d);
        }
    }

    // n = 3 limbs (192-bit numerator)
    {
        const uint64_t w2 = 0xAAAAAAAAAAAAAAAAULL;
        const uint64_t w1 = 0x1337133713371337ULL;
        const uint64_t w0 = 0xBADC0FFEE0DDF00DULL;
        U256 a = (U256(w2) << 128) | (U256(w1) << 64) | U256(w0);
        U256 q = a / D;
        U256 r = a % D;
        EXPECT_EQ(q * U256(D) + r, a);
        EXPECT_LT(static_cast<uint64_t>(U256(r)), D);
    }

    // n = 4 limbs (256-bit numerator)
    {
        const uint64_t w3 = 0x7FFFFFFFFFFFFFFFULL;
        const uint64_t w2 = 0x0123456789ABCDEFULL;
        const uint64_t w1 = 0x0FEDCBA987654321ULL;
        const uint64_t w0 = 0x0000000000000003ULL;
        U256 a = (U256(w3) << 192) | (U256(w2) << 128) | (U256(w1) << 64) | U256(w0);
        U256 q = a / D;
        U256 r = a % D;
        EXPECT_EQ(q * U256(D) + r, a);
        EXPECT_LT(static_cast<uint64_t>(U256(r)), D);
    }
}

TEST(WideIntegerDivision, TwoLimbFastPathMatchesGeneric)
{
    using U256 = gint::integer<256, unsigned>;
    auto make_u256 = [](uint64_t w3, uint64_t w2, uint64_t w1, uint64_t w0)
    {
        U256 x = U256(w0);
        x |= (U256(w1) << 64);
        x |= (U256(w2) << 128);
        x |= (U256(w3) << 192);
        return x;
    };

    // Two-limb divisor with high limb close to 2^63 to stress qhat estimation
    U256 divisor = (U256(1) << 127) | U256(0x4F5EAF123456789BULL);
    ASSERT_NE(divisor, U256(0));

    // A small set of diverse dividends
    U256 dividends[] = {
        make_u256(0x0123456789ABCDEFULL, 0x0FEDCBA987654321ULL, 0x0000000000000001ULL, 0xF00DFACE12345678ULL),
        make_u256(0x8000000000000000ULL, 0x7FFFFFFFFFFFFFFFULL, 0xDEADBEEFDEADBEEFULL, 0x0000000000000003ULL),
        make_u256(0x0000000000000000ULL, 0x0000000000000001ULL, 0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFEULL),
        make_u256(0xAAAAAAAAAAAAAAAAULL, 0x5555555555555555ULL, 0x1337133713371337ULL, 0xBADC0FFEE0DDF00DULL),
    };

    for (const auto & lhs : dividends)
    {
        // Reference via generic Knuth D path with div_limbs=2
        U256 q_generic = TestAccess<U256>::div_large(lhs, divisor, 2);
        // Fast path result via operator/ (which dispatches to div_large_2)
        U256 q_fast = lhs / divisor;
        // Also call the fast specialization directly
        U256 q_direct = TestAccess<U256>::div_large_2(lhs, divisor);

        EXPECT_EQ(q_fast, q_generic);
        EXPECT_EQ(q_direct, q_generic);
    }
}

// Regression: borrow-high-bit (borrow == 2^64) corner case in two-limb fast path
TEST(WideIntegerDivision, TwoLimbBorrowHighBitCritical)
{
    using U256 = gint::integer<256, unsigned>;
    auto make_u256 = [](uint64_t w3, uint64_t w2, uint64_t w1, uint64_t w0)
    {
        U256 x = U256(w0);
        x |= (U256(w1) << 64);
        x |= (U256(w2) << 128);
        x |= (U256(w3) << 192);
        return x;
    };
    // From P1: lhs / rhs where rhs is two limbs; fast path previously returned q-1
    U256 lhs = make_u256(0x8981774138e1beaeULL, 0x7e526748118bbd43ULL, 0x13b42ddfe75113d8ULL, 0x48d352f272ea0f83ULL);
    U256 rhs = make_u256(0x0000000000000000ULL, 0x0000000000000000ULL, 0xc78b9c3b4b3ccf86ULL, 0x336746e82c1b0b1bULL);

    // Reference via generic path with div_limbs=2
    U256 q_generic = TestAccess<U256>::div_large(lhs, rhs, 2);
    // Fast path result
    U256 q_fast = lhs / rhs;
    U256 q_direct = TestAccess<U256>::div_large_2(lhs, rhs);

    EXPECT_EQ(q_fast, q_generic);
    EXPECT_EQ(q_direct, q_generic);
}

TEST(WideIntegerDivision, TwoLimbBorrowLowPartCritical)
{
    using U256 = gint::integer<256, unsigned>;
    auto make_u256 = [](uint64_t w3, uint64_t w2, uint64_t w1, uint64_t w0)
    {
        U256 x = U256(w0);
        x |= (U256(w1) << 64);
        x |= (U256(w2) << 128);
        x |= (U256(w3) << 192);
        return x;
    };

    // Regression: borrow fits in 64 bits but exceeds the next limb, requiring add-back
    U256 lhs = make_u256(0xfefc33e114ad27f3ULL, 0xfcd67a5601f5602aULL, 0x48742c5441466274ULL, 0xf6153b4fa7293ff0ULL);
    U256 rhs = make_u256(0x0000000000000000ULL, 0x0000000000000000ULL, 0x885c52cdadfc8ea0ULL, 0xc1f885eafdfcb690ULL);

    U256 q_generic = TestAccess<U256>::div_large(lhs, rhs, 2);
    U256 q_fast = lhs / rhs;
    U256 q_direct = TestAccess<U256>::div_large_2(lhs, rhs);
    U256 r_generic = lhs - q_generic * rhs;
    U256 r_fast = lhs - q_fast * rhs;

    EXPECT_EQ(q_fast, q_generic);
    EXPECT_EQ(q_direct, q_generic);
    EXPECT_EQ(r_fast, r_generic);
}

TEST(WideIntegerDivision, UnsignedNegativeDivisorReinterpreted)
{
    using U256 = gint::integer<256, unsigned>;
    U256 small = 5;
    int64_t neg_one = -1;

    // Negative divisors should be reinterpreted as unsigned magnitudes, not routed through signed sign-flip logic.
    EXPECT_EQ(small / neg_one, U256(0));
    EXPECT_EQ(small % neg_one, small);

    U256 all_ones = ~U256(0);
    EXPECT_EQ(all_ones / neg_one, U256(1));
    EXPECT_EQ(all_ones % neg_one, U256(0));

    int64_t neg_two = -2;
    EXPECT_EQ(small / neg_two, U256(0));
    EXPECT_EQ(small % neg_two, small);
}

TEST(WideIntegerDivision, UnsignedNegativeDivisorSmallBuiltin)
{
    using U256 = gint::integer<256, unsigned>;
    U256 small = 5;
    int8_t neg_byte = -1;
    int16_t neg_word = -7;

    EXPECT_EQ(small / neg_byte, U256(0));
    EXPECT_EQ(small % neg_byte, small);

    EXPECT_EQ(small / neg_word, U256(0));
    EXPECT_EQ(small % neg_word, small);

    U256 all_ones = ~U256(0);
    EXPECT_EQ(all_ones / neg_byte, U256(1));
    EXPECT_EQ(all_ones % neg_byte, U256(0));
}

TEST(WideIntegerDivision, LargeShiftSubtract512)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs = (U512(1) << 400) + (U512(1) << 200) + 123456789;
    U512 divisor = (U512(1) << 350) + (U512(1) << 100) + 98765;
    U512 q = lhs / divisor;
    U512 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
}

TEST(WideIntegerDivision, SingleLimbZero)
{
    using U128 = gint::integer<128, unsigned>;
    U128 one = 1;
    auto q = one / (one + one);
    EXPECT_EQ(q, U128(0));
}

TEST(WideIntegerDivision, SingleLimbBasic)
{
    using U128 = gint::integer<128, unsigned>;
    U128 a = (U128(1) << 64) + 123;
    U128 b = 7;
    U128 q = a / b;
    U128 r = a % b;
    EXPECT_EQ(q * b + r, a);
}

TEST(WideIntegerDivision, MultiLimbZero)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = 0;
    U256 b = 123;
    EXPECT_EQ(a / b, U256(0));
    EXPECT_EQ(a % b, U256(0));
}

TEST(WideIntegerDivision, SmallDivisorShiftSub512)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs = (U512(1) << 400) + 12345;
    U512 divisor = 3;
    U512 q = lhs / divisor;
    U512 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
}

TEST(WideIntegerDivision, ZeroNumeratorLargeDivisor)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = 0;
    U256 divisor = (U256(1) << 200) + 7;
    EXPECT_EQ(lhs / divisor, U256(0));
    EXPECT_EQ(lhs % divisor, U256(0));
}

TEST(WideIntegerDivision, ZeroNumeratorLargeDivisor512)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs = 0;
    U512 divisor = (U512(1) << 400) + (U512(1) << 200) + 111;
    EXPECT_EQ(lhs / divisor, U512(0));
    EXPECT_EQ(lhs % divisor, U512(0));
}

TEST(WideIntegerDivision, LimbGreaterThanMaxSigned)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = (U256(1) << 200) + (U256(1) << 120) + 123456789ULL;
    uint64_t rhs = (1ULL << 63) + 5ULL; // > max signed 64-bit
    U256 q1 = a / rhs; // path via limb overload -> fallback to integer(rhs)
    U256 q2 = a / U256(rhs); // explicit wide division
    EXPECT_EQ(q1, q2);
    U256 r1 = a % rhs;
    U256 r2 = a % U256(rhs);
    EXPECT_EQ(r1, r2);
    EXPECT_EQ(q1 * rhs + r1, a);
}

TEST(WideIntegerDivision, U64ZeroAndNonZero)
{
    using U64 = gint::integer<64, unsigned>;
    // Zero fast-path
    U64 z = 0;
    EXPECT_EQ(z / 7ULL, U64(0));
    EXPECT_EQ(z % 7ULL, U64(0));

    // Non-zero single-limb fast path
    U64 a = (U64(1) << 63) + U64(123);
    unsigned __int128 big = (static_cast<unsigned __int128>(1) << 63) + 123;
    unsigned __int128 q = big / 7u;
    unsigned __int128 r = big % 7u;
    EXPECT_EQ(a / 7u, U64(static_cast<uint64_t>(q)));
    EXPECT_EQ(a % 7u, U64(static_cast<uint64_t>(r)));
}

TEST(WideIntegerDivision, S64DivByLimb)
{
    using S64 = gint::integer<64, signed>;
    S64 a = -((S64(1) << 62) + S64(5));
    long long d = -5;
    __int128 ai = -((static_cast<__int128>(1) << 62) + 5);
    __int128 qi = ai / d;
    __int128 ri = ai % d;
    EXPECT_EQ(a / d, S64(qi));
    EXPECT_EQ(a % d, S64(ri));
}

TEST(WideIntegerDivision, S64UnsignedInteropAboveSignedRange)
{
    using S64 = gint::integer<64, signed>;

    const S64 min = std::numeric_limits<S64>::min();
    const uint64_t signed_min_magnitude = 1ULL << 63;
    EXPECT_EQ(min / signed_min_magnitude, S64(-1));
    EXPECT_EQ(min % signed_min_magnitude, S64(0));

    const uint64_t larger_than_min_magnitude = signed_min_magnitude + 5;
    EXPECT_EQ(min / larger_than_min_magnitude, S64(0));
    EXPECT_EQ(min % larger_than_min_magnitude, min);

    const unsigned __int128 huge = static_cast<unsigned __int128>(1) << 80;
    EXPECT_EQ(S64(-123) / huge, S64(0));
    EXPECT_EQ(S64(-123) % huge, S64(-123));

    const uint64_t max_u64 = std::numeric_limits<uint64_t>::max();
    EXPECT_EQ(max_u64 / S64(2), std::numeric_limits<S64>::max());
    EXPECT_EQ(max_u64 % S64(2), S64(1));
}

TEST(WideIntegerDivision, SignedInt128ScalarKeepsItsMagnitudeWithInt64)
{
    using S64 = gint::integer<64, signed>;
    const __int128 large = __int128(1) << 64;
    for (const __int128 dividend : {large, -large, large + 1, -large - 1})
    {
        SCOPED_TRACE(gint::to_string(gint::Int128(dividend)));
        EXPECT_EQ(dividend / S64(3), S64(dividend / 3));
        EXPECT_EQ(dividend % S64(3), S64(dividend % 3));
        S64 q = -7;
        S64 r = -7;
        EXPECT_EQ(q /= dividend, S64(0));
        EXPECT_EQ(r %= dividend, S64(-7));
        EXPECT_EQ(S64(-7) / dividend, q);
        EXPECT_EQ(S64(-7) % dividend, r);
    }
    const S64 min = std::numeric_limits<S64>::min();
    const __int128 two63 = large / 2;
    EXPECT_EQ(min / two63, S64(-1));
    EXPECT_EQ(min % two63, S64(0));
    const __int128 native_min = -static_cast<__int128>((u128(1) << 127) - 1) - 1;
    EXPECT_EQ(native_min / S64(-1), S64(0));
    EXPECT_EQ(native_min % S64(-1), S64(0));
}

TEST(WideIntegerDivision, UInt64WithWideScalar)
{
    using U64 = gint::integer<64, unsigned>;
    const u128 high = u128(1) << 64;
    for (const u128 n : {high, high + 1, ~u128(0)})
    {
        SCOPED_TRACE(gint::to_string(gint::UInt128(n)));
        EXPECT_EQ(n / U64(2), U64(n / 2));
        EXPECT_EQ(n % U64(3), U64(n % 3));
        U64 q = 7, r = 7;
        EXPECT_EQ(q /= n, U64(0));
        EXPECT_EQ(r %= n, U64(7));
        EXPECT_EQ(n / U64(0), U64(0));
        EXPECT_EQ(n % U64(0), U64(n));
    }
    const __int128 negative = -static_cast<__int128>(high) - 1;
    EXPECT_EQ(negative / U64(3), U64(negative / 3));
    EXPECT_EQ(negative % U64(3), U64(negative % 3));
    const U64 max = std::numeric_limits<U64>::max();
    EXPECT_EQ(max / __int128(-2), U64(-static_cast<__int128>(UINT64_MAX) / 2));
    EXPECT_EQ(max % __int128(-2), U64(1));
}

TEST(WideIntegerDivision, CompoundDivModPreservesUnsignedPromotion)
{
    using S64 = gint::integer<64, signed>;
    const S64 min = std::numeric_limits<S64>::min();
    const uint64_t divisor = (UINT64_C(1) << 63) + 5;

    S64 quotient = min;
    quotient /= divisor;
    EXPECT_EQ(quotient, min / divisor);
    EXPECT_EQ(quotient, S64(0));

    S64 remainder = min;
    remainder %= divisor;
    EXPECT_EQ(remainder, min % divisor);
    EXPECT_EQ(remainder, min);

    const unsigned __int128 huge = static_cast<unsigned __int128>(1) << 80;
    quotient = S64(-123);
    quotient /= huge;
    EXPECT_EQ(quotient, S64(0));
    remainder = S64(-123);
    remainder %= huge;
    EXPECT_EQ(remainder, S64(-123));
}

TEST(WideIntegerDivision, CompoundDivModPreservesFloatingSpecialValues)
{
    using S64 = gint::integer<64, signed>;
    const S64 original = std::numeric_limits<S64>::max();
    const double positive_infinity = std::numeric_limits<double>::infinity();
    const double negative_infinity = -positive_infinity;
    const double nan = std::numeric_limits<double>::quiet_NaN();

    S64 value = original;
    value /= positive_infinity;
    EXPECT_EQ(value, S64(0));
    value = original;
    value /= negative_infinity;
    EXPECT_EQ(value, S64(0));

    value = original;
    value %= positive_infinity;
    EXPECT_EQ(value, original);
    value = original;
    value %= negative_infinity;
    EXPECT_EQ(value, original);

    value = original;
    EXPECT_THROW(value /= nan, std::domain_error);
    EXPECT_EQ(value, original);
    EXPECT_THROW(value %= nan, std::domain_error);
    EXPECT_EQ(value, original);

    value = S64(1000);
    value /= 3.5;
    EXPECT_EQ(value, S64(1000) / 3.5);
    value = S64(1000);
    value %= 3.5;
    EXPECT_EQ(value, S64(1000) % 3.5);
}

TEST(WideIntegerDivision, SmallOverLarge)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = 7;
    U256 divisor = (U256(1) << 200) + 3;
    EXPECT_EQ(lhs / divisor, U256(0));
    EXPECT_EQ(lhs % divisor, lhs);
}

TEST(WideIntegerDivision, QhatRhatOverflow)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(0xffffffffffffffffULL) << 192) + (U256(0xffffffffffffffffULL) << 128) + (U256(0xffffffffffffffffULL) << 64)
        + U256(0xffffffffffffffffULL);
    U256 divisor = (U256(1) << 128) + 7;
    U256 q = lhs / divisor;
    U256 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
}

TEST(WideIntegerDivision, QhatBorrowCorrection)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(0xeaea5898d5276ee7ULL) << 192) + (U256(0xb5816b74a985ab61ULL) << 128) + (U256(0x2a69acc70bf9c0efULL) << 64)
        + U256(0x105ada6b720299e3ULL);
    U256 divisor = (U256(0x88135d586a1689adULL) << 128) + (U256(0xdf26f51766faf989ULL) << 64) + U256(0x9145de05b3ab1b2cULL);
    U256 q = lhs / divisor;
    U256 r = lhs % divisor;
    U256 expected_q = (U256(1) << 64) + U256(0xb9f2aa3d006a0b15ULL);
    U256 expected_r = (U256(0x25b8b5a8f033df51ULL) << 128) + (U256(0xa12f6cbfc6b8ee40ULL) << 64) + U256(0x4b504ee61a967b47ULL);
    EXPECT_EQ(q, expected_q);
    EXPECT_EQ(r, expected_r);
    EXPECT_EQ(q * divisor + r, lhs);
}

TEST(WideIntegerDivision, QhatAdjustmentBreak)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(0xffffffffffffffffULL) << 192) + (U256(0) << 128) + (U256(0xffffffffffffffffULL) << 64) + U256(0);
    U256 rhs = (U256(1) << 128) + U256(1);
    U256 q = lhs / rhs;
    U256 r = lhs % rhs;
    EXPECT_EQ(q * rhs + r, lhs);
}

TEST(WideIntegerDivision, UInt256Division)
{
    using W = gint::integer<256, unsigned>;
    W a = (W{1} << 200) + 123456789ULL;
    uint64_t div = 987654321ULL;
    W q = a / div;
    W r = a % div;
    EXPECT_EQ(q * div + r, a);
    EXPECT_EQ(gint::to_string(q), "1627024769791889844363837995440879160110719541703693");
    EXPECT_EQ(static_cast<uint64_t>(r), 865650712ULL);
}

TEST(WideIntegerDivision, ShiftSubtractLarge)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs = (U512(1) << 384) + (U512(1) << 128) + U512(12345);
    U512 divisor = (U512(1) << 64) + U512(3);
    U512 q = lhs / divisor;
    U512 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
}

TEST(WideIntegerDivision, SignedLimbDiv)
{
    using S256 = gint::integer<256, signed>;
    S256 lhs = (S256(1) << 200) + S256(12345);
    int64_t rhs = -7;
    S256 q = lhs / rhs;
    S256 r = lhs % rhs;
    EXPECT_EQ(q * rhs + r, lhs);
}

TEST(WideIntegerDivision, Div64SingleLimbPath)
{
    using U64 = gint::integer<64, unsigned>;
    U64 a = 123456789ULL;
    U64 b = 12345ULL;
    U64 q = a / b;
    EXPECT_EQ(static_cast<uint64_t>(q), static_cast<uint64_t>(a) / static_cast<uint64_t>(b));

    U64 z = 0;
    const auto zero_division = gint::divmod(a, z);
    EXPECT_EQ(zero_division.quotient, U64(0));
    EXPECT_EQ(zero_division.remainder, a);
}

TEST(WideIntegerDivision, Div128LargeDivisorSmallQuotient)
{
    using U128 = gint::integer<128, unsigned>;
    const U128 divisor = (U128(1) << 126) + U128(7);

    EXPECT_EQ((divisor - U128(1)) / divisor, U128(0));
    for (uint64_t expected = 1; expected <= 3; ++expected)
    {
        const U128 lhs = divisor * U128(expected) + U128(11);
        EXPECT_EQ(lhs / divisor, U128(expected));
    }
}

TEST(WideIntegerDivision, DivLargeBreak)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs;
    TestAccess<U512>::set_limb(lhs, 0, 0);
    TestAccess<U512>::set_limb(lhs, 1, 0xffffffffffffffffULL);
    TestAccess<U512>::set_limb(lhs, 2, 1);
    U512 divisor;
    TestAccess<U512>::set_limb(divisor, 0, 0xffffffffffffffffULL);
    TestAccess<U512>::set_limb(divisor, 1, 0xffffffffffffffffULL);
    TestAccess<U512>::set_limb(divisor, 2, 0);
    U512 q = TestAccess<U512>::div_large(lhs, divisor, 2);
    EXPECT_EQ(static_cast<uint64_t>(q), 1ULL);
}

// Exercise div_mod_small 64-bit divisor generic path for limbs != 4 (here: 512-bit)
TEST(WideIntegerDivision, DivModSmall64GenericU512)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs = (U512(1) << 510) + (U512(1) << 384) + U512(123456789ULL);
    uint64_t div = (1ULL << 63) + 123ULL;

    U512 q = lhs / div;
    U512 r = lhs % div;
    EXPECT_EQ(q * U512(div) + r, lhs);
}

// 32-bit boundary: non-power-of-two divisor 2^32-1 and power-of-two divisor 2^32.
TEST(WideIntegerDivision, DivModSmall_32bitBoundary)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = (U256(1) << 200) + (U256(1) << 120) + U256(0xDEADBEEFULL);

    const uint64_t d32max = 0xFFFFFFFFULL;
    const uint64_t d32plus = 0x100000000ULL;

    // div = 2^32-1
    U256 q1 = a / d32max;
    U256 r1 = a % d32max;
    EXPECT_EQ(q1 * d32max + r1, a);
    EXPECT_LT(static_cast<uint64_t>(U256(r1)), d32max);

    // div = 2^32
    U256 q2 = a / d32plus;
    U256 r2 = a % d32plus;
    EXPECT_EQ(q2 * d32plus + r2, a);
    EXPECT_LT(static_cast<uint64_t>(U256(r2)), d32plus);
}

TEST(WideIntegerDivision, DivModSmall_U64Max)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = (U256(1) << 240) + (U256(1) << 128) + (U256(1) << 64) + U256(123456789ULL);
    const uint64_t d = 0xFFFFFFFFFFFFFFFFULL;
    U256 q = a / d;
    U256 r = a % d;
    EXPECT_EQ(q * d + r, a);
    EXPECT_LT(static_cast<uint64_t>(U256(r)), d);
}

namespace
{
template <typename Int, typename Divisor>
void expect_maximum_quotient_limbs(Divisor divisor)
{
    const Int expected_quotient = std::numeric_limits<Int>::max() >> 64;
    const Int expected_remainder(divisor - 1);
    // After the highest limb, every step divides (divisor - 1) * 2^64
    // + UINT64_MAX, giving the largest possible quotient limb.
    const Int dividend = (expected_remainder << (Int::bits - 64)) | expected_quotient;
    SCOPED_TRACE(::testing::Message() << "bits=" << Int::bits << ", divisor bits=" << sizeof(Divisor) * 8 << ", divisor=" << divisor);
    const auto verify = [=](const Int & value, const Int & quotient)
    {
        EXPECT_EQ(value / divisor, quotient);
        EXPECT_EQ(value % divisor, expected_remainder);
        const auto both = gint::divmod(value, Int(divisor));
        EXPECT_EQ(both.quotient, quotient);
        EXPECT_EQ(both.remainder, expected_remainder);
    };
    verify(dividend, expected_quotient);

    // With B = 2^64 the quotient is B^(limbs-1) + B-1. The leading
    // digit divides exactly, followed by zero digits, then a full digit.
    // This exercises the carry out of a delayed remainder correction.
    const size_t top = Int::bits - 64;
    verify((Int(divisor) << top) | (expected_remainder << 64) | UINT64_MAX, (Int(1) << top) | UINT64_MAX);
}

template <typename Int>
void expect_maximum_decimal_chunks()
{
    const uint64_t base = 10000000000000000000ULL;
    Int power = 1;
    for (size_t i = 0; i < Int::limbs; ++i)
        power *= base;
    SCOPED_TRACE(::testing::Message() << "bits=" << Int::bits);
    EXPECT_EQ(gint::to_string(power - Int(1)), std::string(19 * Int::limbs, '9'));
}
} // namespace

TEST(WideIntegerDivision, SingleLimbMaximumQuotientDigit)
{
    // 2^64 mod 274177 equals 274176. For 0xffffbd7f the initial
    // low half of the reciprocal needs a one-unit correction.
    for (uint32_t divisor : {uint32_t(1), uint32_t(2), uint32_t(3), uint32_t(274177), uint32_t(0xffffbd7f), UINT32_MAX})
    {
        expect_maximum_quotient_limbs<gint::UInt256>(divisor);
        expect_maximum_quotient_limbs<gint::integer<512, unsigned>>(divisor);
        expect_maximum_quotient_limbs<gint::integer<1024, unsigned>>(divisor);
    }

    const uint64_t divisors[]
        = {0x80000001ULL, 0xFFFFFFFBULL, 0x100000000ULL, 0x100000001ULL, 0x8000000000000123ULL, 10000000000000000000ULL, UINT64_MAX};
    for (uint64_t divisor : divisors)
    {
        expect_maximum_quotient_limbs<gint::UInt256>(divisor);
        expect_maximum_quotient_limbs<gint::integer<512, unsigned>>(divisor);
        expect_maximum_quotient_limbs<gint::integer<1024, unsigned>>(divisor);
    }
}

TEST(WideIntegerDivision, SignedLeadingLimbEstimate)
{
    using Int = gint::Int256;
    const Int base = Int(1) << 192;
    for (const Int & d : {base * 5, base * 5 + 1, base * 6 - 1, (base << 32) + 1})
    {
        for (int sign : {-1, 1})
        {
            const Int n = d * 3;
            expect_divmod(n - 1, sign * d, Int(sign * 2), d - 1);
            expect_divmod(n, sign * d, Int(sign * 3), Int(0));
            expect_divmod(n + 1, sign * d, Int(sign * 3), Int(1));
            expect_divmod(1 - n, sign * d, Int(-sign * 2), 1 - d);
            expect_divmod(-n, sign * d, Int(-sign * 3), Int(0));
            expect_divmod(-n - 1, sign * d, Int(-sign * 3), Int(-1));
        }
    }
}

TEST(WideIntegerDivision, SignedScalarQuotientAndRemainderAtLimbBoundary)
{
    using Int = gint::Int256;
    const Int radix = Int(1) << 64;
    const Int limit = Int(1) << 127;
    expect_divmod(-limit, Int(-1), limit, Int(0));
    expect_divmod(-limit, Int(1), -limit, Int(0));
    expect_divmod(limit - 1, Int(-1), 1 - limit, Int(0));
    EXPECT_EQ(INT64_MIN / Int(-1), radix >> 1);
    EXPECT_EQ(INT64_MIN % Int(-1), Int(0));
    EXPECT_EQ(UINT64_MAX / -radix, Int(0));
    EXPECT_EQ(UINT64_MAX % -radix, radix - 1);
    EXPECT_EQ(UINT64_MAX / (1 - radix), Int(-1));
    EXPECT_EQ(UINT64_MAX % (1 - radix), Int(0));
    const Int n = -(radix << 120) - 7;
    EXPECT_EQ(n / -8, radix << 117);
    EXPECT_EQ(n % -8, Int(-7));
    EXPECT_EQ((n + 7) / -8, radix << 117);
    EXPECT_EQ(n / INT64_MIN, Int(1) << 121);
    EXPECT_EQ(n % INT64_MIN, Int(-7));
    EXPECT_EQ(std::numeric_limits<Int>::min() / -1, std::numeric_limits<Int>::min());
}

TEST(WideIntegerDivision, WideSignedScalarRemainderKeepsDividendSign)
{
    using Int = gint::integer<1024, signed>;
    const Int dividend = (Int(1) << 900) + Int(7);
    EXPECT_EQ(dividend % int64_t(-3), Int(2));
    EXPECT_EQ((-dividend) % int32_t(3), Int(-2));
    EXPECT_EQ((-dividend) % int64_t(-3), Int(-2));
    EXPECT_EQ((-dividend) % std::numeric_limits<int64_t>::min(), Int(-7));
    EXPECT_EQ(dividend % true, Int(0));
}

TEST(WideIntegerDivision, SingleLimbMaximumDecimalChunks)
{
    expect_maximum_decimal_chunks<gint::UInt256>();
    expect_maximum_decimal_chunks<gint::integer<512, unsigned>>();
    expect_maximum_decimal_chunks<gint::integer<1024, unsigned>>();
}

// Three-limb divisor: specialized fast path must match generic Knuth-D path
TEST(WideIntegerDivision, ThreeLimbFastPathMatchesGeneric)
{
    using U256 = gint::integer<256, unsigned>;

    auto make_u256 = [](uint64_t w3, uint64_t w2, uint64_t w1, uint64_t w0)
    {
        U256 x = U256(w0);
        x |= (U256(w1) << 64);
        x |= (U256(w2) << 128);
        x |= (U256(w3) << 192);
        return x;
    };

    // Three non-zero limbs in divisor (top limb has MSB set to ensure normalization path)
    U256 divisor = (U256(0x8000000000000000ULL) << 128) | (U256(0x0123456789ABCDEFULL) << 64) | U256(0x0FEDCBA987654321ULL);
    ASSERT_NE(divisor, U256(0));

    U256 dividends[] = {
        make_u256(0, 0xFFFFFFFFFFFFFFFFULL, 0x0000000000000001ULL, 0x123456789ABCDEF0ULL),
        make_u256(0x7FFFFFFFFFFFFFFFULL, 0x0000000000000000ULL, 0xDEADBEEFDEADBEEFULL, 0xBADC0FFEE0DDF00DULL),
        make_u256(0x0123456789ABCDEFULL, 0x0FEDCBA987654321ULL, 0xCAFEBABECAFED00DULL, 0x0000000000000007ULL),
        make_u256(0x0000000000000001ULL, 0x8000000000000000ULL, 0x0000000000000000ULL, 0xFFFFFFFFFFFFFFFFULL),
    };

    for (const auto & lhs : dividends)
    {
        U256 q_generic = TestAccess<U256>::div_large(lhs, divisor, 3);
        U256 q_fast = lhs / divisor; // dispatches to div_large_3
        U256 q_direct = TestAccess<U256>::div_large_3(lhs, divisor);
        EXPECT_EQ(q_fast, q_generic);
        EXPECT_EQ(q_direct, q_generic);
    }
}

TEST(WideIntegerDivision, FourLimbFastPathMatchesGeneric)
{
    using U256 = gint::integer<256, unsigned>;

    auto make_u256 = [](uint64_t w3, uint64_t w2, uint64_t w1, uint64_t w0)
    {
        U256 x = U256(w0);
        x |= (U256(w1) << 64);
        x |= (U256(w2) << 128);
        x |= (U256(w3) << 192);
        return x;
    };

    struct Case
    {
        U256 lhs;
        U256 divisor;
    };

    Case cases[] = {
        {make_u256(0xffffffffffffffffULL, 0xfffffffffffffffeULL, 0x0123456789abcdefULL, 0xfedcba9876543210ULL),
         make_u256(0x8000000000000000ULL, 0x76543210fedcba98ULL, 0x89abcdef01234567ULL, 0x1111111111111111ULL)},
        {make_u256(0x7fffffffffffffffULL, 0xffffffffffffffffULL, 0xffffffffffffffffULL, 0xfffffffffffffffeULL),
         make_u256(0x0100000000000000ULL, 0x0000000000000001ULL, 0x0000000000000002ULL, 0x0000000000000003ULL)},
        {make_u256(0x123456789abcdef0ULL, 0x0fedcba987654321ULL, 0x5555555555555555ULL, 0xaaaaaaaaaaaaaaaaULL),
         make_u256(0xf000000000000000ULL, 0x0000000000000000ULL, 0x1111111111111111ULL, 0x2222222222222222ULL)},
        {make_u256(0x9509d6071a3fb370ULL, 0x3fe7309369c26afaULL, 0xaa5e4674e9382781ULL, 0x8dde152b630710d3ULL),
         make_u256(0x4a84eb038d1fd9b8ULL, 0x1ff39849b4e1357dULL, 0x552f233a8c25166aULL, 0xec188efbd080e66eULL)},
        {make_u256(0x03e8fffffffffff0ULL, 0xbdc0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL),
         make_u256(0x0000ffffffffffffULL, 0xfc18ffffffffffffULL, 0xffff000000000000ULL, 0x0000000000000000ULL)},
        {make_u256(0xfffffffffff4b97fULL, 0x2acaeb35c6adbe88ULL, 0x127d416f3e4cb89aULL, 0xd1a7d6787e53a11dULL),
         make_u256(0x0000000000003e5eULL, 0x5c4882044378546aULL, 0xddae4b6cded24013ULL, 0x4aacad7bee6e9099ULL)},
    };

    for (const auto & c : cases)
    {
        U256 q_generic = TestAccess<U256>::div_large(c.lhs, c.divisor, 4);
        U256 q_direct = TestAccess<U256>::div_large_4(c.lhs, c.divisor);
        U256 q_fast = c.lhs / c.divisor;
        U256 r_direct = c.lhs - q_direct * c.divisor;
        U256 r_fast = c.lhs % c.divisor;

        EXPECT_EQ(q_direct, q_generic);
        EXPECT_EQ(q_fast, q_generic);
        EXPECT_EQ(r_fast, r_direct);
        EXPECT_LT(r_direct, c.divisor);
    }
}

TEST(WideIntegerDivision, DivModSmallDivisorOne)
{
    using U256 = gint::integer<256, unsigned>;
    U256 value = (U256(1) << 192) | (U256(1) << 64) | U256(123456789ULL);
    EXPECT_EQ(value / 1, value);
    EXPECT_EQ(value % 1, U256(0));
}

TEST(WideIntegerDivision, DivModSmall32BitEstimateCorrection)
{
    using U128 = gint::integer<128, unsigned>;
    const uint64_t w1 = 0x9e5c9016ebf47b17ULL;
    const uint64_t w0 = 0xa3624895ddc28cd1ULL;
    const uint64_t d32 = 0xe3f5574bULL;

    U128 lhs = (U128(w1) << 64) | U128(w0);
    U128 q = lhs / d32;
    U128 r = lhs % d32;

    unsigned __int128 num = (static_cast<unsigned __int128>(w1) << 64) | w0;
    unsigned __int128 expected_q = num / d32;
    unsigned __int128 expected_r = num % d32;

    EXPECT_EQ(q, U128(expected_q));
    EXPECT_EQ(static_cast<uint64_t>(r), static_cast<uint64_t>(expected_r));
    EXPECT_EQ(q * d32 + r, lhs);
}

TEST(WideIntegerDivision, HighestBitZeroReturnsMinusOne)
{
    using U256 = gint::integer<256, unsigned>;
    U256 zero = 0;
    EXPECT_EQ(TestAccess<U256>::highest_bit(zero), -1);
}

TEST(WideIntegerDivision, SignedMinimumAcrossDivisorWidths)
{
    using I = gint::Int256;
    const I min = std::numeric_limits<I>::min();
    const I one(1);
    const I tail3 = (one << 100) + 9;
    const I tail4 = (one << 128) + (one << 64) + 11;
    const I d3 = (one << 180) + tail3;
    const I d4 = (one << 240) + tail4;
    const struct
    {
        I lhs, rhs, q, r;
    } cases[] = {
        {min, I(1), min, I(0)},
        {min, I(-1), min, I(0)},
        {min + 1, I(-1), std::numeric_limits<I>::max(), I(0)},
        {min, one << 120, -(one << 135), I(0)},
        {I(123), min, I(0), I(123)},
        {min, (one << 96) + 7, (I(7) << 63) - (one << 159), -(I(49) << 63)},
        {min, d3, one - (one << 75), (tail3 << 75) - d3},
        {min, d4, one - (one << 15), (tail4 << 15) - d4},
    };
    for (const auto & c : cases)
    {
        SCOPED_TRACE(::testing::Message() << "lhs=" << c.lhs << ", rhs=" << c.rhs);
        const auto qr = gint::divmod(c.lhs, c.rhs);
        EXPECT_EQ(c.lhs / c.rhs, c.q);
        EXPECT_EQ(c.lhs % c.rhs, c.r);
        EXPECT_EQ(qr.quotient, c.q);
        EXPECT_EQ(qr.remainder, c.r);
    }
}

TEST(WideIntegerDivision, UnsignedDivision_MinValueSmallType)
{
    using S128 = gint::integer<128, signed>;
    const S128 min = std::numeric_limits<S128>::min();
    S128 divisor = (S128(1) << 80) + S128(5);
    const __int128 min_native = static_cast<__int128>(static_cast<unsigned __int128>(1) << 127);
    const __int128 divisor_native = (static_cast<__int128>(1) << 80) + 5;
    const auto result = gint::divmod(min, divisor);
    EXPECT_EQ(result.quotient, S128(min_native / divisor_native));
    EXPECT_EQ(result.remainder, S128(min_native % divisor_native));
}

TEST(WideIntegerDivision, NormalizedTrialDigitBoundaries)
{
    using U = gint::UInt256;
    const U base = U(1) << 64;

    // The trial digit rounds to 2^64 before its first correction.
    const U divisor = U(UINT64_MAX) * base + 1;
    const U numerator = (U(UINT64_MAX) * base - 1) * base;
    expect_divmod(numerator, divisor, base - 1, divisor - base * 2);

    // The low product can also require an increment, with or without a prior decrement.
    for (const uint64_t high : {UINT64_C(0x8000000000000002), UINT64_C(0x9000000000000005)})
    {
        const U d = U(high) * base + 1;
        const U n = ((U(high) - 1) * base - 1) * base;
        expect_divmod(n, d, base - 2, (U(high) * 2 - base - 2) * base + 2);
    }
}

TEST(WideIntegerDivision, TwoLimbTrialDigitNeedsTwoCorrections)
{
    using U = gint::UInt256;
    const U base = U(1) << 64;
    const U d = (U(1) << 127) + base - 1;
    const U n = (base - 2) * d;
    // The top two limbs of n - 1 give base - 1, but one add-back still leaves -1.
    expect_divmod(n - 1, d, base - 3, d - 1);
    expect_divmod(n, d, base - 2, U(0));
    expect_divmod(n + 1, d, base - 2, U(1));
}

TEST(WideIntegerDivision, TrialDigitMayExceedOneLimb)
{
    using U = gint::integer<512, unsigned>;
    const U base = U(1) << 64;
    for (unsigned n = 2; n <= 7; ++n)
    {
        SCOPED_TRACE(n);
        // (d * base - 1) / d has quotient base - 1. The leading two
        // dividend limbs alone suggest base + 1.
        const U divisor = (U(1) << (64 * n - 1)) + (U(1) << (64 * (n - 1))) - 1;
        const U lhs = (divisor << 64) - 1;
        const auto qr = gint::divmod(lhs, divisor);
        EXPECT_EQ(lhs / divisor, base - 1);
        EXPECT_EQ(lhs % divisor, divisor - 1);
        EXPECT_EQ(qr.quotient, base - 1);
        EXPECT_EQ(qr.remainder, divisor - 1);
    }
}

TEST(WideIntegerDivision, DivLarge2EarlyReturnForShortDividend)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = 5;
    U256 divisor = (U256(1) << 70) + (U256(1) << 5); // two-limb divisor
    U256 q = TestAccess<U256>::div_large_2(lhs, divisor);
    EXPECT_EQ(q, U256(0));
}

TEST(WideIntegerDivision, DivLarge2StubSingleLimbType)
{
    using U64 = gint::integer<64, unsigned>;
    U64 lhs = 9;
    U64 divisor = 2;
    EXPECT_EQ(TestAccess<U64>::div_large_2(lhs, divisor), lhs / divisor);
}

TEST(WideIntegerDivision, Div128TwoLimbDivisor)
{
    using U128 = gint::UInt128;
    const U128 divisor = (U128(1) << 64) + 3;
    const U128 expected = U128(1) << 32;
    const U128 dividend = divisor * expected + 5;
    EXPECT_EQ(dividend / divisor, expected);
    EXPECT_EQ(dividend % divisor, U128(5));
}

TEST(WideIntegerDivision, DivLargeGeneric_AddbackBranch)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs;
    TestAccess<U256>::set_limb(lhs, 0, 15319920140141428228ULL);
    TestAccess<U256>::set_limb(lhs, 1, 6844823494456829948ULL);
    TestAccess<U256>::set_limb(lhs, 2, 8650597808387393596ULL);
    TestAccess<U256>::set_limb(lhs, 3, 16347772628613761532ULL);

    U256 divisor;
    TestAccess<U256>::set_limb(divisor, 0, 2642655789404796171ULL);
    TestAccess<U256>::set_limb(divisor, 1, 12954822196855299360ULL);
    TestAccess<U256>::set_limb(divisor, 2, 10810217670908235955ULL);

    U256 q = TestAccess<U256>::div_large(lhs, divisor, 3);
    U256 expected = lhs / divisor;
    EXPECT_EQ(q, expected);
    U256 r = lhs - q * divisor;
    EXPECT_LT(r, divisor);
}

TEST(WideIntegerDivision, DivLargeGenericConstructedAddbackBranch)
{
    using U512 = gint::integer<512, unsigned>;

    // lhs is q_digit * divisor - 1 with a normalized three-limb divisor. The
    // first quotient estimate is one too high, so Knuth's add-back path runs.
    constexpr uint64_t q_digit = 2513787319205155663ULL;

    U512 lhs;
    TestAccess<U512>::set_limb(lhs, 0, 7865594366602207753ULL);
    TestAccess<U512>::set_limb(lhs, 1, 14317669559219201549ULL);
    TestAccess<U512>::set_limb(lhs, 2, 18061272594500877176ULL);
    TestAccess<U512>::set_limb(lhs, 3, 1890733067841405531ULL);

    U512 divisor;
    TestAccess<U512>::set_limb(divisor, 0, 13930160852258120406ULL);
    TestAccess<U512>::set_limb(divisor, 1, 11788048577503494824ULL);
    TestAccess<U512>::set_limb(divisor, 2, 13874630024467741450ULL);

    U512 q = TestAccess<U512>::div_large(lhs, divisor, 3);
    EXPECT_EQ(q, U512(q_digit - 1));
    EXPECT_EQ(lhs - q * divisor, divisor - U512(1));
}

TEST(WideIntegerDivision, RemLargeGenericMatchesQuotientRemainder)
{
    using U512 = gint::integer<512, unsigned>;

    const U512 lhs = (U512(1) << 511) - U512(12345);
    const U512 full_width_divisor = (U512(1) << 470) + U512(987654321);
    const U512 seven_limb_divisor = (U512(1) << 436) + U512(123456789);

    {
        const U512 q = TestAccess<U512>::div_large(lhs, full_width_divisor, 8);
        const U512 r = TestAccess<U512>::rem_large(lhs, full_width_divisor, 8);
        EXPECT_EQ(q * full_width_divisor + r, lhs);
        EXPECT_LT(r, full_width_divisor);
    }

    {
        const U512 q = TestAccess<U512>::div_large(lhs, seven_limb_divisor, 7);
        const U512 r = TestAccess<U512>::rem_large(lhs, seven_limb_divisor, 7);
        EXPECT_EQ(q * seven_limb_divisor + r, lhs);
        EXPECT_LT(r, seven_limb_divisor);
    }
}

TEST(WideIntegerDivision, SignedLargeModuloMatchesQuotientRemainder)
{
    using I512 = gint::integer<512, signed>;

    const I512 divisor = (I512(1) << 470) + I512(987654321);
    const I512 magnitude = (I512(1) << 510) + I512(12345);
    const I512 lhs = -magnitude;

    const I512 q = lhs / divisor;
    const I512 r = lhs % divisor;
    EXPECT_EQ(q * divisor + r, lhs);
    EXPECT_LT(r, I512(0));
    EXPECT_GT(r, -divisor);
}

TEST(WideIntegerDivision, DivLarge3EarlyReturnWhenDividendShorter)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = 5;
    U256 divisor;
    TestAccess<U256>::set_limb(divisor, 0, 1);
    TestAccess<U256>::set_limb(divisor, 1, 2);
    TestAccess<U256>::set_limb(divisor, 2, static_cast<uint64_t>(1ULL << 63)); // keep three-limb divisor

    EXPECT_EQ(TestAccess<U256>::div_large_3(lhs, divisor), U256(0));
}

TEST(WideIntegerDivision, DivLarge2Generic_AddbackBranch)
{
    using U512 = gint::integer<512, unsigned>;
    U512 lhs;
    TestAccess<U512>::set_limb(lhs, 0, 14627284802991019572ULL);
    TestAccess<U512>::set_limb(lhs, 1, 10210465436952577038ULL);
    TestAccess<U512>::set_limb(lhs, 2, 4609778614729378691ULL);
    TestAccess<U512>::set_limb(lhs, 3, 7741901622370343826ULL);
    TestAccess<U512>::set_limb(lhs, 4, 10933104939142465497ULL);

    U512 divisor;
    TestAccess<U512>::set_limb(divisor, 0, 13705805734369151841ULL);
    TestAccess<U512>::set_limb(divisor, 1, 12445310395029312220ULL);

    U512 q = TestAccess<U512>::div_large_2(lhs, divisor);
    U512 expected = lhs / divisor;
    EXPECT_EQ(q, expected);
    U512 r = lhs - q * divisor;
    EXPECT_LT(r, divisor);
}

TEST(WideIntegerDivision, DivLarge2GenericLoopUpwardAndAddback)
{
    using U512 = gint::integer<512, unsigned>;

    // Fixed operands that exercise the n != 4 two-limb loop's upward qhat
    // correction and add-back path.
    U512 lhs;
    TestAccess<U512>::set_limb(lhs, 0, 6295741537884838863ULL);
    TestAccess<U512>::set_limb(lhs, 1, 14138627545845163593ULL);
    TestAccess<U512>::set_limb(lhs, 2, 6391316625312145471ULL);
    TestAccess<U512>::set_limb(lhs, 3, 15338468070455510617ULL);
    TestAccess<U512>::set_limb(lhs, 4, 7382200937827080594ULL);
    TestAccess<U512>::set_limb(lhs, 5, 11782123156758599754ULL);
    TestAccess<U512>::set_limb(lhs, 6, 13632931721610285019ULL);
    TestAccess<U512>::set_limb(lhs, 7, 11884197023051099476ULL);

    U512 divisor;
    TestAccess<U512>::set_limb(divisor, 0, 17513998343136139140ULL);
    TestAccess<U512>::set_limb(divisor, 1, 6443127926368659239ULL);

    U512 q = TestAccess<U512>::div_large_2(lhs, divisor);
    U512 expected = TestAccess<U512>::div_large(lhs, divisor, 2);
    EXPECT_EQ(q, expected);
    U512 r = lhs - q * divisor;
    EXPECT_LT(r, divisor);
}

TEST(WideIntegerDivision, IntegerModIntegerMultiLimb)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(1) << 200) + (U256(1) << 128) + U256(987654321ULL);
    U256 rhs = (U256(1) << 150) + U256(12345);
    U256 q = lhs / rhs;
    U256 r = lhs % rhs;
    EXPECT_EQ(q * rhs + r, lhs);
    EXPECT_LT(r, rhs);

    using S256 = gint::integer<256, signed>;
    S256 s_lhs = -S256(123456789012345ULL);
    S256 s_rhs = S256(98765);
    S256 s_q = s_lhs / s_rhs;
    S256 s_r = s_lhs % s_rhs;
    EXPECT_EQ(s_q * s_rhs + s_r, s_lhs);
    EXPECT_LT(s_r, s_rhs);
}

TEST(WideIntegerDivision, MinValueUnsignedPathSignCorrection)
{
    using S256 = gint::integer<256, signed>;
    const S256 min = std::numeric_limits<S256>::min();
    S256 divisor = S256(7);

    S256 q = min / divisor;
    S256 r = min % divisor;
    const bool q_negative = static_cast<int64_t>(TestAccess<S256>::limb(q, S256::limbs - 1) >> 63) != 0;
    EXPECT_TRUE(q_negative);
    EXPECT_EQ(q * divisor + r, min);

    S256 neg_divisor = -divisor;
    S256 q2 = min / neg_divisor;
    S256 r2 = min % neg_divisor;
    const bool q2_negative = static_cast<int64_t>(TestAccess<S256>::limb(q2, S256::limbs - 1) >> 63) != 0;
    EXPECT_FALSE(q2_negative);
    EXPECT_EQ(q2 * neg_divisor + r2, min);
}

TEST(WideIntegerDivision, DivLarge3QhatAdjustmentBreak)
{
    using U256 = gint::integer<256, unsigned>;

    // Fixed operands that force the three-limb qhat adjustment loop to stop
    // after the carry crosses one base limb.
    U256 lhs;
    TestAccess<U256>::set_limb(lhs, 0, 6565772855194965757ULL);
    TestAccess<U256>::set_limb(lhs, 1, 6890790792660555462ULL);
    TestAccess<U256>::set_limb(lhs, 2, 7302078116051201395ULL);
    TestAccess<U256>::set_limb(lhs, 3, 7241624559238170523ULL);

    U256 divisor;
    TestAccess<U256>::set_limb(divisor, 0, 6958441993705679365ULL);
    TestAccess<U256>::set_limb(divisor, 1, 17057296535633014190ULL);
    TestAccess<U256>::set_limb(divisor, 2, 8175714336819284825ULL);

    U256 q = TestAccess<U256>::div_large_3(lhs, divisor);
    U256 expected = TestAccess<U256>::div_large(lhs, divisor, 3);
    EXPECT_EQ(q, expected);
    U256 r = lhs - q * divisor;
    EXPECT_LT(r, divisor);
}

TEST(WideIntegerDivision, PublicDivModUnsignedBoundaries)
{
    using U = gint::UInt256;
    // One representative per divisor limb count; normalization sweeps live in differential.
    const U divisors[] = {U(13), (U(1) << 64) + U(3), (U(1) << 128) + U(3), (U(1) << 192) + U(3)};
    for (const U & divisor : divisors)
    {
        SCOPED_TRACE(::testing::Message() << "divisor=" << gint::to_string(divisor));
        const U dividends[] = {U(0), U(7), divisor - U(1), divisor};
        for (const U & dividend : dividends)
        {
            SCOPED_TRACE(::testing::Message() << "dividend=" << gint::to_string(dividend));
            const auto result = gint::divmod(dividend, divisor);
            EXPECT_EQ(result.quotient, dividend == divisor ? U(1) : U(0));
            EXPECT_EQ(result.remainder, dividend == divisor ? U(0) : dividend);
        }
    }
}

namespace
{
template <size_t Bits>
void check_wide_unsigned_divmod()
{
    using U = gint::integer<Bits, unsigned>;
    const U base = U(1) << 64;
    const U dense4 = (U(1) << 192) + U(1);
    expect_divmod((base + U(1)) * dense4 + U(17), dense4, base + U(1), U(17));

    // Each effective divisor length, including a full-width divisor.
    for (size_t n = 1; n <= Bits / 64; ++n)
    {
        SCOPED_TRACE(::testing::Message() << "divisor limbs=" << n);
        const U divisor = (U(1) << (64 * n - 4)) + U(3);
        expect_divmod(U(5) * divisor + U(17), divisor, U(5), U(17));
    }
    const U dividend = (U(1) << (Bits - 1)) + U(17);
    expect_divmod(dividend, U(32), U(1) << (Bits - 6), U(17));
    expect_divmod(dividend, U(1) << 193, U(1) << (Bits - 194), U(17));
}
} // namespace

TEST(WideIntegerDivision, PublicDivModWideUnsignedDivisors)
{
    check_wide_unsigned_divmod<512>();
    check_wide_unsigned_divmod<1024>();
}

TEST(WideIntegerDivision, PublicDivModEqualLengthAddback)
{
    using U512 = gint::integer<512, unsigned>;
    using U1024 = gint::integer<1024, unsigned>;
    // In each 2*d - 1 case the leading limbs yield a trial quotient of 2.
    // The low limb forces subtraction to borrow, so the final quotient is 1.
    const auto full256 = (gint::UInt256(1) << 253) + 1;
    expect_divmod(full256 - 1, full256, gint::UInt256(0), full256 - 1);
    expect_divmod(full256 * 2 - 1, full256, gint::UInt256(1), full256 - 1);
    const U512 partial = (U512(1) << 192) + U512(1);
    expect_divmod(U512(2) * partial - U512(1), partial, U512(1), partial - U512(1));
    expect_divmod(U1024(U512(2) * partial - U512(1)), U1024(partial), U1024(1), U1024(partial - U512(1)));

    const U512 full512 = (U512(1) << 510) + U512(1);
    expect_divmod((U512(1) << 511) + U512(1), full512, U512(1), full512 - U512(1));
    const U1024 full1024 = (U1024(1) << 1022) + U1024(1);
    expect_divmod((U1024(1) << 1023) + U1024(1), full1024, U1024(1), full1024 - U1024(1));
}

TEST(WideIntegerDivision, PublicDivModThreeLimbAddback)
{
    using U = gint::UInt256;
    // The trial quotient requires add-back for this three-limb divisor.
    const U divisor = U(13930160852258120406ULL) | (U(11788048577503494824ULL) << 64) | (U(13874630024467741450ULL) << 128);
    const U dividend = U(7865594366602207753ULL) | (U(14317669559219201549ULL) << 64) | (U(18061272594500877176ULL) << 128)
        | (U(1890733067841405531ULL) << 192);
    const U quotient(2513787319205155662ULL);
    const U remainder = divisor - U(1);
    expect_divmod(dividend, divisor, quotient, remainder);
    using UInt512 = gint::integer<512, unsigned>;
    using UInt1024 = gint::integer<1024, unsigned>;
    expect_divmod(UInt512(dividend), UInt512(divisor), UInt512(quotient), UInt512(remainder));
    expect_divmod(UInt1024(dividend), UInt1024(divisor), UInt1024(quotient), UInt1024(remainder));
}

TEST(WideIntegerDivision, Int128ConstantDivisorsAndSelfAlias)
{
    using gint::Int128;
    const Int128 min = std::numeric_limits<Int128>::min();
    EXPECT_EQ(min / 1, min);
    EXPECT_EQ(min / -1, min);
    EXPECT_EQ(min % -1, 0);
    EXPECT_EQ(min / min, 1);
    EXPECT_EQ(min % min, 0);

    Int128 n = -(Int128(1) << 90) - 65;
    const Int128 q = -(Int128(1) << 84) - 1;
    EXPECT_EQ(n / 64, q);
    EXPECT_EQ(n / -64, -q);
    EXPECT_EQ(n % 64, -1);
    EXPECT_EQ(n % -64, -1);
    EXPECT_EQ(n / Int128(-64), -q);
    EXPECT_EQ(n % Int128(-64), -1);
    EXPECT_EQ(Int128(-109) / 10, -10);
    EXPECT_EQ(Int128(-109) % 10, -9);
    EXPECT_EQ(Int128(-3000000009LL) / 1000000000, -3);
    EXPECT_EQ(Int128(-3000000009LL) % 1000000000, -9);

    n /= n;
    EXPECT_EQ(n, 1);
    n = min;
    n %= n;
    EXPECT_EQ(n, 0);
}

TEST(WideIntegerDivision, Int128MixedUnsigned128DivisionKeepsBothMathematicalValues)
{
    using gint::Int128;
    using U128 = unsigned __int128;
    const U128 sign_bit = U128(1) << 127;
    const Int128 min = std::numeric_limits<Int128>::min();
    const Int128 max = std::numeric_limits<Int128>::max();
    EXPECT_EQ(min / sign_bit, -1);
    EXPECT_EQ(min % sign_bit, 0);
    EXPECT_EQ(min / (sign_bit + 1), 0);
    EXPECT_EQ(min % (sign_bit + 1), min);
    EXPECT_EQ(max / ~U128(0), 0);
    EXPECT_EQ(max % ~U128(0), max);
    EXPECT_EQ(sign_bit / min, -1);
    EXPECT_EQ((sign_bit + 1) % min, 1);
    EXPECT_EQ(~U128(0) / Int128(-1), 1); // The final quotient wraps.
    EXPECT_EQ(~U128(0) % Int128(11), 2);

    Int128 value = min;
    value /= sign_bit;
    EXPECT_EQ(value, -1);
    value = min;
    value %= sign_bit + 1;
    EXPECT_EQ(value, min);
}

TEST(WideIntegerDivision, UInt128DivmodHighDivisorsAtQuotientBoundaries)
{
    using gint::UInt128;
    const UInt128 band = (UInt128(1) << 126) + 7;
    const UInt128 top = (UInt128(1) << 127) + 7;
    for (const auto & divisor : {band, top})
    {
        const unsigned last = divisor == band ? 3 : 1;
        for (unsigned q = 1; q <= last; ++q)
        {
            SCOPED_TRACE(testing::Message() << "q=" << q << ", divisor=" << divisor);
            const UInt128 exact = divisor * q;
            const auto below = gint::divmod(exact - 1, divisor);
            const auto equal = gint::divmod(exact, divisor);
            const auto above = gint::divmod(exact + 1, divisor);
            EXPECT_EQ(below.quotient, q - 1);
            EXPECT_EQ(below.remainder, divisor - 1);
            EXPECT_EQ(equal.quotient, q);
            EXPECT_EQ(equal.remainder, 0);
            EXPECT_EQ(above.quotient, q);
            EXPECT_EQ(above.remainder, 1);
        }
    }
    const UInt128 narrow(UINT64_MAX);
    const UInt128 power = UInt128(1) << 64;
    EXPECT_EQ(narrow / power, 0);
    EXPECT_EQ(narrow % power, narrow);
    EXPECT_EQ((power + 1) / power, 1);
    EXPECT_EQ((power + 1) % power, 1);
}

TEST(WideIntegerDivision, ReverseUnscopedEnumDivMod)
{
    enum Count
    {
        ten = 10
    };
    using S64 = gint::integer<64, signed>;
    using U64 = gint::integer<64, unsigned>;
    EXPECT_EQ(ten / S64(3), S64(3));
    EXPECT_EQ(ten % S64(3), S64(1));
    EXPECT_EQ(ten / U64(3), U64(3));
    EXPECT_EQ(ten % U64(3), U64(1));
    EXPECT_EQ(ten / gint::Int128(3), gint::Int128(3));
    EXPECT_EQ(ten % gint::Int128(3), gint::Int128(1));
    EXPECT_EQ(ten / gint::UInt128(3), gint::UInt128(3));
    EXPECT_EQ(ten % gint::UInt128(3), gint::UInt128(1));
    EXPECT_EQ(ten / gint::Int256(3), gint::Int256(3));
    EXPECT_EQ(ten % gint::Int256(3), gint::Int256(1));
    EXPECT_EQ(ten / gint::UInt256(3), gint::UInt256(3));
    EXPECT_EQ(ten % gint::UInt256(3), gint::UInt256(1));
}
