#include <cstdint>
#include <gint/gint.h>
#include <gtest/gtest.h>

#if __cplusplus >= 201402L
constexpr gint::integer<128, unsigned> constexpr_u5(5);
constexpr gint::integer<128, unsigned> constexpr_u10(10);
constexpr gint::integer<128, signed> constexpr_sneg(-1);
constexpr gint::integer<128, signed> constexpr_spos(1);
static_assert(constexpr_u5 < constexpr_u10, "integer < integer should be constexpr");
static_assert(constexpr_u5 == constexpr_u5, "integer equality should be constexpr");
static_assert(constexpr_u5 != constexpr_u10, "integer inequality should be constexpr");
static_assert(constexpr_u10 > constexpr_u5, "integer > integer should be constexpr");
static_assert(constexpr_u5 <= constexpr_u5, "integer <= integer should be constexpr");
static_assert(constexpr_u10 >= constexpr_u5, "integer >= integer should be constexpr");
static_assert(constexpr_sneg < constexpr_spos, "signed integer comparison should be constexpr");
static_assert(gint::integer<128, signed>(5) < 6, "mixed integer < should be constexpr");
static_assert(6 > gint::integer<128, signed>(5), "mixed integer > should be constexpr");
static_assert(gint::integer<64, signed>(0) < 0x8000000000000005ULL, "promoted mixed comparison should be constexpr");
#endif

namespace
{
template <size_t Bits, typename Signed>
void check_same_type_equality()
{
    using Int = gint::integer<Bits, Signed>;
    static_assert(Int(42) == Int(42) && Int(42) != Int(41), "temporary equality in C++11");
    constexpr Int zero(0);
    constexpr Int negative(-1);
    static_assert(zero == Int(0) && zero != negative && negative == Int(-1), "signed and unsigned bit patterns in C++11");

    SCOPED_TRACE(::testing::Message() << "bits=" << Bits << ", signed=" << std::is_signed<Signed>::value);
    const Int value(-2);
    const Int copy(value);
    EXPECT_TRUE(value == value);
    EXPECT_FALSE(value != value);
    EXPECT_TRUE(value == copy);
    EXPECT_FALSE(value != copy);
    for (size_t bit = 0; bit < Bits; bit += 64)
    {
        SCOPED_TRACE(bit);
        const Int different = value ^ (Int(1) << bit);
        EXPECT_FALSE(value == different);
        EXPECT_TRUE(value != different);
    }
    const Int ends = value ^ (Int(1) | (Int(1) << (Bits - 1)));
    EXPECT_FALSE(value == ends);
    EXPECT_TRUE(value != ends);
}

template <size_t Bits>
void check_same_width_equality()
{
    check_same_type_equality<Bits, unsigned>();
    check_same_type_equality<Bits, signed>();
}

template <size_t Bits>
void check_unsigned_max()
{
    SCOPED_TRACE(Bits);
    using U = gint::integer<Bits, unsigned>;
    const U max = ~U(0);
    EXPECT_TRUE(max > U(0));
}

template <size_t Bits>
void check_signed_min()
{
    SCOPED_TRACE(Bits);
    using S = gint::integer<Bits, signed>;
    const S min = S(1) << static_cast<int>(Bits - 1);
    const S negated = -min;
    const S max = ~negated;
    EXPECT_EQ(negated, min);
    EXPECT_TRUE(max > min);
}
}

TEST(WideIntegerComparison, SameTypeEqualityAllWidths)
{
    check_same_width_equality<64>();
    check_same_width_equality<128>();
    check_same_width_equality<256>();
    check_same_width_equality<512>();
    check_same_width_equality<1024>();
}

TEST(WideIntegerBoundary, Unsigned256)
{
    check_unsigned_max<256>();
}

TEST(WideIntegerBoundary, Signed256)
{
    check_signed_min<256>();
}

TEST(WideIntegerBoundary, Unsigned512)
{
    check_unsigned_max<512>();
}

TEST(WideIntegerBoundary, Signed512)
{
    check_signed_min<512>();
}

TEST(WideIntegerComparison, SignedInt128ScalarOutsideInt64Range)
{
    using S64 = gint::integer<64, signed>;
    const __int128 large = __int128(1) << 64;
    const S64 zero = 0;
    for (const __int128 scalar : {large, -large})
    {
        SCOPED_TRACE(gint::to_string(gint::Int128(scalar)));
        EXPECT_FALSE(zero == scalar);
        EXPECT_TRUE(scalar != zero);
        EXPECT_EQ(zero < scalar, scalar > 0);
        EXPECT_EQ(scalar < zero, scalar < 0);
        EXPECT_EQ(zero >= scalar, scalar < 0);
        EXPECT_EQ(scalar >= zero, scalar > 0);
    }
}

TEST(WideIntegerComparison, UInt64WithWideScalar)
{
    using U64 = gint::integer<64, unsigned>;
    constexpr unsigned __int128 high = static_cast<unsigned __int128>(1) << 64;
    static_assert(U64(0) != high && high != U64(0), "preserve scalar high bits");
    const U64 max = std::numeric_limits<U64>::max();
    EXPECT_LT(max, high);
    EXPECT_GT(high, max);
    EXPECT_FALSE((high << 63) < max);
    EXPECT_EQ(max, high - 1);
    EXPECT_LT(__int128(-1), U64(0));
    EXPECT_GT(max, __int128(-1));
    EXPECT_NE(max, __int128(-1));
}

TEST(WideIntegerComparison, UnsignedBasic)
{
    gint::integer<128, unsigned> a = 5;
    gint::integer<128, unsigned> b = 10;
    EXPECT_TRUE(a < b);
    EXPECT_TRUE(b > a);
    EXPECT_TRUE(a <= a);
    EXPECT_TRUE(b >= a);
}

TEST(WideIntegerComparison, BuiltinComparison)
{
    gint::integer<128, unsigned> a = 5;
    int32_t iv = 10;
    int64_t lv = 3;
    EXPECT_TRUE(a < iv);
    EXPECT_TRUE(lv < a);
    EXPECT_TRUE(iv > a);
    EXPECT_TRUE(a >= lv);
    gint::integer<128, signed> b = -5;
    int32_t neg = -10;
    EXPECT_TRUE(b < 0);
    EXPECT_TRUE(0 > b);
    EXPECT_TRUE(neg < b);
    EXPECT_TRUE(b >= neg);
}

TEST(WideIntegerComparison, BoolOperand)
{
    const gint::UInt256 one = 1;
    EXPECT_TRUE(false < one);
    EXPECT_FALSE(true < one);
    EXPECT_TRUE(one > false);
    EXPECT_TRUE(true >= one);
    EXPECT_TRUE(one <= true);
}

TEST(WideIntegerComparison, Floating)
{
    gint::integer<128, signed> a = -5;
    gint::integer<128, unsigned> b = 5;
    float f = -5.0f;
    double d = 10.0;
    EXPECT_TRUE(a == f);
    EXPECT_TRUE(f == a);
    EXPECT_TRUE(b < d);
    EXPECT_TRUE(d > b);
    EXPECT_TRUE(a <= 0.0);
    EXPECT_TRUE(0.0 >= a);
}

TEST(WideIntegerComparison, UInt256)
{
    using U = gint::integer<256, unsigned>;
    U a = U(1) << 200;
    U b = U(1) << 100;
    EXPECT_TRUE(a > b);
    EXPECT_TRUE(b < a);
    EXPECT_TRUE(a != b);
    EXPECT_TRUE(a >= a);
}

TEST(WideIntegerComparison, UInt512)
{
    using U = gint::integer<512, unsigned>;
    U a = U(1) << 500;
    U b = U(1) << 400;
    EXPECT_TRUE(a > b);
    EXPECT_TRUE(b < a);
    EXPECT_TRUE(a != b);
    EXPECT_TRUE(a >= a);
}

TEST(WideIntegerComparison, LimbsEqualShortCircuitPaths)
{
    using U256 = gint::integer<256, unsigned>;
    U256 base = (U256(1) << 200) + (U256(1) << 100) + U256(5);
    U256 a = base;
    U256 b = base;
    // All equal path
    EXPECT_TRUE(a == b);

    // Highest limb differs (short-circuit at top level)
    U256 c = b + (U256(1) << 192);
    EXPECT_FALSE(b == c);

    // Highest limb equal, next limb differs
    U256 d = b + (U256(1) << 128);
    EXPECT_FALSE(b == d);
}

TEST(WideIntegerComparison, UInt1024EqualityRuntimePaths)
{
    using U1024 = gint::integer<1024, unsigned>;
    U1024 value = U1024(0x0123456789abcdefULL);
    for (size_t bit = 64; bit < U1024::bits; bit += 64)
        value |= U1024(static_cast<uint64_t>(bit) * 0x9e3779b97f4a7c15ULL) << static_cast<int>(bit);

    EXPECT_TRUE(value == value);
    EXPECT_FALSE(value == (value ^ (U1024(1) << 1023)));
    EXPECT_FALSE(value == (value ^ (U1024(1) << 511)));
    EXPECT_FALSE(value == (value ^ U1024(1)));
}
