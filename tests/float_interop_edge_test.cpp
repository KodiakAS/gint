#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <gint/gint.h>
#include <gtest/gtest.h>

template <typename Int>
using TestAccess = gint::detail::integer_test_access<Int::bits, typename Int::signed_tag>;

namespace
{
template <typename Int>
auto can_compare_significand(int) -> decltype(Int::template compare_significand<double>(Int(), 0, uint64_t(0)), std::true_type());
template <typename>
std::false_type can_compare_significand(...);
static_assert(!decltype(can_compare_significand<gint::UInt256>(0))::value, "compare_significand must stay private");

template <typename Int>
auto can_compare_with_float_abs(int) -> decltype(Int::compare_with_float_abs(Int(), 0.0), std::true_type());
template <typename>
std::false_type can_compare_with_float_abs(...);
static_assert(!decltype(can_compare_with_float_abs<gint::UInt256>(0))::value, "compare_with_float_abs must stay private");

template <typename Int, typename Float>
void expect_float_order(const Int & lhs, Float rhs, int order)
{
    SCOPED_TRACE(::testing::Message() << "integer=" << gint::to_string(lhs) << ", float=" << rhs);
    EXPECT_EQ(lhs == rhs, order == 0);
    EXPECT_EQ(lhs != rhs, order != 0);
    EXPECT_EQ(lhs < rhs, order < 0);
    EXPECT_EQ(lhs <= rhs, order <= 0);
    EXPECT_EQ(lhs > rhs, order > 0);
    EXPECT_EQ(lhs >= rhs, order >= 0);
    EXPECT_EQ(rhs == lhs, order == 0);
    EXPECT_EQ(rhs != lhs, order != 0);
    EXPECT_EQ(rhs < lhs, order > 0);
    EXPECT_EQ(rhs <= lhs, order >= 0);
    EXPECT_EQ(rhs > lhs, order < 0);
    EXPECT_EQ(rhs >= lhs, order <= 0);
}

template <typename Int, typename Float>
void expect_float_magnitude_order(const Int & magnitude, Float rhs, int order)
{
    expect_float_order(magnitude, rhs, order);
    if (std::numeric_limits<Int>::is_signed)
        expect_float_order(-magnitude, -rhs, -order);
}

template <typename Int, typename Float>
void check_significand_boundaries()
{
    const int p = std::numeric_limits<Float>::digits;
    const int max_shift = std::numeric_limits<Int>::digits - p;
    const int shifts[] = {0, 1, 63, 64, 65, max_shift};
    for (int shift : shifts)
    {
        if (shift < 0 || shift > max_shift || p + shift > std::numeric_limits<Float>::max_exponent)
            continue;

        SCOPED_TRACE(
            ::testing::Message() << "bits=" << Int::bits << ", signed=" << std::numeric_limits<Int>::is_signed << ", p=" << p
                                 << ", shift=" << shift);
        // The leading and trailing significand bits are set. Changing the
        // significand by one in either direction preserves its exponent.
        const Int one = 1;
        const Int leading = one << (p - 1);
        const Float rhs = std::ldexp(std::ldexp(Float(1), p - 1) + Float(1), shift);
        const Int exact = (leading + one) << shift;
        expect_float_magnitude_order(exact, rhs, 0);
        expect_float_magnitude_order(leading << shift, rhs, -1);
        expect_float_magnitude_order((leading + Int(2)) << shift, rhs, 1);

        const int remainder_bits[] = {0, shift - 1, 63, 64};
        for (int bit : remainder_bits)
        {
            if (bit >= 0 && bit < shift)
            {
                SCOPED_TRACE(::testing::Message() << "remainder bit=" << bit);
                expect_float_magnitude_order(exact | (one << bit), rhs, 1);
            }
        }
    }
}

template <int Bits, typename Float>
void check_float_comparison_width()
{
    using Int = gint::integer<Bits, signed>;
    check_significand_boundaries<gint::integer<Bits, unsigned>, Float>();
    check_significand_boundaries<Int, Float>();

    if (Bits > std::numeric_limits<Float>::max_exponent)
        return;
    SCOPED_TRACE(::testing::Message() << "signed minimum, bits=" << Bits << ", p=" << std::numeric_limits<Float>::digits);
    const Int min = std::numeric_limits<Int>::min();
    const Float rhs = -std::ldexp(Float(1), Bits - 1);
    expect_float_order(min, rhs, 0);
    expect_float_order(min + Int(1), rhs, 1);
    expect_float_order(min, std::nextafter(rhs, Float(0)), -1);
    const Float below = std::nextafter(rhs, -std::numeric_limits<Float>::infinity());
    if (std::isfinite(below))
        expect_float_order(min, below, 1);
}

template <typename Float>
void check_float_comparison_boundaries()
{
    check_float_comparison_width<64, Float>();
    check_float_comparison_width<128, Float>();
    check_float_comparison_width<256, Float>();
    check_float_comparison_width<512, Float>();
    check_float_comparison_width<1024, Float>();
}

template <int Bits>
void check_x87_full_significand()
{
    using UInt = gint::integer<Bits, unsigned>;
    const auto q = std::numeric_limits<std::uint64_t>::max();
    const int shifts[] = {63, 64, 65, Bits - 64};
    for (int shift : shifts)
    {
        SCOPED_TRACE(::testing::Message() << "bits=" << Bits << ", x87 shift=" << shift);
        const UInt exact = UInt(q) << shift;
        const long double rhs = std::ldexp(static_cast<long double>(q), shift);
        expect_float_order(exact, rhs, 0);
        expect_float_order(exact + UInt(1), rhs, 1);
        expect_float_order(exact - UInt(1), rhs, -1);
    }
}
}

TEST(FloatInteropEdges, CompareFloatSignificandBoundaries)
{
    check_float_comparison_boundaries<float>();
}

TEST(FloatInteropEdges, CompareDoubleSignificandBoundaries)
{
    check_float_comparison_boundaries<double>();
}

TEST(FloatInteropEdges, CompareLongDoubleSignificandBoundaries)
{
    check_float_comparison_boundaries<long double>();
}

TEST(FloatInteropEdges, CompareX87FullSignificand)
{
    if (std::numeric_limits<long double>::digits != 64)
        GTEST_SKIP() << "Requires a 64-bit long double significand";
    check_x87_full_significand<256>();
    check_x87_full_significand<512>();
    check_x87_full_significand<1024>();
}

TEST(FloatInteropEdges, NaNComparisons)
{
    using S256 = gint::integer<256, signed>;
    using U256 = gint::integer<256, unsigned>;
    S256 s = -5;
    U256 u = 5;
    double nan = std::numeric_limits<double>::quiet_NaN();

    // All relational comparisons with NaN should be false
    EXPECT_FALSE(s < nan);
    EXPECT_FALSE(s <= nan);
    EXPECT_FALSE(s > nan);
    EXPECT_FALSE(s >= nan);
    EXPECT_FALSE(u < nan);
    EXPECT_FALSE(u <= nan);
    EXPECT_FALSE(u > nan);
    EXPECT_FALSE(u >= nan);

    EXPECT_FALSE(nan < s);
    EXPECT_FALSE(nan <= s);
    EXPECT_FALSE(nan > s);
    EXPECT_FALSE(nan >= s);
    EXPECT_FALSE(nan < u);
    EXPECT_FALSE(nan <= u);
    EXPECT_FALSE(nan > u);
    EXPECT_FALSE(nan >= u);

    // Equality with NaN is false; inequality true
    EXPECT_FALSE(s == nan);
    EXPECT_FALSE(nan == s);
    EXPECT_TRUE(s != nan);
    EXPECT_TRUE(nan != s);
}

TEST(FloatInteropEdges, InfComparisons)
{
    using S256 = gint::integer<256, signed>;
    using U256 = gint::integer<256, unsigned>;
    S256 s = -5;
    U256 u = 5;
    double pinf = std::numeric_limits<double>::infinity();
    double ninf = -std::numeric_limits<double>::infinity();

    // +inf compares greater than any finite integer
    EXPECT_TRUE(s < pinf);
    EXPECT_TRUE(u < pinf);
    EXPECT_TRUE(pinf > s);
    EXPECT_TRUE(pinf > u);
    EXPECT_TRUE(s <= pinf);
    EXPECT_TRUE(u <= pinf);
    EXPECT_TRUE(pinf >= s);
    EXPECT_TRUE(pinf >= u);
    EXPECT_FALSE(s == pinf);
    EXPECT_FALSE(u == pinf);

    // -inf compares less than any finite integer
    EXPECT_TRUE(s > ninf);
    EXPECT_TRUE(u > ninf);
    EXPECT_TRUE(ninf < s);
    EXPECT_TRUE(ninf < u);
    EXPECT_TRUE(s >= ninf);
    EXPECT_TRUE(u >= ninf);
    EXPECT_TRUE(ninf <= s);
    EXPECT_TRUE(ninf <= u);
    EXPECT_FALSE(s == ninf);
    EXPECT_FALSE(u == ninf);
}

TEST(FloatInteropEdges, SubnormalComparisons)
{
    using S256 = gint::integer<256, signed>;
    using U256 = gint::integer<256, unsigned>;
    S256 s0 = 0;
    U256 u0 = 0;
    U256 u1 = 1;
    double den = std::numeric_limits<double>::denorm_min();
    ASSERT_GT(den, 0.0);

    // zero vs tiny positive
    EXPECT_TRUE(s0 < den);
    EXPECT_TRUE(u0 < den);
    EXPECT_TRUE(den > s0);
    EXPECT_TRUE(den > u0);

    // one vs tiny positive
    EXPECT_TRUE(u1 > den);
    EXPECT_TRUE(den < u1);
}

TEST(FloatInteropEdges, EqualityPrecision)
{
    using U256 = gint::integer<256, unsigned>;
    // 2^53 + 1 is not exactly representable as double
    U256 a = U256(1);
    a <<= 53;
    U256 b = a + U256(1);
    double da = static_cast<double>(a);
    double db = static_cast<double>(b);
    EXPECT_TRUE(a == da);
    EXPECT_FALSE(b == db); // db rounds to da, should not be equal
    EXPECT_TRUE(b > db);
}

TEST(FloatInteropEdges, NegativeNegativeOrdering)
{
    using S256 = gint::integer<256, signed>;
    S256 m3 = -3;
    S256 m5 = -5;
    double f3 = -3.0;
    double f5 = -5.0;

    // Cross-type comparisons with both negative should reverse abs ordering
    EXPECT_FALSE(m3 < f5); // -3 < -5 is false
    EXPECT_TRUE(m3 > f5); // -3 > -5 is true
    EXPECT_TRUE(m5 < f3); // -5 < -3 is true
    EXPECT_FALSE(m5 > f3); // -5 > -3 is false

    // Symmetric operand order
    EXPECT_FALSE(f3 < m5);
    EXPECT_TRUE(f3 > m5);
    EXPECT_TRUE(f5 < m3);
    EXPECT_FALSE(f5 > m3);

    // Non-integer negative float
    double fn = -5.3;
    EXPECT_FALSE(m3 < fn); // -3 < -5.3 false
    EXPECT_TRUE(m3 > fn); // -3 > -5.3 true
    EXPECT_TRUE(fn < m3);
    EXPECT_FALSE(fn > m3);

    // Equality remains unaffected for equal magnitudes
    EXPECT_TRUE(m3 == f3);
    EXPECT_FALSE(m3 != f3);
}

TEST(FloatInteropEdges, ArithmeticWithInfAndNaN)
{
    using U256 = gint::integer<256, unsigned>;
    using S256 = gint::integer<256, signed>;
    U256 u = 10;
    S256 s = -10;
    const double pinf = std::numeric_limits<double>::infinity();
    const double ninf = -std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();

    // Division by ±inf yields 0
    EXPECT_EQ(u / pinf, U256(0));
    EXPECT_EQ(u / ninf, U256(0));
    EXPECT_EQ(s / pinf, S256(0));
    EXPECT_EQ(s / ninf, S256(0));

    // Modulo by ±inf yields the dividend unchanged
    EXPECT_EQ(u % pinf, u);
    EXPECT_EQ(u % ninf, u);
    EXPECT_EQ(s % pinf, s);
    EXPECT_EQ(s % ninf, s);

    // Division by NaN throws
    EXPECT_THROW((void)(u / nan), std::domain_error);
    EXPECT_THROW((void)(s / nan), std::domain_error);
    // Modulo by NaN throws
    EXPECT_THROW((void)(u % nan), std::domain_error);
    EXPECT_THROW((void)(s % nan), std::domain_error);

    // Infinite or NaN dividend (float ÷ int, float % int) throws
    U256 d = 3;
    EXPECT_THROW((void)(pinf / d), std::domain_error);
    EXPECT_THROW((void)(ninf / d), std::domain_error);
    EXPECT_THROW((void)(nan / d), std::domain_error);

    EXPECT_THROW((void)(pinf % d), std::domain_error);
    EXPECT_THROW((void)(ninf % d), std::domain_error);
    EXPECT_THROW((void)(nan % d), std::domain_error);
}

TEST(FloatInteropEdges, CompareWithFloatZeroAndSign)
{
    using S256 = gint::integer<256, signed>;
    using U256 = gint::integer<256, unsigned>;

    U256 zero = 0;
    U256 one = 1;
    EXPECT_TRUE(zero == 0.0);
    EXPECT_TRUE(0.0 == zero);
    EXPECT_FALSE(one == 0.0);
    EXPECT_TRUE(one != 0.0);

    S256 neg = -5;
    EXPECT_TRUE(neg < 0.0);
    EXPECT_FALSE(neg > 0.0);
    EXPECT_FALSE(neg == 0.0);
    EXPECT_TRUE(neg != 0.0);

    double positive = 2.5;
    EXPECT_TRUE(neg < positive);
    EXPECT_FALSE(neg > positive);
}

TEST(FloatInteropEdges, FloatLeftDivisionAndModulo)
{
    using U64 = gint::integer<64, unsigned>;
    U64 rhs = 3;

    EXPECT_EQ(12.0 / rhs, U64(4));
    EXPECT_EQ(14.0 % rhs, U64(2));
}

TEST(FloatInteropEdges, FloatLeftDivisionAndModuloNegative)
{
    using S128 = gint::integer<128, signed>;
    S128 rhs = 4;

    EXPECT_EQ(-9.0 / rhs, S128(-2));
    EXPECT_EQ(-9.0 % rhs, S128(-1));
}

TEST(FloatInteropEdges, CompareWithFloatAbsInternal)
{
    using U256 = gint::integer<256, unsigned>;
    // rhs_abs == 0 path returns lhs_abs > 0
    EXPECT_EQ(TestAccess<U256>::compare_with_float_abs(U256(5), 0.0), 1);
    // sigA > sigB branch
    EXPECT_EQ(TestAccess<U256>::compare_with_float_abs(U256(3), 2.0), 1);
}

TEST(FloatInteropEdges, EqualitySignMismatch)
{
    using S256 = gint::integer<256, signed>;
    S256 neg = -7;
    EXPECT_FALSE(neg == 7.0);
    EXPECT_TRUE(neg != 7.0);
}

TEST(FloatInteropEdges, CompareWithFloat_ShiftPositive_ExactAndExtra)
{
    using U256 = gint::integer<256, unsigned>;
    // shift > 0 and exact representable as double
    U256 a = U256(1) << 200;
    double d = std::ldexp(1.0, 200);
    EXPECT_TRUE(a == d);
    EXPECT_FALSE(a != d);
    EXPECT_TRUE(a <= d);
    EXPECT_TRUE(a >= d);

    // shift > 0 and lhs has extra low bits -> lhs > rhs
    U256 a2 = a + U256(1);
    EXPECT_TRUE(a2 > d);
    EXPECT_FALSE(a2 == d);
}

TEST(FloatInteropEdges, CompareWithFloat_ShiftNonPositive_FractionalTail)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = 42;
    double d = 42.25; // fractional tail beyond integer
    EXPECT_TRUE(a < d);
    EXPECT_TRUE(d > a);
    EXPECT_FALSE(a == d);
}

TEST(FloatInteropEdges, CompareWithFloat_FloatPrecision)
{
    using U256 = gint::integer<256, unsigned>;
    // float p=24, shift > 0
    U256 a = U256(1) << 30;
    U256 a2 = a + U256(1);
    float f = std::ldexp(1.0f, 30);
    EXPECT_TRUE(a == f);
    EXPECT_TRUE(a2 > f);
}

TEST(FloatInteropEdges, CompareWithLongDouble_PrecisionBoundary)
{
    using U256 = gint::integer<256, unsigned>;
    const int p = std::numeric_limits<long double>::digits; // precision bits

    // Use the integer precision boundary value 2^p:
    // - 2^p is exactly representable as long double
    // - 2^p + 1 is not representable
    U256 a = U256(1) << p;
    long double d = std::ldexp(static_cast<long double>(1.0L), p);

    EXPECT_TRUE(a == d);
    EXPECT_FALSE(a != d);
    EXPECT_TRUE(a <= d);
    EXPECT_TRUE(a >= d);

    U256 a2 = a + U256(1);
    EXPECT_TRUE(a2 > d);
    EXPECT_FALSE(a2 == d);
}

TEST(FloatInteropEdges, CompareInteger64WithLongDouble)
{
    using S64 = gint::integer<64, signed>;
    using U64 = gint::integer<64, unsigned>;

    U64 u = 5;
    const long double five = 5.0L;
    EXPECT_TRUE(u == five);
    EXPECT_FALSE(u != five);
    EXPECT_FALSE(u < five);
    EXPECT_TRUE(u <= five);
    EXPECT_FALSE(u > five);
    EXPECT_TRUE(u >= five);
    EXPECT_TRUE(five == u);
    EXPECT_FALSE(five < u);
    EXPECT_TRUE(five <= u);

    S64 s = -7;
    const long double neg_seven = -7.0L;
    EXPECT_TRUE(s == neg_seven);
    EXPECT_FALSE(s != neg_seven);
    EXPECT_FALSE(s < neg_seven);
    EXPECT_TRUE(s <= neg_seven);
    EXPECT_FALSE(s > neg_seven);
    EXPECT_TRUE(s >= neg_seven);
    EXPECT_TRUE(neg_seven == s);
    EXPECT_FALSE(neg_seven > s);
    EXPECT_TRUE(neg_seven >= s);
}

TEST(FloatInteropEdges, ConstructFromNonFiniteValues)
{
    using S256 = gint::integer<256, signed>;
    using U256 = gint::integer<256, unsigned>;
    const double pinf = std::numeric_limits<double>::infinity();
    const double ninf = -std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();

    // NaN maps to zero
    EXPECT_EQ(S256(nan), S256(0));
    EXPECT_EQ(U256(nan), U256(0));

    // Positive infinity saturates to the maximum representable value
    EXPECT_EQ(S256(pinf), std::numeric_limits<S256>::max());
    EXPECT_EQ(U256(pinf), std::numeric_limits<U256>::max());

    S256 s;
    s = pinf;
    EXPECT_EQ(s, std::numeric_limits<S256>::max());

    U256 u;
    u = pinf;
    EXPECT_EQ(u, std::numeric_limits<U256>::max());

    // Negative infinity saturates to minimum (signed) or zero (unsigned)
    EXPECT_EQ(S256(ninf), std::numeric_limits<S256>::min());
    EXPECT_EQ(U256(ninf), U256(0));

    s = ninf;
    EXPECT_EQ(s, std::numeric_limits<S256>::min());

    u = ninf;
    EXPECT_EQ(u, U256(0));
}

TEST(FloatInteropEdges, CompareWithLongDouble_FractionalTail)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = 42;
    long double d = 42.25L; // fractional tail
    EXPECT_TRUE(a < d);
    EXPECT_TRUE(d > a);
    EXPECT_FALSE(a == d);
}

TEST(FloatInteropEdges, Int128DoubleTruncationWrapsBeyondTheSignAndWidthBoundaries)
{
    using U128 = unsigned __int128;
    const unsigned exponents[] = {63, 64, 127, 128, 129, 179, 180};
    for (const unsigned exponent : exponents)
    {
        SCOPED_TRACE(testing::Message() << "exponent=" << exponent);
        const double power = std::ldexp(1.0, exponent);
        const double one_tail_bit = std::nextafter(power, std::numeric_limits<double>::infinity());
        const U128 leading = exponent < 128 ? U128(1) << exponent : 0;
        const U128 tail = exponent - 52 < 128 ? U128(1) << (exponent - 52) : 0;
        EXPECT_EQ(gint::UInt128(power), gint::UInt128(leading));
        EXPECT_EQ(gint::Int128(-power), gint::Int128(-leading));
        EXPECT_EQ(gint::UInt128(one_tail_bit), gint::UInt128(leading | tail));
        EXPECT_EQ(gint::Int128(-one_tail_bit), gint::Int128(-(leading | tail)));
        gint::UInt128 assigned(-1);
        assigned = -one_tail_bit;
        EXPECT_EQ(assigned, gint::UInt128(-(leading | tail)));
        if (exponent >= 128)
        {
            expect_float_order(std::numeric_limits<gint::UInt128>::max(), one_tail_bit, -1);
            expect_float_order(std::numeric_limits<gint::Int128>::min(), -one_tail_bit, 1);
        }
    }
}
