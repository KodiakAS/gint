#include <gint/gint.h>
#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <random>
#include <type_traits>

#if __cplusplus >= 201402L
using UInt64 = gint::integer<64, unsigned>;

constexpr bool constexpr_add_sub_works()
{
    using U = gint::integer<128, unsigned>;
    U value = (U(1) << 64) - U(1);
    const U one = 1;
    const U sum = value + one;
    const U difference = sum - one;
    value += one;
    value -= one;
    return sum == (U(1) << 64) && difference == ((U(1) << 64) - U(1)) && value == difference;
}

static_assert(constexpr_add_sub_works(), "Add/Sub APIs should remain constexpr in C++14+");
static_assert(UInt64(0) - UInt64(1) == UInt64(-1), "UInt64 wide borrow must wrap in constant expressions");
static_assert(gint::UInt128(-1) + gint::UInt128(1) == gint::UInt128(0), "UInt128 wide carry must wrap in constant expressions");
static_assert(gint::UInt128(0) - gint::UInt128(1) == gint::UInt128(-1), "UInt128 wide borrow must wrap in constant expressions");
static_assert(gint::Int128(-1) + gint::Int128(1) == gint::Int128(0), "Int128 wide carry must wrap in constant expressions");
static_assert(gint::Int128(0) - gint::Int128(1) == gint::Int128(-1), "Int128 wide borrow must wrap in constant expressions");
static_assert(gint::UInt256(0) - gint::UInt256(1) == gint::UInt256(-1), "UInt256 wide borrow must wrap in constant expressions");
static_assert(gint::Int128(-2) + gint::Int256(1) < gint::Int128(0), "cross-width arithmetic and comparison should be constexpr");
#endif

namespace
{
template <typename L, typename R>
auto can_add(int) -> decltype(L() + R(), std::true_type());
template <typename, typename>
std::false_type can_add(...);
static_assert(!decltype(can_add<gint::Int128, gint::UInt256>(0))::value, "mixed signedness requires an explicit conversion");
static_assert(!std::is_convertible<gint::Int128, gint::Int256>::value, "widening construction must stay explicit");

template <typename Wide, typename L, typename R>
void check_cross_width(const L & a, const R & b)
{
    SCOPED_TRACE(
        ::testing::Message() << "lhs=" << L::bits << ", rhs=" << R::bits << ", signed=" << std::is_signed<typename L::signed_tag>::value);
    const Wide x(a), y(b);
    L value = a;
#define CHECK_CROSS_OP(Op, Assign) \
    static_assert(std::is_same<decltype(a Op b), Wide>::value, "binary result must use the wider type"); \
    static_assert(std::is_same<decltype(value Assign b), L &>::value, "compound result must be a reference to the left operand"); \
    EXPECT_EQ(a Op b, x Op y); \
    value = a; \
    EXPECT_EQ(&(value Assign b), &value); \
    EXPECT_EQ(value, L(x Op y))

    CHECK_CROSS_OP(+, +=);
    CHECK_CROSS_OP(-, -=);
    CHECK_CROSS_OP(*, *=);
    CHECK_CROSS_OP(/, /=);
    CHECK_CROSS_OP(%, %=);
    CHECK_CROSS_OP(&, &=);
    CHECK_CROSS_OP(|, |=);
    CHECK_CROSS_OP(^, ^=);
#undef CHECK_CROSS_OP

    EXPECT_EQ(a == b, x == y);
    EXPECT_EQ(a != b, x != y);
    EXPECT_EQ(a < b, x < y);
    EXPECT_EQ(a > b, x > y);
    EXPECT_EQ(a <= b, x <= y);
    EXPECT_EQ(a >= b, x >= y);
}
} // namespace

TEST(WideIntegerArithmetic, CrossWidthOperators)
{
    using U64 = gint::integer<64, unsigned>;
    using S512 = gint::integer<512, signed>;
    using U1024 = gint::integer<1024, unsigned>;
    const gint::Int256 high = gint::Int256(1) << 190;
    check_cross_width<gint::Int256>(gint::Int128(-7), high);
    check_cross_width<gint::Int256>(high + 5, gint::Int128(-7));
    check_cross_width<S512>(S512(-1), gint::Int256(-1));
    check_cross_width<U1024>(U64(-1), (U1024(1) << 1000) + 3);
    check_cross_width<gint::UInt128>(gint::UInt128(1) << 100, U64(-1));
}

TEST(WideIntegerArithmetic, CrossWidthDivisionNarrowsOnlyOnAssignment)
{
    gint::Int128 n = std::numeric_limits<gint::Int128>::min();
    EXPECT_EQ(n / gint::Int256(-1), gint::Int256(1) << 127);
    n /= gint::Int256(-1);
    EXPECT_EQ(n, std::numeric_limits<gint::Int128>::min());
    const gint::Int256 divisor = (gint::Int256(1) << 128) + 1;
    EXPECT_EQ(n % divisor, gint::Int256(n));
    EXPECT_EQ(n / -divisor, 0);
    EXPECT_EQ(n % -divisor, gint::Int256(n));
    EXPECT_EQ(n / (gint::Int256(1) << 127), -1);
    n /= divisor;
    EXPECT_EQ(n, 0);
}

TEST(WideIntegerArithmetic, Int128WideCarryBorrowWrap)
{
    using gint::Int128;
    using gint::UInt128;
    EXPECT_EQ(UInt128(-1) + UInt128(1), UInt128(0));
    EXPECT_EQ(UInt128(0) - UInt128(1), UInt128(-1));
    EXPECT_EQ(Int128(-1) + Int128(1), Int128(0));
    EXPECT_EQ(Int128(0) - Int128(1), Int128(-1));
}

TEST(WideIntegerArithmetic, Int256SameTypeSubtractionBoundaries)
{
    using gint::Int256;
    using gint::UInt256;
    UInt256 value = (UInt256(1) << 192) + (UInt256(1) << 64) + UInt256(7);
    EXPECT_EQ(value - value, UInt256(0));
    const UInt256 & same_value = value;
    value -= same_value;
    EXPECT_EQ(value, UInt256(0));
    EXPECT_EQ(UInt256(0) - UInt256(1), UInt256(-1));
    EXPECT_EQ(
        (UInt256(1) << 192) - ((UInt256(1) << 64) + UInt256(1)),
        (UInt256(UINT64_MAX) << 128) + (UInt256(UINT64_MAX - 1) << 64) + UInt256(UINT64_MAX));
    EXPECT_EQ(std::numeric_limits<Int256>::min() - Int256(1), std::numeric_limits<Int256>::max());
    EXPECT_EQ(std::numeric_limits<Int256>::max() - Int256(-1), std::numeric_limits<Int256>::min());
}

TEST(WideIntegerArithmetic, BasicOps)
{
    using U = gint::UInt128;
    EXPECT_EQ(U(1) + U(2), U(3));
    EXPECT_EQ(U(100) - U(40), U(60));
    EXPECT_EQ(U(10) * U(20), U(200));
    EXPECT_EQ(U(200) / U(10), U(20));
    EXPECT_EQ(U(200) % U(30), U(20));
}

TEST(WideIntegerArithmetic, SignedArithmetic)
{
    gint::integer<128, signed> a = -5;
    gint::integer<128, signed> b = 2;
    auto c = a + b;
    EXPECT_EQ(gint::to_string(c), "-3");
}

TEST(WideIntegerArithmetic, UInt256)
{
    using U = gint::integer<256, unsigned>;
    U a = (U(1) << 200) + (U(1) << 100) + 123;
    U b = (U(1) << 150) + 456;
    U c = a + b;
    EXPECT_TRUE(c > a);
    EXPECT_TRUE(c > b);
}

TEST(WideIntegerArithmetic, UInt512)
{
    using U = gint::integer<512, unsigned>;
    U a = (U(1) << 400) + (U(1) << 200) + 123456789;
    U b = (U(1) << 350) + (U(1) << 100) + 98765;
    U c = a + b;
    EXPECT_TRUE(c > a);
}

// From mul_limb_overflow_test.cpp
TEST(WideIntegerArithmetic, MulLimbOverflowAllOnes)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = 0;
    a += U256(0x46266a917dbcd870ULL);
    a += U256(0x90b7613918e3e357ULL) << 64;
    a += U256(0xbbc572685860e1c7ULL) << 128;
    a += U256(0xb2670508acb68230ULL) << 192;
    uint64_t rhs = 0xf2502093fcb85e1fULL;
    U256 res = a * rhs;
    EXPECT_EQ(gint::to_string(res), "38165250106338254442706927385283291263099041807018295318034436735252813010320");
}

TEST(WideIntegerArithmetic, PrefixPostfixIncrement128)
{
    using U128 = gint::integer<128, unsigned>;
    U128 a = (U128(1) << 64) - U128(1); // 2^64-1
    U128 prev = a++;
    EXPECT_EQ(prev, (U128(1) << 64) - U128(1));
    EXPECT_EQ(a, U128(1) << 64);
    ++a;
    EXPECT_EQ(a, (U128(1) << 64) + U128(1));
}

TEST(WideIntegerArithmetic, PrefixPostfixDecrement256)
{
    using U256 = gint::integer<256, unsigned>;
    U256 a = U256(1) << 128; // trigger borrow across multiple limbs
    U256 prev = a--;
    EXPECT_EQ(prev, U256(1) << 128);

    U256 expected = 0;
    expected += U256(0xffffffffffffffffULL);
    expected += U256(0xffffffffffffffffULL) << 64;
    EXPECT_EQ(a, expected);

    --a;
    U256 expected2 = 0;
    expected2 += U256(0xfffffffffffffffeULL);
    expected2 += U256(0xffffffffffffffffULL) << 64;
    EXPECT_EQ(a, expected2);
}

TEST(WideIntegerArithmetic, SubBorrowChain256)
{
    using U256 = gint::integer<256, unsigned>;
    U256 top = U256(1) << 192; // limb[3] = 1
    U256 one = 1;
    U256 diff = top - one; // cascaded borrow across 3 limbs

    U256 expected = 0;
    expected += U256(0xffffffffffffffffULL);
    expected += U256(0xffffffffffffffffULL) << 64;
    expected += U256(0xffffffffffffffffULL) << 128;
    EXPECT_EQ(diff, expected);
}

namespace
{
template <size_t Bits, typename Signed>
gint::integer<Bits, Signed> scalar_test_value(const std::array<uint64_t, Bits / 64> & words)
{
    gint::integer<Bits, Signed> value = 0;
    for (size_t i = 0; i < words.size(); ++i)
        value |= gint::integer<Bits, Signed>(words[i]) << (64 * i);
    return value;
}

template <size_t Bits, typename Signed>
void check_scalar_add_sub()
{
    using Int = gint::integer<Bits, Signed>;
    using Wide = unsigned __int128;
    std::mt19937_64 rng(0xaddu + Bits);
    const uint64_t scalars[] = {0, 1, 2, uint64_t(1) << 63, ~uint64_t(0)};
    SCOPED_TRACE(::testing::Message() << "bits=" << Bits << ", signed=" << std::is_signed<Signed>::value);
    // Taking the address without a cast must keep working for every width.
    const auto add = &Int::operator+=;
    const auto sub = &Int::operator-=;
    Int self = -1;
    (self.*add)(self);
    EXPECT_EQ(self, Int(-2));
    (self.*sub)(self);
    EXPECT_EQ(self, Int(0));

    // Exercise each chain length and add random samples at 256 and 512 bits.
    const unsigned samples = Bits == 256 || Bits == 512 ? 48 : 2 + 2 * (Bits / 64);
    for (unsigned sample = 0; sample < samples; ++sample)
    {
        std::array<uint64_t, Bits / 64> words = {{0}};
        for (size_t i = 0; i < words.size(); ++i)
            words[i] = sample == 0 ? 0 : sample == 1 ? ~uint64_t(0) : rng();
        if (sample >= 2 && sample < 2 + 2 * words.size())
            for (size_t i = 0; i <= (sample - 2) / 2; ++i)
                words[i] = sample % 2 ? ~uint64_t(0) : 0;
        const Int value = scalar_test_value<Bits, Signed>(words);
        SCOPED_TRACE(::testing::Message() << "sample=" << sample << ", value=" << gint::to_string(value));
        for (uint64_t scalar : scalars)
        {
            SCOPED_TRACE(::testing::Message() << "scalar=" << scalar);
            std::array<uint64_t, Bits / 64> sum = {{0}};
            std::array<uint64_t, Bits / 64> difference = {{0}};
            Wide carry = scalar;
            Wide borrow = scalar;
            for (size_t i = 0; i < words.size(); ++i)
            {
                const Wide added = Wide(words[i]) + carry;
                sum[i] = static_cast<uint64_t>(added);
                carry = added >> 64;
                // The extra high bit makes subtraction non-negative even for UINT64_MAX.
                const Wide subtracted = (Wide(1) << 64) + words[i] - borrow;
                difference[i] = static_cast<uint64_t>(subtracted);
                borrow = 1 - (subtracted >> 64);
            }
            const Int expected_sum = scalar_test_value<Bits, Signed>(sum);
            const Int expected_difference = scalar_test_value<Bits, Signed>(difference);
            EXPECT_EQ(value + scalar, expected_sum);
            EXPECT_EQ(scalar + value, expected_sum);
            EXPECT_EQ(value - scalar, expected_difference);
            Int assigned = value;
            assigned = assigned + scalar;
            EXPECT_EQ(assigned, expected_sum);
            assigned = scalar + value;
            EXPECT_EQ(assigned, expected_sum);
            assigned = assigned - scalar;
            EXPECT_EQ(assigned, value);
            assigned = value;
            assigned = assigned - scalar;
            EXPECT_EQ(assigned, expected_difference);
            assigned = value;
            EXPECT_EQ(&(assigned += scalar), &assigned);
            EXPECT_EQ(assigned, expected_sum);
            assigned = value;
            EXPECT_EQ(&(assigned -= scalar), &assigned);
            EXPECT_EQ(assigned, expected_difference);
        }
    }
}

template <typename Int, typename Scalar>
void check_scalar_overload(Scalar scalar)
{
    const Int wide_scalar(scalar);
    const Int lhs = (Int(1) << (Int::bits - 64)) | Int(27);
    static_assert(std::is_same<decltype(lhs + scalar), Int>::value, "scalar addition returns the wide type");
    static_assert(std::is_same<decltype(scalar + lhs), Int>::value, "commuted scalar addition returns the wide type");
    static_assert(std::is_same<decltype(lhs - scalar), Int>::value, "scalar subtraction returns the wide type");
    EXPECT_EQ(Int(lhs) + scalar, lhs + wide_scalar);
    EXPECT_EQ(scalar + Int(lhs), wide_scalar + lhs);
    EXPECT_EQ(Int(lhs) - scalar, lhs - wide_scalar);
    Int assigned = lhs;
    assigned += scalar;
    EXPECT_EQ(assigned, lhs + wide_scalar);
    assigned = lhs;
    assigned -= scalar;
    EXPECT_EQ(assigned, lhs - wide_scalar);
}

template <size_t Bits>
void check_scalar_overloads()
{
    using Int = gint::integer<Bits, signed>;
    const uint64_t one = 1;
    SCOPED_TRACE(Bits);
    EXPECT_EQ(std::numeric_limits<Int>::max() + one, std::numeric_limits<Int>::min());
    EXPECT_EQ(std::numeric_limits<Int>::min() - one, std::numeric_limits<Int>::max());
    check_scalar_overload<Int>(~uint64_t(0));
    check_scalar_overload<Int>(~0UL);
    check_scalar_overload<Int>(~0ULL);
    check_scalar_overload<Int>(static_cast<signed char>(-3));
    check_scalar_overload<Int>(static_cast<unsigned char>(255));
    check_scalar_overload<Int>(true);
    check_scalar_overload<Int>(-(static_cast<__int128>(1) << 80));
    check_scalar_overload<Int>(static_cast<unsigned __int128>(1) << 100);
    check_scalar_overload<Int>(-5.75);
    Int value = 10;
    value += static_cast<short>(-3);
    EXPECT_EQ(value, Int(7));
    value -= static_cast<short>(-3);
    EXPECT_EQ(value, Int(10));
}

} // namespace

TEST(WideIntegerArithmetic, U64ScalarCarryBorrowAllWidths)
{
    check_scalar_add_sub<64, signed>();
    check_scalar_add_sub<64, unsigned>();
    check_scalar_add_sub<128, signed>();
    check_scalar_add_sub<128, unsigned>();
    check_scalar_add_sub<256, signed>();
    check_scalar_add_sub<256, unsigned>();
    check_scalar_add_sub<512, signed>();
    check_scalar_add_sub<512, unsigned>();
    check_scalar_add_sub<1024, signed>();
    check_scalar_add_sub<1024, unsigned>();
}

TEST(WideIntegerArithmetic, ScalarAcross512BitHalves)
{
    using Int = gint::integer<512, signed>;
    const Int boundary = Int(1) << 256;
    const Int step = Int(1) << 63;
    const int64_t delta = std::numeric_limits<int64_t>::min();
    EXPECT_EQ(boundary + uint64_t(0), boundary);
    EXPECT_EQ(boundary - uint64_t(0), boundary);
    EXPECT_EQ((boundary - step) + (uint64_t(1) << 63), boundary);
    EXPECT_EQ(boundary - (uint64_t(1) << 63), boundary - step);
    EXPECT_EQ(boundary + delta, boundary - step);
    EXPECT_EQ(boundary - delta, boundary + step);
    EXPECT_EQ((boundary - step) - delta, boundary);
    EXPECT_EQ((boundary + step) + delta, boundary);
}

TEST(WideIntegerArithmetic, ScalarOverloadsAndSignedWrap)
{
    check_scalar_overloads<64>();
    check_scalar_overloads<128>();
    check_scalar_overloads<256>();
    check_scalar_overloads<512>();
    check_scalar_overloads<1024>();
}

#if __cplusplus >= 201402L
template <typename U, typename I>
constexpr bool constexpr_u64_scalar_add_sub_works()
{
    const uint64_t one = 1;
    const U all = ~U(0);
    const uint64_t largest = ~uint64_t(0);
    U assigned = all;
    assigned += one;
    if (assigned != U(0))
        return false;
    assigned -= one;
    return assigned == all && U(0) + largest == U(largest) && U(largest) - largest == U(0) && U(7) + uint64_t(0) == U(7)
        && std::numeric_limits<I>::max() + one == std::numeric_limits<I>::min()
        && std::numeric_limits<I>::min() - one == std::numeric_limits<I>::max() && all + one == U(0) && one + all == U(0)
        && U(0) - one == all && I(-1) + one == I(0) && one + I(-1) == I(0) && I(0) - one == I(-1)
        && (U(1) << (U::bits - 64)) - one == (all >> 64);
}
static_assert(constexpr_u64_scalar_add_sub_works<gint::UInt128, gint::Int128>(), "128-bit U64 scalar carry/borrow must remain constexpr");
static_assert(constexpr_u64_scalar_add_sub_works<gint::UInt256, gint::Int256>(), "256-bit U64 scalar carry/borrow must remain constexpr");
static_assert(
    constexpr_u64_scalar_add_sub_works<gint::integer<64, unsigned>, gint::integer<64, signed>>(),
    "64-bit U64 scalar carry/borrow must remain constexpr");
static_assert(
    constexpr_u64_scalar_add_sub_works<gint::integer<512, unsigned>, gint::integer<512, signed>>(),
    "512-bit U64 scalar carry/borrow must remain constexpr");
static_assert(
    constexpr_u64_scalar_add_sub_works<gint::integer<1024, unsigned>, gint::integer<1024, signed>>(),
    "1024-bit U64 scalar carry/borrow must remain constexpr");
#endif

TEST(WideIntegerArithmetic, Int128WholeWordUpdatesAcrossLimbAndSignBoundaries)
{
    using gint::Int128;
    using gint::UInt128;
    const UInt128 limb = UInt128(1) << 64;
    UInt128 value = limb - 1;
    EXPECT_EQ(value++, limb - 1);
    EXPECT_EQ(value, limb);
    EXPECT_EQ(value--, limb);
    EXPECT_EQ(value, limb - 1);
    EXPECT_EQ(&++value, &value);
    EXPECT_EQ(value, limb);
    EXPECT_EQ(&--value, &value);
    EXPECT_EQ(value, limb - 1);

    Int128 signed_value = std::numeric_limits<Int128>::max();
    EXPECT_EQ(++signed_value, std::numeric_limits<Int128>::min());
    EXPECT_EQ(-signed_value, signed_value);
    EXPECT_EQ(--signed_value, std::numeric_limits<Int128>::max());
    value = limb + 1;
    value *= value;
    EXPECT_EQ(value, limb * 2 + 1);
    value += value;
    EXPECT_EQ(value, limb * 4 + 2);
    value -= value;
    EXPECT_EQ(value, 0);
}
