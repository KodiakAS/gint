#include <limits>
#include <stdexcept>
#define GINT_ENABLE_DIVZERO_CHECKS
#include <gint/gint.h>
#include <gtest/gtest.h>

namespace
{
template <size_t Bits>
void check_wide_divmod_zero()
{
    using U = gint::integer<Bits, unsigned>;
    using S = gint::integer<Bits, signed>;
    SCOPED_TRACE(::testing::Message() << "bits=" << Bits);
    const U zero_u;
    const S zero;
    const S dividends[] = {S(0), std::numeric_limits<S>::min(), -((S(1) << (Bits - 2)) + S(7))};
    EXPECT_THROW(gint::divmod(zero_u, zero_u), std::domain_error);
    for (const S & dividend : dividends)
        EXPECT_THROW(gint::divmod(dividend, zero), std::domain_error);
}
} // namespace

TEST(WideIntegerDivMod, WideDivmodZeroDivisor)
{
    check_wide_divmod_zero<512>();
    check_wide_divmod_zero<1024>();
    gint::Int128 n = -7;
    EXPECT_THROW(n / gint::Int256(0), std::domain_error);
    EXPECT_THROW(n % gint::Int256(0), std::domain_error);
    EXPECT_THROW(n /= gint::Int256(0), std::domain_error);
    EXPECT_THROW(n %= gint::Int256(0), std::domain_error);
    EXPECT_EQ(n, gint::Int128(-7));
}

TEST(WideIntegerDivMod, ZeroDivisor)
{
    using U256 = gint::integer<256, unsigned>;
    U256 value = (U256(1) << 100) + 123;
    U256 zero = 0;
    EXPECT_THROW(value / zero, std::domain_error);
    EXPECT_THROW(value % zero, std::domain_error);
    EXPECT_THROW(gint::divmod(value, zero), std::domain_error);

    EXPECT_THROW(value / 0, std::domain_error);
    EXPECT_THROW(value % 0, std::domain_error);
    EXPECT_THROW(value % false, std::domain_error);
    EXPECT_THROW(value / 0.0, std::domain_error);
    EXPECT_THROW(value % 0.0, std::domain_error);

    using S256 = gint::integer<256, signed>;
    S256 sval = S256(-456);
    S256 szero = 0;
    EXPECT_THROW(sval / szero, std::domain_error);
    EXPECT_THROW(sval % szero, std::domain_error);
}

TEST(WideIntegerDivMod, UInt64WithWideScalar)
{
    using U64 = gint::integer<64, unsigned>;
    const unsigned __int128 high = static_cast<unsigned __int128>(1) << 64;
    EXPECT_EQ(U64(7) / high, U64(0));
    EXPECT_EQ(U64(7) % high, U64(7));
    EXPECT_THROW((void)(high / U64(0)), std::domain_error);
    EXPECT_THROW((void)(high % U64(0)), std::domain_error);
}

TEST(WideIntegerDivMod, NegativeInt128ZeroDivisor)
{
    using gint::Int128;
    const Int128 dividend = -((Int128(1) << 100) + 7);
    const Int128 zero = 0;
    EXPECT_THROW(dividend / zero, std::domain_error);
    EXPECT_THROW(dividend % zero, std::domain_error);
    EXPECT_THROW(gint::divmod(dividend, zero), std::domain_error);
    EXPECT_THROW(dividend / int64_t(0), std::domain_error);
    EXPECT_THROW(dividend % int64_t(0), std::domain_error);
}

TEST(WideIntegerDivMod, UInt128ZeroDivisor)
{
    using gint::UInt128;
    const UInt128 zero;
    const UInt128 dividends[] = {zero, (UInt128(1) << 100) + UInt128(7)};
    for (const UInt128 & dividend : dividends)
    {
        SCOPED_TRACE(gint::to_string(dividend));
        EXPECT_THROW(dividend / zero, std::domain_error);
        EXPECT_THROW(dividend % zero, std::domain_error);
        EXPECT_THROW(gint::divmod(dividend, zero), std::domain_error);
    }
}

TEST(WideIntegerDivMod, NonzeroSignedInt128DivisorWithZeroLowWord)
{
    using S64 = gint::integer<64, signed>;
    const __int128 large = __int128(1) << 64;
    EXPECT_EQ(S64(7) / large, S64(0));
    EXPECT_EQ(S64(7) % large, S64(7));
    EXPECT_THROW(large / S64(0), std::domain_error);
    EXPECT_THROW(large % S64(0), std::domain_error);
}

TEST(WideIntegerExceptions, ConstructFromNegative)
{
    gint::integer<128, unsigned> u = -1;
    EXPECT_EQ(gint::to_string(u), "340282366920938463463374607431768211455");
}

TEST(WideIntegerExceptions, UnsignedSubtractionUnderflow)
{
    gint::integer<128, unsigned> a = 5;
    gint::integer<128, unsigned> b = 10;
    auto c = a - b;
    EXPECT_EQ(gint::to_string(c), "340282366920938463463374607431768211451");
}

TEST(WideIntegerExceptions, BitwiseOnNegative)
{
    gint::integer<128, signed> a = -5;
    gint::integer<128, signed> b = 3;
    auto c = a & b;
    EXPECT_EQ(gint::to_string(c), "3");
}

TEST(WideIntegerOverflow, UnsignedAdditionWrap)
{
    using U128 = gint::integer<128, unsigned>;
    U128 max = U128(-1);
    U128 result = max + U128(1);
    EXPECT_EQ(result, U128(0));
}

TEST(WideIntegerOverflow, SignedMultiplicationWrap)
{
    using S128 = gint::integer<128, signed>;
    S128 max = (S128(1) << 127) - S128(1);
    S128 result = max * 2;
    EXPECT_EQ(result, S128(-2));
}

TEST(WideIntegerConversionOverflow, ToUint64)
{
    using U256 = gint::integer<256, unsigned>;
    U256 val = (U256(1) << 200) + 123456789ULL;
    uint64_t truncated = static_cast<uint64_t>(val);
    EXPECT_EQ(truncated, 123456789ULL);
}

TEST(WideIntegerConversionOverflow, ToInt64)
{
    using S256 = gint::integer<256, signed>;
    S256 val = (S256(1) << 200) + (S256(1) << 63);
    int64_t truncated = static_cast<int64_t>(val);
    EXPECT_EQ(truncated, std::numeric_limits<int64_t>::min());
}

TEST(WideIntegerConversionOverflow, FromLargeNative)
{
    using U64 = gint::integer<64, unsigned>;
    unsigned __int128 big = (static_cast<unsigned __int128>(1) << 100) + 7;
    U64 v = big;
    EXPECT_EQ(v, U64(7));
}
