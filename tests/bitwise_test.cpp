#include <gint/gint.h>
#include <gtest/gtest.h>

namespace
{
template <typename Int, typename Scalar>
void check_bitwise(const Int & value, Scalar mask, const Int & intersection, const Int & combined, const Int & difference)
{
    SCOPED_TRACE(::testing::Message() << "bits=" << Int::bits << ", value=" << value << ", mask=" << Int(mask));
    EXPECT_EQ(value & mask, intersection);
    EXPECT_EQ(mask & value, intersection);
    EXPECT_EQ(value | mask, combined);
    EXPECT_EQ(mask | value, combined);
    EXPECT_EQ(value ^ mask, difference);
    EXPECT_EQ(mask ^ value, difference);

    Int assigned = value;
    assigned &= mask;
    EXPECT_EQ(assigned, intersection);
    assigned = value;
    assigned |= mask;
    EXPECT_EQ(assigned, combined);
    assigned = value;
    assigned ^= mask;
    EXPECT_EQ(assigned, difference);
}
}

TEST(WideIntegerBitwise, BasicOps)
{
    using U = gint::UInt128;
    check_bitwise(U(10), U(12), U(8), U(14), U(6));
}

TEST(WideIntegerBitwise, ScalarExtensionAndTruncation)
{
    using U64 = gint::integer<64, unsigned>;
    using U = gint::UInt256;
    using S = gint::integer<1024, signed>;
    using u128 = unsigned __int128;
    const u128 mask = (u128(1) << 127) | 12;
    check_bitwise(U64(10), mask, U64(8), U64(14), U64(6));

    const U high = U(1) << 255;
    const U middle = U(1) << 127;
    check_bitwise(high + 10, mask, U(8), high + middle + 14, high + middle + 6);
    check_bitwise(high + 10, __int128(-4), high + 8, U(-2), U(-10) - high);
    check_bitwise(S(-6), 12u, S(8), S(-2), S(-10));
    check_bitwise(gint::Int128(-6), -4, gint::Int128(-8), gint::Int128(-2), gint::Int128(6));
}

TEST(WideIntegerBitwise, BitwiseNot)
{
    gint::integer<128, unsigned> a = 0;
    auto b = ~a;
    EXPECT_EQ(gint::to_string(b), "340282366920938463463374607431768211455");
}

TEST(WideIntegerBitwise, UInt128XorHighAndLowLimbs)
{
    using U = gint::integer<128, unsigned>;
    const U high = U(1) << 64;
    const U a = high | U(0xF0F0F0F0F0F0F0F0ULL);
    const U b = high | U(0x0F0F0F0F0F0F0F0FULL);
    EXPECT_EQ(a ^ b, U(0xFFFFFFFFFFFFFFFFULL));
}

TEST(WideIntegerBitwise, BitwiseAndShift256)
{
    using U = gint::integer<256, unsigned>;
    U v = 1;
    U s = v << 128;
    EXPECT_EQ((s >> 128), v);
    EXPECT_EQ((s & v), U(0));
}

TEST(WideIntegerBitwise, BitwiseOps512)
{
    using U = gint::integer<512, unsigned>;
    U a = U(1) << 511;
    U b = U(1);
    EXPECT_EQ((a | b) & a, a);
}
