#include <cstddef>

#include <gint/gint.h>

#if defined(_MSC_VER)
#    define GINT_CONSUMER_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#    define GINT_CONSUMER_NOINLINE __attribute__((noinline))
#else
#    define GINT_CONSUMER_NOINLINE
#endif

GINT_CONSUMER_NOINLINE const std::size_t * bits_address_other()
{
    return &gint::Int256::bits;
}

GINT_CONSUMER_NOINLINE const std::size_t * limbs_address_other()
{
    return &gint::Int256::limbs;
}

GINT_CONSUMER_NOINLINE gint::UInt128 pass_uint128_by_value(gint::UInt128 input, gint::Int128 delta)
{
    return input + gint::UInt128(delta);
}

GINT_CONSUMER_NOINLINE gint::Int128 pass_int128_by_value(gint::Int128 input, gint::UInt128 delta)
{
    return input + gint::Int128(delta);
}

#undef GINT_CONSUMER_NOINLINE
