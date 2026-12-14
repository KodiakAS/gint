#include <algorithm>
#include <array>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <gint/gint.h>
#ifndef GINT_CHECK_ONLY
#    include <benchmark/benchmark.h>
#endif

namespace baseline
{
using U128 = unsigned __int128;
using I128 = __int128;
constexpr size_t batch = 1024;
constexpr size_t sort_size = 256;
constexpr size_t refill = 16;
constexpr uint64_t seed = UINT64_C(0xc4f7a6482e173d9b);
using GInt = gint::Int128;
using GUint = gint::UInt128;
static_assert(sizeof(GInt) == 16 && sizeof(GUint) == 16, "128-bit storage");
static_assert(sizeof(U128) == 16 && sizeof(I128) == 16, "128-bit builtin");

struct Builtin
{
    using U = U128;
    using I = I128;
};
struct Gint
{
    using U = GUint;
    using I = GInt;
};
struct BuiltinGuarded : Builtin
{
};
struct BuiltinExact : Builtin
{
};

enum class Profile
{
    Random,
    MixedZero,
    Odd,
    Equal,
    ScalarCmp,
    Scalar64Low,
    Scalar64High,
    Carry,
    NoCarry,
    Pow2,
    Small32,
    Mid64,
    WideSweep,
    Large126,
    Band126_127,
    TopBit,
    FixedPoint,
    ValidShift,
    ExtendedShift,
    FloatCommon,
    FloatRounding
};

struct Rng
{
    uint64_t state = seed;
    uint64_t next()
    {
        uint64_t x = (state += UINT64_C(0x9e3779b97f4a7c15));
        x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
        return x ^ (x >> 31);
    }
    U128 wide()
    {
        const uint64_t hi = next();
        const uint64_t lo = next();
        return (U128(hi) << 64) | lo;
    }
};

struct Row
{
    U128 ua, ub;
    I128 ia, ib, small_i;
    uint64_t u64;
    uint32_t u32, shift_u;
    int64_t i64;
    int32_t i32;
    int shift_i;
    double small_d, wide_d, positive_d, cmp_d;
    float wide_f;
};

U128 magnitude(U128 x, Profile profile, bool sign)
{
    switch (profile)
    {
        case Profile::Pow2:
            return U128(1) << (x % (sign ? 127 : 128));
        case Profile::Small32:
            return uint32_t(x) | 1u;
        case Profile::Mid64:
            return uint64_t(x) | (UINT64_C(1) << 32);
        case Profile::Large126:
            return (x & ((U128(1) << 126) - 1)) | (U128(1) << 64);
        case Profile::Band126_127:
            return (x & ((U128(1) << 126) - 1)) | (U128(1) << 126);
        case Profile::TopBit:
            return sign ? (U128(1) << 127) : x | (U128(1) << 127);
        default:
            std::abort();
    }
}

std::array<Row, batch> generate(Profile profile)
{
    Rng rng;
    std::array<Row, batch> rows;
    constexpr U128 top = U128(1) << 127;
    for (size_t i = 0; i < batch; ++i)
    {
        Row & r = rows[i];
        r.ua = rng.wide();
        r.ub = rng.wide();
        r.ia = I128(r.ua);
        r.ib = I128(r.ub);
        r.u64 = rng.next();
        r.u32 = uint32_t(rng.next()) | 1u;
        r.i64 = int64_t(rng.next() | 1u);
        r.i32 = int32_t(rng.next());
        r.shift_u = uint32_t(rng.next() % 128);
        r.shift_i = int(r.shift_u);
        r.small_i = int32_t(rng.next());
        r.small_d = double(r.small_i) + 0.25;
        const double significand = 1.0 + std::ldexp(double(rng.next() >> 12), -52);
        const double positive = std::ldexp(significand, 32 + int(rng.next() % 95));
        const bool neg = (rng.next() & 1) != 0;
        r.wide_d = neg ? -positive : positive;
        r.positive_d = std::ldexp(significand, 32 + int(rng.next() % 96));
        const float f = std::ldexp(float(1.0 + std::ldexp(double(rng.next() >> 42), -22)), 32 + int(rng.next() % 95));
        r.wide_f = neg ? -f : f;
        r.cmp_d = r.wide_d;
        switch (profile)
        {
            case Profile::MixedZero:
                if ((r.u64 & 1) != 0)
                    r.ua = 0;
                break;
            case Profile::Odd:
                r.ua |= 1;
                r.ub |= 1;
                r.ia |= 1;
                r.ib |= 1;
                break;
            case Profile::Equal:
                if (r.u64 & 1)
                    r.ub = r.ua;
                break;
            case Profile::ScalarCmp:
                if (r.u64 & 1)
                {
                    r.ua = uint64_t(r.ua);
                    r.ia = int32_t(r.ia);
                }
                break;
            case Profile::Scalar64Low:
                r.u64 = (r.u64 & ((UINT64_C(1) << 63) - 1)) | 1u;
                break;
            case Profile::Scalar64High:
                r.u64 |= UINT64_C(1) << 63;
                break;
            case Profile::Carry:
                r.ua |= UINT64_MAX;
                break;
            case Profile::NoCarry:
                r.ua &= ~U128(1);
                break;
            case Profile::WideSweep: {
                // Equal coverage by bit length, including long-quotient cases rare in random 126-bit samples.
                const U128 top_bit = U128(1) << (64 + i % 62);
                r.ub = top_bit | (r.ub & (top_bit - 1)) | 1;
                r.ib = (r.u64 & 1) ? -I128(r.ub) : I128(r.ub);
                break;
            }
            case Profile::Pow2:
            case Profile::Small32:
            case Profile::Mid64:
            case Profile::Large126:
            case Profile::Band126_127:
            case Profile::TopBit: {
                const U128 m = magnitude(r.ub, profile, true);
                r.ub = magnitude(r.ub, profile, false);
                r.ib = I128((r.u64 & 1) ? U128(0) - m : m);
                if (U128(r.ia) == top && r.ib == -1)
                    r.ia = 0;
                if (profile == Profile::TopBit && i % 8 == 0)
                {
                    r.ia = I128(top);
                    r.ua = r.ub;
                }
                break;
            }
            case Profile::FixedPoint:
                r.ia = int64_t(r.ia);
                r.i64 = int32_t(r.i64);
                break;
            case Profile::ExtendedShift:
                r.shift_u = uint32_t(rng.next() % 161);
                r.shift_i = int(r.shift_u) - 16;
                break;
            case Profile::FloatCommon:
                if (i % 2)
                {
                    r.ia = r.small_i;
                    r.cmp_d = double(r.i32) + 0.25;
                }
                break;
            case Profile::FloatRounding: {
                const I128 edge = I128(1) << (55 + r.shift_u % 70);
                const I128 boundary = neg ? -edge : edge;
                r.ia = boundary + int(i % 3) - 1;
                r.cmp_d = double(boundary);
                if (i % 13 == 0)
                    r.cmp_d = std::numeric_limits<double>::quiet_NaN();
                if (i % 13 == 1)
                    r.cmp_d = std::numeric_limits<double>::infinity();
                if (i % 13 == 2)
                    r.cmp_d = -std::numeric_limits<double>::infinity();
                break;
            }
            default:
                break;
        }
    }
    return rows;
}

template <class B>
struct Inputs
{
    template <class T>
    using Array = std::array<T, batch>;
    Array<typename B::U> ua, ub;
    Array<typename B::I> ia, ib, small_i;
    Array<uint64_t> u64;
    Array<uint32_t> u32, shift_u;
    Array<int64_t> i64;
    Array<int32_t> i32;
    Array<int> shift_i;
    Array<double> small_d, wide_d, positive_d, cmp_d;
    Array<float> wide_f;
    explicit Inputs(const std::array<Row, batch> & rows)
    {
        for (size_t i = 0; i < batch; ++i)
        {
            const Row & r = rows[i];
            ua[i] = typename B::U(r.ua);
            ub[i] = typename B::U(r.ub);
            ia[i] = typename B::I(r.ia);
            ib[i] = typename B::I(r.ib);
            small_i[i] = typename B::I(r.small_i);
            u64[i] = r.u64;
            u32[i] = r.u32;
            i64[i] = r.i64;
            i32[i] = r.i32;
            shift_u[i] = r.shift_u;
            shift_i[i] = r.shift_i;
            small_d[i] = r.small_d;
            wide_d[i] = r.wide_d;
            positive_d[i] = r.positive_d;
            wide_f[i] = r.wide_f;
            cmp_d[i] = r.cmp_d;
        }
    }
};

template <class T, size_t Count, size_t Items = batch, bool Refill = false>
struct Shape
{
    using Value = T;
    static constexpr size_t count = Count;
    static constexpr size_t items = Items;
    static constexpr bool needs_refill = Refill;
};

template <class Op, class B>
using Out = std::array<typename Op::template Layout<B>::Value, Op::template Layout<B>::count>;

#define INLINE inline __attribute__((always_inline))

// Elementwise kernels keep all results observable using same-size output arrays.
#define ELEMENT(ID, TYPE, EXPR) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<TYPE, batch>; \
        template <class B> \
        static INLINE void run(const Inputs<B> & x, Out<ID, B> & out) \
        { \
            using T = TYPE; \
            for (size_t i = 0; i < batch; ++i) \
                out[i] = T(EXPR); \
        } \
    }

#define ASSIGN(ID, TYPE, FIELD, OP, RHS) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<TYPE, batch>; \
        template <class B> \
        static INLINE void run(const Inputs<B> & x, Out<ID, B> & out) \
        { \
            using T = TYPE; \
            for (size_t i = 0; i < batch; ++i) \
            { \
                T value = x.FIELD[i]; \
                value OP RHS; \
                out[i] = value; \
            } \
        } \
    }

#define REDUCE(ID, TYPE, INITIAL, UPDATE) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<TYPE, 1>; \
        template <class B> \
        static INLINE void run(const Inputs<B> & x, Out<ID, B> & out) \
        { \
            using T = TYPE; \
            T acc = T(INITIAL); \
            for (size_t i = 0; i < batch; ++i) \
            { \
                UPDATE; \
            } \
            out[0] = acc; \
        } \
    }

REDUCE(CmpLTU, uint64_t, 0, acc += (x.ua[i] < x.ub[i]));
REDUCE(CmpLTI, uint64_t, 0, acc += (x.ia[i] < x.ib[i]));
REDUCE(CmpLTSelectU, typename B::U, 0, acc += (x.ua[i] < x.ub[i]) ? x.ua[i] : x.ub[i]);
REDUCE(CmpLTSelectI, typename B::I, 0, acc += (x.ia[i] < x.ib[i]) ? x.ia[i] : x.ib[i]);
REDUCE(CmpLEI, uint64_t, 0, acc += (x.ia[i] <= x.ib[i]));
REDUCE(CmpGTU, uint64_t, 0, acc += (x.ua[i] > x.ub[i]));
REDUCE(CmpEQU, uint64_t, 0, acc += (x.ua[i] == x.ub[i]));
REDUCE(CmpScalarLTI64, uint64_t, 0, acc += (x.ia[i] < x.i64[i]));
REDUCE(CmpScalarLTI32, uint64_t, 0, acc += (x.ia[i] < x.i32[i]));
REDUCE(CmpScalarLTU64, uint64_t, 0, acc += (x.ua[i] < x.u64[i]));

#define DIVISION(ID, TYPE, FIELD, RHS) \
    ELEMENT(Div##ID, TYPE, x.FIELD[i] / RHS); \
    ELEMENT(Mod##ID, TYPE, x.FIELD[i] % RHS); \
    ASSIGN(DivAssign##ID, TYPE, FIELD, /=, RHS); \
    ASSIGN(ModAssign##ID, TYPE, FIELD, %=, RHS)

DIVISION(Const10ULit, typename B::U, ua, 10);
DIVISION(Const10USame, typename B::U, ua, T(10));
DIVISION(Const10ILit, typename B::I, ia, 10);
DIVISION(Const64U, typename B::U, ua, 64);
DIVISION(Const64I, typename B::I, ia, 64);
DIVISION(Const1e9U, typename B::U, ua, 1000000000);
DIVISION(Const1e9I, typename B::I, ia, 1000000000);
DIVISION(Const1e19U, typename B::U, ua, uint64_t(UINT64_C(10000000000000000000)));
ELEMENT(DivNarrowByLargeConst, typename B::U, T(x.u64[i]) / ((T(1) << 80) + 3));
ELEMENT(ModNarrowByLargeConst, typename B::U, T(x.u64[i]) % ((T(1) << 80) + 3));
DIVISION(ScalarU32, typename B::U, ua, x.u32[i]);
DIVISION(ScalarU64, typename B::U, ua, x.u64[i]);
DIVISION(ScalarI64, typename B::I, ia, x.i64[i]);
DIVISION(DynamicU, typename B::U, ua, x.ub[i]);
DIVISION(DynamicI, typename B::I, ia, x.ib[i]);

template <class T>
INLINE void quot_rem(Builtin, T a, T b, T & q, T & r)
{
    q = a / b;
    r = a % b;
}

template <class T>
INLINE void quot_rem(Gint, const T & a, const T & b, T & q, T & r)
{
    const auto result = gint::divmod(a, b);
    q = result.quotient;
    r = result.remainder;
}

#define DIVMOD(ID, TYPE, FIELD_A, FIELD_B) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<TYPE, batch * 2>; \
        template <class B> \
        static INLINE void run(const Inputs<B> & x, Out<ID, B> & out) \
        { \
            for (size_t i = 0; i < batch; ++i) \
                quot_rem(B{}, x.FIELD_A[i], x.FIELD_B[i], out[2 * i], out[2 * i + 1]); \
        } \
    }

DIVMOD(DivModU, typename B::U, ua, ub);
DIVMOD(DivModI, typename B::I, ia, ib);
REDUCE(ReduceSumU, typename B::U, 0, acc += x.ua[i]);
REDUCE(ReduceSumI, typename B::I, 0, acc += x.ia[i]);
REDUCE(ReduceDotU, typename B::U, 0, acc += x.ua[i] * x.ub[i]);
REDUCE(ReduceDotI, typename B::I, 0, acc += x.ia[i] * x.ib[i]);
REDUCE(ReduceThresholdCountU, uint64_t, 0, acc += (x.ua[i] < x.ub[0]));
REDUCE(ReduceThresholdCountI, uint64_t, 0, acc += (x.ia[i] < x.ib[0]));
REDUCE(ReduceMinU, typename B::U, x.ua[0], acc = x.ua[i] < acc ? x.ua[i] : acc);
REDUCE(ReduceMinI, typename B::I, x.ia[0], acc = x.ia[i] < acc ? x.ia[i] : acc);
REDUCE(ReduceMinUpdateU, typename B::U, x.ua[0], if (x.ua[i] < acc) acc = x.ua[i]);
REDUCE(ReduceMinUpdateI, typename B::I, x.ia[0], if (x.ia[i] < acc) acc = x.ia[i]);
ELEMENT(FixedPointScaleDiv, typename B::I, (x.ia[i] * x.i64[i]) / 1000000000);
ELEMENT(MultiplyShiftMix, typename B::U, (x.ua[i] * x.ub[i]) >> 37);

#define SORT(ID, TYPE, FIELD) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<TYPE, sort_size, sort_size, true>; \
        template <class B> \
        static void reset(const Inputs<B> & x, Out<ID, B> & out, size_t k) \
        { \
            std::copy_n(x.FIELD.begin() + sort_size * (k % (batch / sort_size)), sort_size, out.begin()); \
        } \
        template <class B> \
        static INLINE void run(const Inputs<B> &, Out<ID, B> & out) \
        { \
            std::sort(out.begin(), out.end()); \
        } \
    }

SORT(StdSortU, typename B::U, ua);
SORT(StdSortI, typename B::I, ia);

#define BASIC(ID, EXPR) \
    ELEMENT(ID##U, typename B::U, EXPR(x.ua[i], x.ub[i])); \
    ELEMENT(ID##I, typename B::I, EXPR(x.ia[i], x.ib[i]))
#define PLUS(A, B) ((A) + (B))
#define MINUS(A, B) ((A) - (B))
#define TIMES(A, B) ((A) * (B))
#define AND(A, B) ((A) & (B))
#define OR(A, B) ((A) | (B))
#define XOR(A, B) ((A) ^ (B))
#define NOT(A, B) (~(A))
BASIC(Add, PLUS);
BASIC(Sub, MINUS);
BASIC(Mul, TIMES);
BASIC(BitAnd, AND);
BASIC(BitOr, OR);
BASIC(BitXor, XOR);
BASIC(BitNot, NOT);
REDUCE(AddChainU, typename B::U, x.ua[0], acc += x.ub[i]);
REDUCE(AddChainI, typename B::I, x.ia[0], acc += x.ib[i]);
REDUCE(MulChainU, typename B::U, x.ua[0], acc *= x.ub[i]);
REDUCE(MulChainI, typename B::I, x.ia[0], acc *= x.ib[i]);
ELEMENT(SubScalar, typename B::U, x.ua[i] - x.u64[i]);
ELEMENT(SubScalarRev, typename B::U, x.u64[i] - x.ua[i]);
ELEMENT(BitAndScalar, typename B::I, x.ia[i] & x.i32[i]);
ELEMENT(MulScalarU, typename B::U, x.ua[i] * x.u64[i]);
ELEMENT(MulScalarI, typename B::I, x.ia[i] * x.i64[i]);
ELEMENT(UnaryNegI, typename B::I, -x.ia[i]);
ELEMENT(UnaryNegU, typename B::U, -x.ua[i]);

#define MEMORY(ID, COUNT, UPDATE) \
    struct ID \
    { \
        template <class B> \
        using Layout = Shape<typename B::U, COUNT, batch, true>; \
        template <class B> \
        static void reset(const Inputs<B> & x, Out<ID, B> & out, size_t) \
        { \
            std::copy(x.ua.begin(), x.ua.end(), out.begin()); \
        } \
        template <class B> \
        static INLINE void run(const Inputs<B> & x, Out<ID, B> & out) \
        { \
            (void)x; \
            for (size_t i = 0; i < batch; ++i) \
            { \
                UPDATE; \
            } \
        } \
    }

MEMORY(MemAddAssign, batch, out[i] += x.ub[i]);
MEMORY(MemSubAssign, batch, out[i] -= x.ub[i]);
MEMORY(MemAddAssignU64, batch, out[i] += x.u64[i]);
MEMORY(MemSubAssignU64, batch, out[i] -= x.u64[i]);
MEMORY(MemMulAssignU64, batch, out[i] *= x.u64[i]);
MEMORY(PreIncMem, batch, ++out[i]);
MEMORY(PostIncMem, 2 * batch, out[batch + i] = out[i]++);
MEMORY(PreDecMem, batch, --out[i]);
MEMORY(PostDecMem, 2 * batch, out[batch + i] = out[i]--);

ELEMENT(ShlConst1U, typename B::U, x.ua[i] << 1);
ELEMENT(ShlConst37U, typename B::U, x.ua[i] << 37);
ELEMENT(ShrConst37U, typename B::U, x.ua[i] >> 37);
ELEMENT(ShrConst37I, typename B::I, x.ia[i] >> 37);
ELEMENT(ShrConst64U, typename B::U, x.ua[i] >> 64);

template <class T>
INLINE T signed_left(Builtin, T x, int n)
{
    return T(U128(x) << n);
}
template <class T>
INLINE T signed_left(Gint, T x, int n)
{
    return x << n;
}
// Preserve the signed gint operator while keeping builtin signed left shift defined in C++11.
ELEMENT(ShlConstSigned1, typename B::I, signed_left(B{}, x.ia[i], 1));
ELEMENT(ShlConstSigned37, typename B::I, signed_left(B{}, x.ia[i], 37));

template <class B, class T, class S>
INLINE T shift_left(B, T x, S n)
{
    return x << n;
}
template <class T, class S>
INLINE T shift_left(BuiltinGuarded, T x, S n)
{
    if (std::is_signed<S>::value && n <= S(0))
        return x;
    return uint32_t(n) < 128 ? T(x << n) : T(0);
}
template <class B, class T, class S>
INLINE T shift_right(B, T x, S n)
{
    return x >> n;
}
template <class T, class S>
INLINE T shift_right(BuiltinGuarded, T x, S n)
{
    if (std::is_signed<S>::value && n <= S(0))
        return x;
    return uint32_t(n) < 128 ? T(x >> n) : (std::is_same<T, I128>::value ? T(x >> 127) : T(0));
}
ELEMENT(ShlVarU32, typename B::U, shift_left(B{}, x.ua[i], x.shift_u[i]));
ELEMENT(ShlVarInt, typename B::U, shift_left(B{}, x.ua[i], x.shift_i[i]));
ELEMENT(ShrVarU32, typename B::U, shift_right(B{}, x.ua[i], x.shift_u[i]));
ELEMENT(ShrVarInt, typename B::I, shift_right(B{}, x.ia[i], x.shift_i[i]));

ELEMENT(FromI32, typename B::I, x.i32[i]);
ELEMENT(FromU64, typename B::U, x.u64[i]);
ELEMENT(ToBool, bool, x.ua[i]);
ELEMENT(FromDoubleSmall, typename B::I, x.small_d[i]);
ELEMENT(FromDoubleWideI, typename B::I, x.wide_d[i]);
ELEMENT(FromDoubleWideU, typename B::U, x.positive_d[i]);
ELEMENT(FromFloatWide, typename B::I, x.wide_f[i]);
ELEMENT(ToDoubleSmall, double, x.small_i[i]);
ELEMENT(ToDoubleWideI, double, x.ia[i]);
ELEMENT(ToDoubleWideU, double, x.ua[i]);
ELEMENT(ToFloatWide, float, x.ua[i]);

INLINE bool less_double(Builtin, I128 a, double b)
{
    return double(a) < b;
}
INLINE bool less_double(Gint, const GInt & a, double b)
{
    return a < b;
}
INLINE bool less_double(BuiltinExact, I128 a, double b)
{
    // Check range before the cast. A fractional positive b makes a == trunc(b) strictly less.
    if (std::isnan(b))
        return false;
    if (b >= 170141183460469231731687303715884105728.0)
        return true;
    if (b < -170141183460469231731687303715884105728.0)
        return false;
    const I128 integer = I128(b);
    return a < integer || (a == integer && b > 0 && b < 4503599627370496.0 && double(integer) < b);
}
REDUCE(CmpDouble, uint64_t, 0, acc += less_double(B{}, x.ia[i], x.cmp_d[i]));
// Self-check both references element for element, independently from the timed reduction.
ELEMENT(CmpDoubleBits, bool, less_double(B{}, x.ia[i], x.cmp_d[i]));

#undef INLINE

template <class Op, class B>
__attribute__((noinline)) void hot(const Inputs<B> & inputs, Out<Op, B> & outputs)
{
    Op::template run<B>(inputs, outputs);
}

template <class Op, class B>
typename std::enable_if<Op::template Layout<B>::needs_refill>::type reset(const Inputs<B> & x, Out<Op, B> & out, size_t k)
{
    Op::template reset<B>(x, out, k);
}

template <class Op, class B>
typename std::enable_if<!Op::template Layout<B>::needs_refill>::type reset(const Inputs<B> &, Out<Op, B> &, size_t)
{
}

template <class T>
U128 canonical(T x)
{
    return U128(x);
}
U128 canonical(float x)
{
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    return bits;
}
U128 canonical(double x)
{
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    return bits;
}

template <class T, size_t N>
uint64_t checksum(const std::array<T, N> & values)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (const auto & value : values)
    {
        const U128 bits = canonical(value);
        hash = (hash ^ uint64_t(bits)) * UINT64_C(1099511628211);
        hash = (hash ^ uint64_t(bits >> 64)) * UINT64_C(1099511628211);
    }
    return hash;
}

template <class Op, class L, class R>
size_t compare(const char * name, const Inputs<L> & lhs, const Inputs<R> & rhs, bool may_differ = false)
{
    Out<Op, L> a{};
    Out<Op, R> b{};
    size_t mismatches = 0;
    const size_t copies = Op::template Layout<L>::needs_refill ? refill : 1;
    for (size_t k = 0; k < copies; ++k)
    {
        reset<Op>(lhs, a, k);
        reset<Op>(rhs, b, k);
        hot<Op>(lhs, a);
        hot<Op>(rhs, b);
        for (size_t i = 0; i < a.size(); ++i)
        {
            if (canonical(a[i]) == canonical(b[i]))
                continue;
            ++mismatches;
            if (!may_differ)
            {
                const U128 l = canonical(a[i]);
                const U128 r = canonical(b[i]);
                std::fprintf(
                    stderr,
                    "%s copy %zu index %zu differs: %016llx%016llx vs %016llx%016llx\n",
                    name,
                    k,
                    i,
                    static_cast<unsigned long long>(l >> 64),
                    static_cast<unsigned long long>(l),
                    static_cast<unsigned long long>(r >> 64),
                    static_cast<unsigned long long>(r));
                std::exit(2);
            }
        }
        const auto left_hash = checksum(a);
        const auto right_hash = checksum(b);
        if (!may_differ && left_hash != right_hash)
            std::abort();
        if (k == 0)
        {
            std::printf(
                "CHECK\t%s\t%016llx\t%016llx\n",
                name,
                static_cast<unsigned long long>(left_hash),
                static_cast<unsigned long long>(right_hash));
        }
    }
    return mismatches;
}

#ifndef GINT_CHECK_ONLY
template <class Op, class B>
void run(benchmark::State & state, const std::shared_ptr<const Inputs<B>> & input)
{
    const bool needs_refill = Op::template Layout<B>::needs_refill;
    const size_t slots = needs_refill ? refill : 1;
    auto outputs = std::unique_ptr<Out<Op, B>[]>(new Out<Op, B>[slots] {});
    size_t slot = 0;
    for (auto _ : state)
    {
        (void)_;
        if (needs_refill && slot == 0)
        {
            state.PauseTiming();
            for (size_t k = 0; k < slots; ++k)
                reset<Op>(*input, outputs[k], k);
            state.ResumeTiming();
        }
        auto * out = &outputs[slot];
        hot<Op>(*input, *out);
        // Escape the output buffer once per batch. The kernels contain no benchmark barriers.
        benchmark::DoNotOptimize(out);
        benchmark::ClobberMemory();
        if (needs_refill)
            slot = (slot + 1) % refill;
    }
    constexpr auto items = Op::template Layout<B>::items;
    state.SetItemsProcessed(state.iterations() * items);
    state.counters["batch_items"] = double(items);
}
#endif

template <class Op, class B>
void register_variant(const std::string & name, const char * variant, const std::shared_ptr<const Inputs<B>> & input)
{
#ifndef GINT_CHECK_ONLY
    benchmark::RegisterBenchmark((name + "/" + variant).c_str(), [input](benchmark::State & state) { run<Op>(state, input); })
        ->Unit(benchmark::kNanosecond);
#else
    (void)name;
    (void)variant;
    (void)input;
#endif
}

template <class B>
std::shared_ptr<const Inputs<B>> materialize(const std::array<Row, batch> & rows)
{
    return std::make_shared<const Inputs<B>>(rows);
}

template <class Op, class Reference = Builtin>
void add(const char * name, const char * symbol, Profile profile = Profile::Random, const char * reference = "Builtin")
{
    const auto rows = generate(profile);
    const auto builtin = materialize<Reference>(rows);
    const auto gint = materialize<Gint>(rows);
    compare<Op>(name, *gint, *builtin);
    register_variant<Op>(name, reference, builtin);
    register_variant<Op>(name, "Gint", gint);
    std::printf("CASE\t%s\t%s\t%s\t%zu\n", name, symbol, reference, Op::template Layout<Gint>::items);
}

template <class Op>
void shifts(const char * name, const char * symbol)
{
    const auto rows = generate(Profile::ValidShift);
    const auto raw = materialize<Builtin>(rows);
    const auto guarded = materialize<BuiltinGuarded>(rows);
    const auto gint = materialize<Gint>(rows);
    compare<Op>(name, *gint, *raw);
    compare<Op>((std::string(name) + "/BuiltinGuarded").c_str(), *gint, *guarded);
    register_variant<Op>(name, "Builtin", raw);
    register_variant<Op>(name, "BuiltinGuarded", guarded);
    register_variant<Op>(name, "Gint", gint);
    std::printf("CASE\t%s\t%s\tBuiltin\t%zu\n", name, symbol, batch);
}

void floating_compare(const char * name, Profile profile, bool rounding_sensitive)
{
    const auto rows = generate(profile);
    const auto raw = materialize<Builtin>(rows);
    const auto exact = materialize<BuiltinExact>(rows);
    const auto gint = materialize<Gint>(rows);
    compare<CmpDouble>(name, *gint, *exact);
    compare<CmpDoubleBits>((std::string(name) + "/BuiltinExact").c_str(), *gint, *exact);
    const auto mismatches = compare<CmpDoubleBits>((std::string(name) + "/Builtin").c_str(), *gint, *raw, rounding_sensitive);
    if (rounding_sensitive && mismatches == 0)
        std::abort();
    std::printf("FLOAT_MISMATCHES\t%s\t%zu\n", name, mismatches);
    register_variant<CmpDouble>(name, "Builtin", raw);
    register_variant<CmpDouble>(name, "BuiltinExact", exact);
    register_variant<CmpDouble>(name, "Gint", gint);
    std::printf("CASE\t%s\tCmpDouble\t%s\t%zu\n", name, rounding_sensitive ? "BuiltinExact" : "Builtin", batch);
}

#define ADD(ID, NAME) add<ID>(NAME, #ID)
#define ADDP(ID, NAME, PROFILE) add<ID>(NAME, #ID, Profile::PROFILE)
#define ADD_DIV(ID, PREFIX, SUFFIX, PROFILE) \
    ADDP(Div##ID, "Div" PREFIX "/" SUFFIX, PROFILE); \
    ADDP(Mod##ID, "Mod" PREFIX "/" SUFFIX, PROFILE); \
    ADDP(DivAssign##ID, "DivAssign" PREFIX "/" SUFFIX, PROFILE); \
    ADDP(ModAssign##ID, "ModAssign" PREFIX "/" SUFFIX, PROFILE)

void register_cases()
{
    ADD(CmpLTU, "CmpLT/U128");
    ADD(CmpLTI, "CmpLT/I128");
    ADD(CmpLTSelectU, "CmpLTSelect/U128");
    ADD(CmpLTSelectI, "CmpLTSelect/I128");
    ADD(CmpLEI, "CmpLE/I128");
    ADD(CmpGTU, "CmpGT/U128");
    ADDP(CmpEQU, "CmpEQ/U128", Equal);
    ADDP(CmpScalarLTI64, "CmpScalarLT/I128_i64", ScalarCmp);
    ADDP(CmpScalarLTI32, "CmpScalarLT/I128_i32", ScalarCmp);
    ADDP(CmpScalarLTU64, "CmpScalarLT/U128_u64", ScalarCmp);

    ADD_DIV(Const10ULit, "Const10", "U128_lit", Random);
    ADD_DIV(Const10USame, "Const10", "U128_same", Random);
    ADD_DIV(Const10ILit, "Const10", "I128_lit", Random);
    ADD_DIV(Const64U, "Const64", "U128_lit", Random);
    ADD_DIV(Const64I, "Const64", "I128_lit", Random);
    ADD_DIV(Const1e9U, "Const1e9", "U128_lit", Random);
    ADD_DIV(Const1e9I, "Const1e9", "I128_lit", Random);
    ADD_DIV(Const1e19U, "Const1e19", "U128_u64", Random);
    ADD(DivNarrowByLargeConst, "DivNarrowByLargeConst/U128");
    ADD(ModNarrowByLargeConst, "ModNarrowByLargeConst/U128");
    ADD_DIV(ScalarU32, "Scalar", "U128_u32", Random);
    ADD_DIV(ScalarU64, "Scalar", "U128_u64_lt63", Scalar64Low);
    ADD_DIV(ScalarU64, "Scalar", "U128_u64_ge63", Scalar64High);
    ADD_DIV(ScalarI64, "Scalar", "I128_i64", Random);

#define BIN(PROFILE) \
    ADD_DIV(DynamicU, "", "U128/" #PROFILE, PROFILE); \
    ADD_DIV(DynamicI, "", "I128/" #PROFILE, PROFILE); \
    ADDP(DivModU, "DivMod/U128/" #PROFILE, PROFILE); \
    ADDP(DivModI, "DivMod/I128/" #PROFILE, PROFILE)
    BIN(Pow2);
    BIN(Small32);
    BIN(Mid64);
    BIN(WideSweep);
    BIN(Large126);
    BIN(Band126_127);
    BIN(TopBit);
#undef BIN

#define BOTH(ID) \
    ADD(ID##U, #ID "/U128"); \
    ADD(ID##I, #ID "/I128")
    BOTH(ReduceSum);
    BOTH(ReduceDot);
    BOTH(ReduceThresholdCount);
    BOTH(ReduceMin);
    BOTH(ReduceMinUpdate);
    ADD(StdSortU, "StdSort256/U128");
    ADD(StdSortI, "StdSort256/I128");
    ADDP(FixedPointScaleDiv, "FixedPointScaleDiv/I128", FixedPoint);
    ADD(MultiplyShiftMix, "MultiplyShiftMix/U128");
    BOTH(Add);
    BOTH(Sub);
    BOTH(Mul);
    BOTH(BitAnd);
    BOTH(BitOr);
    BOTH(BitXor);
    BOTH(BitNot);
    BOTH(AddChain);
    ADDP(MulChainU, "MulChain/U128", Odd);
    ADDP(MulChainI, "MulChain/I128", Odd);
#undef BOTH
    ADD(MemAddAssign, "MemAddAssign/U128");
    ADD(MemSubAssign, "MemSubAssign/U128");
    ADD(MemAddAssignU64, "MemAddAssignU64/U128");
    ADD(MemSubAssignU64, "MemSubAssignU64/U128");
    ADD(MemMulAssignU64, "MemMulAssignU64/U128");
    ADD(SubScalar, "SubScalar/U128_u64");
    ADD(SubScalarRev, "SubScalarRev/u64_U128");
    ADD(BitAndScalar, "BitAndScalar/I128_i32");
    ADD(MulScalarU, "MulScalar/U128_u64");
    ADD(MulScalarI, "MulScalar/I128_i64");
    ADD(UnaryNegI, "UnaryNeg/I128");
    ADD(UnaryNegU, "UnaryNeg/U128");
    ADDP(PreIncMem, "PreIncMemNoCarry/U128", NoCarry);
    ADDP(PreIncMem, "PreIncMemCarry/U128", Carry);
    ADD(PostIncMem, "PostIncMem/U128");
    ADD(PreDecMem, "PreDecMem/U128");
    ADD(PostDecMem, "PostDecMem/U128");

    ADD(ShlConst1U, "ShlConst1/U128");
    ADD(ShlConstSigned1, "ShlConst1/I128");
    ADD(ShlConst37U, "ShlConst37/U128");
    ADD(ShlConstSigned37, "ShlConst37/I128");
    ADD(ShrConst37U, "ShrConst37/U128");
    ADD(ShrConst37I, "ShrConst37/I128");
    ADD(ShrConst64U, "ShrConst64/U128");
#define SHIFT(ID, NAME) \
    shifts<ID>(NAME, #ID); \
    add<ID, BuiltinGuarded>(NAME "/Extended", #ID, Profile::ExtendedShift, "BuiltinGuarded")
    SHIFT(ShlVarU32, "ShlVar/U128_u32");
    SHIFT(ShlVarInt, "ShlVar/U128_int");
    SHIFT(ShrVarU32, "ShrVar/U128_u32");
    SHIFT(ShrVarInt, "ShrVar/I128_int");
#undef SHIFT

    ADD(FromI32, "FromI32/I128");
    ADD(FromU64, "FromU64/U128");
    ADDP(ToBool, "ToBool/U128", MixedZero);
    ADD(FromDoubleSmall, "FromDoubleSmall/I128");
    ADD(FromDoubleWideI, "FromDoubleWide/I128");
    ADD(FromDoubleWideU, "FromDoubleWide/U128");
    ADD(FromFloatWide, "FromFloatWide/I128");
    ADD(ToDoubleSmall, "ToDoubleSmall/I128");
    ADD(ToDoubleWideI, "ToDoubleWide/I128");
    ADD(ToDoubleWideU, "ToDoubleWide/U128");
    ADD(ToFloatWide, "ToFloatWide/U128");
    floating_compare("CmpDouble/I128", Profile::FloatCommon, false);
    floating_compare("CmpDoubleRounding/I128", Profile::FloatRounding, true);
}
} // namespace baseline

int main(int argc, char ** argv)
{
    if (std::fegetround() != FE_TONEAREST)
    {
        std::fprintf(stderr, "Expected FE_TONEAREST\n");
        return 2;
    }
#ifndef GINT_CHECK_ONLY
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv))
        return 2;
#else
    (void)argc;
    (void)argv;
#endif
    baseline::register_cases();
    std::puts("ALL_CHECKS_PASSED");
    std::fflush(stdout);
#ifndef GINT_CHECK_ONLY
    const auto matched = benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return matched == 0 ? 2 : 0;
#endif
}
