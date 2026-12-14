#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <gint/gint.h>
#include <gtest/gtest.h>

TEST(WideIntegerHash, SupportsUnorderedSet)
{
    using U128 = gint::integer<128, unsigned>;
    U128 a = U128(1) << 100;
    U128 b = a + U128(7);

    std::unordered_set<U128> values;
    values.insert(a);
    values.insert(b);

    EXPECT_EQ(values.count(a), 1u);
    EXPECT_EQ(values.count(b), 1u);
    EXPECT_EQ(values.count(U128(3)), 0u);
}

TEST(WideIntegerHash, SupportsUnorderedMap)
{
    using S256 = gint::integer<256, signed>;
    S256 key = -(S256(1) << 200);
    key += S256(42);

    std::unordered_map<S256, int> values;
    values[key] = 17;

    EXPECT_EQ(values.find(key)->second, 17);
    EXPECT_EQ(values.count(S256(-42)), 0u);
}

namespace
{
template <typename Int>
void check_hash_limbs()
{
    const std::hash<Int> hash;
    const auto zero = hash(Int(0));
    for (size_t limb = 0; limb < Int::limbs; ++limb)
    {
        const Int bit = Int(1) << (64 * limb);
        // Allow individual collisions, but varying a limb must affect the hash.
        EXPECT_TRUE(hash(bit) != zero || hash(bit << 31) != zero || hash(bit << 63) != zero) << "bits=" << Int::bits << ", limb=" << limb;
    }
}
}

TEST(WideIntegerHash, EveryLimbContributes)
{
    check_hash_limbs<gint::UInt128>();
    check_hash_limbs<gint::integer<1024, signed>>();
}

TEST(WideIntegerHash, SparseLimbsAndPermutations)
{
    using Int = gint::integer<1024, unsigned>;
    const std::hash<Int> hash;
    std::unordered_set<size_t> values;
    for (size_t limb = 0; limb < Int::limbs; ++limb)
    {
        const Int word = Int(UINT64_MAX) << (limb * 64);
        values.insert(hash(word));
        values.insert(hash(word ^ (Int(1) << (((limb + 1) % Int::limbs) * 64))));
    }
    EXPECT_GT(values.size(), Int::limbs * 3 / 2);
}

TEST(WideIntegerHash, AlignedAndRepeatedWords)
{
    using U = gint::UInt256;
    const std::hash<U> hash;
    std::unordered_set<size_t> repeated, aligned;
    for (uint64_t i = 0; i < 1024; ++i)
    {
        const U pair = (U(i) << 64) | i;
        repeated.insert(hash((pair << 128) | pair));
        aligned.insert(hash(U(i) << 240) & 1023);
    }
    // Permit collisions and different hash functions while detecting collapsed bit ranges.
    EXPECT_GT(repeated.size(), 768u);
    EXPECT_GT(aligned.size(), 256u);
}

TEST(WideIntegerHash, HighWordStrideDistribution)
{
    // Distinct hashes can still land in very few buckets. Use a prime
    // bucket count independently of the standard library's growth policy.
    const std::hash<gint::UInt256> hash;
    std::unordered_set<size_t> buckets;
    for (uint64_t i = 0; i < 4096; ++i)
        buckets.insert(hash(gint::UInt256(i) << 200) % 5087);
    EXPECT_GT(buckets.size(), 2048u);

    // Folding a product by addition can send every key here to bucket 0:
    // 2^64 is 1 modulo 257, and (i << 16) ^ (i << 8) is a multiple of 257.
    buckets.clear();
    for (uint64_t i = 0; i < 200; ++i)
        buckets.insert(hash(gint::UInt256(i) << 208) % 257);
    EXPECT_GT(buckets.size(), 100u);
}

TEST(WideIntegerHash, EqualValuesHaveEqualHashes)
{
    using U256 = gint::integer<256, unsigned>;
    U256 lhs = (U256(1) << 180) + U256(123);
    U256 rhs = lhs;

    std::hash<U256> hasher;
    EXPECT_EQ(hasher(lhs), hasher(rhs));
}

static_assert(std::is_default_constructible<std::hash<gint::UInt128>>::value, "std::hash<UInt128> should be default constructible");
static_assert(
    noexcept(std::declval<std::hash<gint::UInt128> &>()(std::declval<const gint::UInt128 &>())), "std::hash<UInt128> should be noexcept");
