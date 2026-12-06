#include <cstddef>

#include <gint/gint.h>

#if defined(_MSC_VER)
#    define GINT_CONSUMER_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#    define GINT_CONSUMER_NOINLINE __attribute__((noinline))
#else
#    define GINT_CONSUMER_NOINLINE
#endif

GINT_CONSUMER_NOINLINE const std::size_t * bits_address()
{
    return &gint::Int256::bits;
}

GINT_CONSUMER_NOINLINE const std::size_t * limbs_address()
{
    return &gint::Int256::limbs;
}

const std::size_t * bits_address_other();
const std::size_t * limbs_address_other();

gint::UInt128 pass_uint128_by_value(gint::UInt128 input, gint::Int128 delta);
gint::Int128 pass_int128_by_value(gint::Int128 input, gint::UInt128 delta);

int main()
{
    const gint::UInt128 high = static_cast<unsigned __int128>(1) << 100;
    const gint::Int128 negative = -gint::Int128(high);
    const bool abi_matches
        = pass_uint128_by_value(high, gint::Int128(-1)) == high - 1 && pass_int128_by_value(negative, gint::UInt128(1)) == negative + 1;
    return abi_matches && *bits_address() == 256 && *limbs_address() == 4 && bits_address() == bits_address_other()
            && limbs_address() == limbs_address_other()
        ? 0
        : 1;
}

#undef GINT_CONSUMER_NOINLINE
