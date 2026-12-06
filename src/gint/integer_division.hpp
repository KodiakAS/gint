#pragma once

#include "integer_type.hpp"

// Division and remainder kernels.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

namespace detail
{
template <size_t Bits, typename Signed>
struct division_ops
{
    using Int = integer<Bits, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;
    using signed_limb_type = typename Int::signed_limb_type;
    using Unsigned = integer<Bits, unsigned>;
    using Promoted = typename Int::promoted_signed_type;
    using scalar_mod_dividend = typename Int::scalar_mod_dividend;
    using UnsignedOps = division_ops<Bits, unsigned>;
    static constexpr size_t limbs = Int::limbs;

    static Int divide(Int lhs, limb_type rhs)
    {
        GINT_DIVZERO_CHECK(rhs == 0);
        if (Int::template uses_unsigned_limb_divisor<limb_type>())
            return rhs == 0 ? Int() : div_by_positive_limb(lhs, rhs);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) / Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs / static_cast<signed_limb_type>(rhs);
        return lhs / Int(rhs);
    }

    static Int divide(Int lhs, signed_limb_type rhs)
    {
        GINT_DIVZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return Int();
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && rhs < 0)
            return lhs / Int(rhs);
        Int q;
        div_mod_small(lhs, rhs, q);
        return q;
    }

    template <typename T>
    static Int divide(Int lhs, T rhs)
    {
        if (Int::template uses_unsigned_limb_divisor<T>())
            return lhs / static_cast<limb_type>(rhs);
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<false>(static_cast<signed_limb_type>(lhs.storage_.limb(0)), rhs);
        if (Int::outside_uint64_operand_range(rhs))
            return Int(static_cast<T>(lhs.storage_.limb(0)) / rhs);
        GINT_DIVZERO_CHECK(rhs == 0);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) / Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs / static_cast<signed_limb_type>(rhs);
        return lhs / Int(rhs);
    }

    static Int remainder(scalar_mod_dividend lhs, limb_type rhs)
    {
        GINT_MODZERO_CHECK(rhs == 0);
        if (Int::template uses_unsigned_limb_divisor<limb_type>())
            return rhs == 0 ? lhs : rem_by_positive_limb(lhs, rhs);
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) % Promoted(rhs));
        if (Int::fits_signed_limb(rhs))
            return lhs % static_cast<signed_limb_type>(rhs);
        return lhs % Int(rhs);
    }

    static Int remainder(scalar_mod_dividend lhs, signed_limb_type rhs)
    {
        GINT_MODZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return lhs;
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && rhs < 0)
            return lhs % Int(rhs);
#if GINT_ARCH_X86_64
        if (limbs > 2)
        {
            const limb_type divisor = static_cast<limb_type>(rhs);
            return rem_by_positive_limb(lhs, rhs < 0 ? limb_type(0) - divisor : divisor);
        }
#endif
        Int q;
        signed_limb_type r = div_mod_small(lhs, rhs, q);
        return Int(r);
    }

    template <typename T>
    static Int remainder(scalar_mod_dividend lhs, T rhs)
    {
        if (Int::template uses_unsigned_limb_divisor<T>())
            return lhs % static_cast<limb_type>(rhs);
        if (limbs == 4 && std::is_same<Signed, unsigned>::value && detail::is_unsigned<T>::value && sizeof(T) <= sizeof(uint32_t))
        {
            GINT_MODZERO_CHECK(rhs == 0);
            return rhs == 0 ? lhs : rem_by_positive_limb(lhs, static_cast<uint32_t>(rhs));
        }
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<true>(static_cast<signed_limb_type>(lhs.storage_.limb(0)), rhs);
        if (Int::outside_uint64_operand_range(rhs))
            return Int(static_cast<T>(lhs.storage_.limb(0)) % rhs);
        GINT_MODZERO_CHECK(rhs == 0);
        if (GINT_UNLIKELY(rhs == 0))
            return lhs;
        if (Int::needs_unsigned_signed_promotion(rhs))
            return Int(Promoted(lhs) % Promoted(rhs));
        // For unsigned integers, mimic native casts: reinterpret negative divisors as their two's complement magnitude.
        if (std::is_same<Signed, unsigned>::value && detail::is_signed<T>::value && static_cast<__int128>(rhs) < 0)
            return lhs % Int(rhs);
        if (Int::fits_signed_limb(rhs))
            return lhs % static_cast<signed_limb_type>(rhs);
        return lhs % Int(rhs);
    }

    template <bool Remainder, typename T>
    static Int reverse_scalar(T lhs, const Int & rhs)
    {
        if (Int::template is_int64_with_int128<T>())
            return divmod_int64_int128<Remainder>(lhs, static_cast<signed_limb_type>(rhs.storage_.limb(0)));
        if (Int::outside_uint64_operand_range(lhs) && rhs.storage_.limb(0) != 0)
        {
            const T divisor = static_cast<T>(rhs.storage_.limb(0));
            return Int(Remainder ? lhs % divisor : lhs / divisor);
        }
        if (Int::needs_unsigned_signed_promotion(lhs))
            return Int(Remainder ? Promoted(lhs) % Promoted(rhs) : Promoted(lhs) / Promoted(rhs));
        return Remainder ? Int(lhs) % rhs : Int(lhs) / rhs;
    }

    // Keep the 256-bit unsigned dispatch and its bounded shift in the caller.
    // The single-limb and multi-limb kernels retain their own inline boundaries.
    static GINT_FORCE_INLINE Int div_unsigned_256(const Int & lhs, const Int & rhs)
    {
        const size_t n = Int::used_limbs(rhs);
        if (n <= 1)
        {
            GINT_DIVZERO_CHECK(n == 0);
            return n == 0 ? Int() : div_by_positive_limb(lhs, rhs.storage_.words[0]);
        }
        const limb_type top = rhs.storage_.words[n - 1];
        if ((top & (top - 1)) == 0)
        {
            limb_type lower = 0;
            for (size_t i = 0; i < n - 1; ++i)
                lower |= rhs.storage_.words[i];
            if (lower == 0)
                return Int::shift_right_value(lhs, static_cast<int>((n - 1) * 64) + __builtin_ctzll(top));
        }
        if (n == 2)
            return div_large_2(lhs, rhs);
        if (n == 3)
            return div_large_3(lhs, rhs);
        return div_large_4(lhs, rhs);
    }

    static Int modulo(const Int & lhs, const Int & rhs)
    {
        GINT_MODZERO_CHECK(rhs.is_zero());
        if (limbs == 1)
            return divmod(lhs, rhs).remainder;
        limb_type positive_limb_divisor;
        if (positive_single_limb_value(rhs, positive_limb_divisor))
            return rem_by_positive_limb(lhs, positive_limb_divisor);

        if (std::is_same<Signed, signed>::value)
        {
            const bool rhs_neg = rhs.storage_.words[limbs - 1] >> 63;
            // Keep the positive 512-bit fast path separate from GCC's signed magnitude path.
            if (GINT_DETAIL_AARCH64_GCC && limbs == 8 && ((lhs.storage_.words[limbs - 1] | rhs.storage_.words[limbs - 1]) >> 63) == 0)
                return rem_unsigned_magnitude_with_large_direct<true>(lhs, rhs);
            if ((GINT_DETAIL_AARCH64_GCC && (limbs == 4 || limbs == 8)) || rhs_neg || (lhs.storage_.words[limbs - 1] >> 63))
                return rem_signed_magnitude(lhs, rhs, rhs_neg);
        }

        return rem_unsigned_magnitude_with_large_direct<std::is_same<Signed, signed>::value>(lhs, rhs);
    }

    static bool positive_single_limb_value(const Int & v, limb_type & value) noexcept
    {
        value = v.storage_.words[0];
        if (std::is_same<Signed, signed>::value && limbs == 1 && (value >> 63))
            return false;
        if (value == 0)
            return false;
        if (limbs == 1)
            return true;
        if (limbs == 4)
            return v.storage_.limb(3) == 0 && v.storage_.limb(2) == 0 && v.storage_.limb(1) == 0;

        limb_type high_or = 0;
        for (size_t i = 1; i < limbs; ++i)
            high_or |= v.storage_.words[i];
        return high_or == 0;
    }

    static Unsigned magnitude(const Int & value, bool negative) noexcept
    {
        Unsigned result(value);
        if (negative)
            Unsigned::negate_in_place(result);
        return result;
    }

    static Int restore_sign(const Unsigned & value, bool negative) noexcept
    {
        Int result(value);
        if (negative)
            Int::negate_in_place(result);
        return result;
    }

    static bool is_power_of_two(const Int & v, int & bit_index) noexcept
    {
        bit_index = -1;
        bool found = false;
        for (size_t i = 0; i < limbs; ++i)
        {
            limb_type limb = v.storage_.words[i];
            if (limb)
            {
                if (limb & (limb - 1))
                    return false;
                if (found)
                    return false;
                bit_index = static_cast<int>(i * 64 + __builtin_ctzll(limb));
                found = true;
            }
        }
        return found;
    }

    // With an incoming remainder below div, each reciprocal estimate needs at most one correction.
    static GINT_FORCE_INLINE uint32_t divrem_reciprocal_half(uint32_t word, uint32_t div, uint64_t inv, uint64_t & rem) noexcept
    {
        const uint64_t numerator = (rem << 32) | word;
        uint64_t q = static_cast<uint64_t>((u128(numerator) * inv) >> 64);
        rem = numerator - q * div;
        if (rem >= div)
        {
            ++q;
            rem -= div;
        }
        return static_cast<uint32_t>(q);
    }

    static GINT_FORCE_INLINE u128 divrem_reciprocal(u128 numerator, limb_type div, u128 inv, u128 & rem) noexcept
    {
        u128 q = detail::mulhi_u128_no_middle_wrap(numerator, inv);
        rem = numerator - q * div;
        if (rem >= div)
        {
            ++q;
            rem -= div;
        }
        return q;
    }

    static GINT_FORCE_INLINE limb_type divrem_reciprocal_limb(limb_type word, limb_type div, u128 inv, u128 & rem) noexcept
    {
        return static_cast<limb_type>(divrem_reciprocal((rem << 64) | word, div, inv, rem));
    }

    // Store quotient limbs only for callers that request them.
#if GINT_ARCH_X86_64
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_divq(const Int & self, size_t n, limb_type div, Int * quotient) noexcept
    {
        limb_type rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = detail::divrem_u128_u64(self.storage_.words[i], div, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return rem;
    }
#else
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_half(const Int & self, size_t n, uint32_t div, Int * quotient) noexcept
    {
        const uint64_t inv = ~uint64_t(0) / static_cast<uint64_t>(div);
        uint64_t rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type cur = self.storage_.words[i];
            const uint32_t hi = divrem_reciprocal_half(static_cast<uint32_t>(cur >> 32), div, inv, rem);
            const uint32_t lo = divrem_reciprocal_half(static_cast<uint32_t>(cur), div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = (limb_type(hi) << 32) | lo;
        }
        return static_cast<limb_type>(rem);
    }
#endif

    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_limb(const Int & self, size_t n, limb_type div, u128 inv, Int * quotient) noexcept
    {
        u128 rem = 0;
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = divrem_reciprocal_limb(self.storage_.words[i], div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return static_cast<limb_type>(rem);
    }

    template <size_t L = limbs, limb_type FixedDivisor = 0>
    static typename std::enable_if<(L == 1), limb_type>::type div_mod_small(const Int & self, limb_type div, Int & quotient) noexcept
    {
        if (FixedDivisor != 0)
            div = FixedDivisor;
        // SFINAE provides a dedicated implementation for single-limb integers,
        // avoiding multi-limb code that would trigger -Warray-bounds warnings.
        quotient = Int();
        if (self.storage_.words[0] == 0)
            return 0;
        quotient.storage_.words[0] = static_cast<limb_type>(self.storage_.words[0] / div);
        return static_cast<limb_type>(self.storage_.words[0] % div);
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L == 1), limb_type>::type mod_small(const Int & self, limb_type div) noexcept
    {
        return static_cast<limb_type>(self.storage_.words[0] % div);
    }

    template <size_t L = limbs, limb_type FixedDivisor = 0>
    static typename std::enable_if<(L > 2), limb_type>::type div_mod_small(const Int & self, limb_type div, Int & quotient) noexcept
    {
        if (FixedDivisor != 0)
            div = FixedDivisor;
        // This overload is only instantiated for multi-limb integers, preventing
        // compilers from inspecting out-of-bounds accesses in single-limb cases.
        quotient = Int();
        const size_t n = Int::used_limbs(self);
        if (n == 0)
            return 0;
        // Callers handle zero divisors. Powers of two use a shift and mask.
        if ((div & (div - 1)) == 0)
        {
            const unsigned s = static_cast<unsigned>(__builtin_ctzll(div));
            if (s == 0)
            {
                quotient = self;
            }
            else
            {
                const limb_type mask = (limb_type(1) << s) - 1;
                limb_type carry = 0;
                for (size_t i = limbs; i-- > 0;)
                {
                    const limb_type cur = self.storage_.words[i];
                    quotient.storage_.words[i] = (cur >> s) | (carry << (64 - s));
                    carry = cur & mask;
                }
            }
            return static_cast<limb_type>(self.storage_.words[0] & (div - 1));
        }
#if GINT_ARCH_X86_64
        // Unknown single-limb divisors use hardware divq. Fixed divisors such
        // as 10^19 use a compile-time reciprocal, including at 1024 bits.
        if (FixedDivisor == 0)
            return scan_divq<true>(self, n, div, &quotient);
#else
        // Use a reciprocal estimate in base 2^32 for a 32-bit divisor.
        if (div <= 0xFFFFFFFFULL)
            return scan_reciprocal_half<true>(self, n, static_cast<uint32_t>(div), &quotient);
#endif
        // Use a reciprocal estimate with one correction for 64-bit divisors.
        const u128 inv = ~u128(0) / static_cast<u128>(FixedDivisor != 0 ? FixedDivisor : div);
        // Unroll for common 256-bit case (4 limbs) to reduce loop overhead
        if (limbs == 4)
        {
            switch (n)
            {
                case 1: {
                    u128 rem;
                    const u128 q = divrem_reciprocal(self.storage_.words[0], div, inv, rem);
                    quotient.storage_.words[0] = static_cast<limb_type>(q);
                    return static_cast<limb_type>(rem);
                }
                case 2: {
                    u128 rem;
                    const u128 q
                        = divrem_reciprocal((static_cast<u128>(self.storage_.words[1]) << 64) | self.storage_.words[0], div, inv, rem);
                    quotient.storage_.words[0] = static_cast<limb_type>(q);
                    quotient.storage_.words[1] = static_cast<limb_type>(q >> 64);
                    return static_cast<limb_type>(rem);
                }
                case 3: {
                    u128 rem = 0;
                    quotient.storage_.words[2] = divrem_reciprocal_limb(self.storage_.words[2], div, inv, rem);
                    quotient.storage_.words[1] = divrem_reciprocal_limb(self.storage_.words[1], div, inv, rem);
                    quotient.storage_.words[0] = divrem_reciprocal_limb(self.storage_.words[0], div, inv, rem);
                    return static_cast<limb_type>(rem);
                }
                case 4:
                default: {
                    u128 rem = 0;
                    quotient.storage_.words[3] = divrem_reciprocal_limb(self.storage_.words[3], div, inv, rem);
                    quotient.storage_.words[2] = divrem_reciprocal_limb(self.storage_.words[2], div, inv, rem);
                    quotient.storage_.words[1] = divrem_reciprocal_limb(self.storage_.words[1], div, inv, rem);
                    quotient.storage_.words[0] = divrem_reciprocal_limb(self.storage_.words[0], div, inv, rem);
                    return static_cast<limb_type>(rem);
                }
            }
        }
        return scan_reciprocal_limb<true>(self, n, div, inv, &quotient);
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        return div_mod_small<limbs, Divisor>(self, Divisor, quotient);
    }

    template <size_t L = limbs, typename Divisor>
    static typename std::enable_if<(L > 1), limb_type>::type mod_small(const Int & self, Divisor div) noexcept
    {
        const size_t n = Int::used_limbs(self);
        if (n == 0)
            return 0;

        if ((div & (div - 1)) == 0)
            return static_cast<limb_type>(self.storage_.words[0] & (div - 1));

#if GINT_ARCH_X86_64
        return scan_divq<false>(self, n, div, nullptr);
#else
        if (sizeof(Divisor) <= 4 || div <= 0xFFFFFFFFULL)
            return scan_reciprocal_half<false>(self, n, static_cast<uint32_t>(div), nullptr);

        const u128 inv = ~u128(0) / static_cast<u128>(div);
        return scan_reciprocal_limb<false>(self, n, div, inv, nullptr);
#endif
    }

    static signed_limb_type div_mod_small(const Int & self, signed_limb_type div, Int & quotient) noexcept
    {
        Int tmp = self;
        bool lhs_neg = false;
        if (std::is_same<Signed, signed>::value && (tmp.storage_.words[limbs - 1] >> 63))
        {
            Int::negate_in_place(tmp);
            lhs_neg = true;
        }
        bool div_neg = div < 0;
        limb_type abs_div = static_cast<limb_type>(div);
        if (div_neg)
            abs_div = limb_type(0) - abs_div;
        signed_limb_type rem = static_cast<signed_limb_type>(div_mod_small(tmp, abs_div, quotient));
        if (lhs_neg)
            rem = -rem;
        if (lhs_neg != div_neg)
            Int::negate_in_place(quotient);
        return rem;
    }

    // The operands already hold their magnitudes. A signed minimum has
    // the same bit pattern as its magnitude in the unsigned domain.
    static GINT_HIDDEN_VISIBILITY Int div_unsigned_path(const Int & lhs_value, const Int & rhs_value, bool negative)
    {
        const Unsigned lhs_mag(lhs_value);
        const Unsigned divisor_mag(rhs_value);
        Unsigned quotient_mag;
        size_t divisor_limbs = Unsigned::used_limbs(divisor_mag);
        GINT_DIVZERO_CHECK(divisor_limbs == 0);
        if (divisor_limbs == 1)
        {
            UnsignedOps::div_mod_small(lhs_mag, divisor_mag.storage_.words[0], quotient_mag);
        }
        else
        {
            int pow_bit;
            if (UnsignedOps::is_power_of_two(divisor_mag, pow_bit))
            {
                quotient_mag = lhs_mag >> pow_bit;
            }
            else if (divisor_limbs == 2)
            {
                quotient_mag = UnsignedOps::div_large_2(lhs_mag, divisor_mag);
            }
            else if (divisor_limbs == 3)
            {
                quotient_mag = UnsignedOps::div_large_3(lhs_mag, divisor_mag);
            }
            else
            {
                quotient_mag = UnsignedOps::div_large(lhs_mag, divisor_mag, divisor_limbs);
            }
        }

        return restore_sign(quotient_mag, negative);
    } // LCOV_EXCL_LINE

    template <bool WantRemainder>
    static Int divmod_int64_int128(__int128 lhs, __int128 rhs)
    {
        const signed_limb_type a = static_cast<signed_limb_type>(lhs);
        const signed_limb_type b = static_cast<signed_limb_type>(rhs);
        // For a zero divisor or -1, the low word of lhs determines the fixed-width result.
        // Handling both here keeps the native 128-bit operations below defined at INT128_MIN.
        if ((lhs == a && rhs == b) || rhs == 0 || rhs == -1)
            return WantRemainder ? Int(a) % b : Int(a) / b;
        return WantRemainder ? Int(lhs % rhs) : Int(lhs / rhs);
    }

    static bool positive_power_of_two_value(const Int & v, int & bit_index) noexcept
    {
        if (std::is_same<Signed, signed>::value && (v.storage_.words[limbs - 1] >> 63))
            return false;
        return is_power_of_two(v, bit_index);
    }

    template <size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L >= 16), bool>::type
    positive_power_of_two_fastpath_divisor(const Int & v, int & bit_index) noexcept
    {
        return v.storage_.words[0] == 0 && positive_power_of_two_value(v, bit_index);
    }

    template <size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L < 16), bool>::type
    positive_power_of_two_fastpath_divisor(const Int &, int &) noexcept
    {
        return false;
    }

    static GINT_FORCE_INLINE Int div_by_positive_power_of_two(Int lhs, int pow_bit) noexcept
    {
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            const limb_type min_magnitude = static_cast<limb_type>(1ULL << 63);
            if (GINT_UNLIKELY(lhs.storage_.words[limbs - 1] == min_magnitude && Int::is_min_value(lhs)))
                return div_unsigned_path(lhs, Int(1) << pow_bit, true);
            Int::negate_in_place(lhs);
            Int result = lhs >> pow_bit;
            Int::negate_in_place(result);
            return result;
        }
        return lhs >> pow_bit;
    }

    static Int div_by_positive_limb(Int lhs, limb_type divisor) noexcept
    {
        Int result;
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            Int::negate_in_place(lhs);
            div_mod_small(lhs, divisor, result);
            Int::negate_in_place(result);
            return result;
        }

        div_mod_small(lhs, divisor, result);
        return result;
    }

    template <typename Divisor>
    static Int rem_by_positive_limb(const Int & lhs, Divisor divisor) noexcept
    {
        if (std::is_same<Signed, signed>::value && (lhs.storage_.words[limbs - 1] >> 63))
        {
            return -Int(UnsignedOps::mod_small(magnitude(lhs, true), divisor));
        }

        return Int(mod_small(lhs, divisor));
    }

    static GINT_FORCE_INLINE Int rem_signed_magnitude(const Int & lhs, const Int & rhs, bool rhs_neg) noexcept
    {
        const bool lhs_neg = lhs.storage_.words[limbs - 1] >> 63;
        const Unsigned lhs_mag = magnitude(lhs, lhs_neg);
        const Unsigned rhs_mag = magnitude(rhs, rhs_neg);

        // x86-64 GCC favors quotient reconstruction for 1024-bit signed magnitudes.
        const Unsigned rem_mag = GINT_DETAIL_X86_64_GCC && limbs == 16
            ? UnsignedOps::rem_unsigned_magnitude(lhs_mag, rhs_mag)
            : UnsignedOps::template rem_unsigned_magnitude_with_large_direct<true>(lhs_mag, rhs_mag);
        return restore_sign(rem_mag, lhs_neg);
    }

    static Int rem_unsigned_magnitude(const Int & lhs, const Int & divisor) noexcept
    {
        Int result(typename Int::uninitialized_tag{});
        size_t divisor_limbs = Int::used_limbs(divisor);

        if (divisor_limbs == 1)
        {
            for (size_t i = 1; i < limbs; ++i)
                result.storage_.words[i] = 0;
            result.storage_.words[0] = mod_small(lhs, divisor.storage_.words[0]);
            return result;
        }

        int pow_bit;
        if (is_power_of_two(divisor, pow_bit))
        {
            result = lhs & (divisor - Int(1));
            return result;
        }

        if (limbs == 4 && divisor_limbs == 4)
            return rem_large_4(lhs, divisor);

        Int quotient;
        if (divisor_limbs == 2)
            quotient = div_large_2(lhs, divisor);
        else if (divisor_limbs == 3)
            quotient = div_large_3(lhs, divisor);
        else
            quotient = div_large(lhs, divisor, divisor_limbs);

        result = lhs;
        quotient *= divisor;
        result -= quotient;
        return result;
    }

    // Keep separate instantiations for signed magnitudes and regular unsigned modulo.
    // Sharing one instantiation regresses GCC code generation at 1024 bits.
    template <bool SignedOperands>
    static Int rem_unsigned_magnitude_with_large_direct(const Int & lhs, const Int & divisor) noexcept
    {
        constexpr size_t next_high = limbs >= 2 ? limbs - 2 : 0;
        if ((limbs >= 8 || (GINT_DETAIL_AARCH64_GCC && limbs == 4))
            && GINT_UNLIKELY((divisor.storage_.words[limbs - 1] | divisor.storage_.words[next_high]) != 0))
        {
            const size_t divisor_limbs = Int::used_limbs(divisor);
            int pow_bit;
            if (is_power_of_two(divisor, pow_bit))
                return lhs & (divisor - Int(1));
            return rem_large(lhs, divisor, divisor_limbs);
        }
        return rem_unsigned_magnitude(lhs, divisor);
    }

    // Left-shift an array of limbs by 'shift' bits (0..63) into dst, returning the carry-out limb.
    // The source and destination may alias; the operation proceeds from low to high.
    template <bool CopyUnshifted = true>
    static GINT_FORCE_INLINE limb_type lshift_limbs_to(const limb_type * src, size_t n, limb_type * dst, int shift) noexcept
    {
        if (CopyUnshifted && !shift)
        {
            for (size_t i = 0; i < n; ++i)
                dst[i] = src[i];
            return 0;
        }

        limb_type carry = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const limb_type cur = src[i];
            dst[i] = (cur << shift) | carry;
            carry = shift ? static_cast<limb_type>(cur >> (64 - shift)) : 0;
        }
        return carry;
    }

    static GINT_FORCE_INLINE limb_type left_shifted_limb_at(const limb_type * src, size_t i, int shift) noexcept
    {
        limb_type cur = src[i];
        if (shift == 0)
            return cur;
        limb_type prev = i == 0 ? 0 : src[i - 1];
        return static_cast<limb_type>((cur << shift) | (prev >> (64 - shift)));
    }

    static bool mul_by_limb_greater_than(const Int & lhs, const Int & divisor, size_t div_limbs, limb_type q) noexcept
    {
        if (q == 0)
            return false;

        std::array<limb_type, limbs + 1> product;
        unsigned __int128 carry = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 p = static_cast<unsigned __int128>(divisor.storage_.words[i]) * q + carry;
            product[i] = static_cast<limb_type>(p);
            carry = p >> 64;
        }
        if (carry != 0)
            return true;

        for (size_t i = div_limbs; i-- > 0;)
        {
            if (product[i] != lhs.storage_.words[i])
                return product[i] > lhs.storage_.words[i];
        }
        return false;
    }

    // Estimate a one-limb quotient for operands with the same used length of at least two limbs.
    static GINT_FORCE_INLINE limb_type estimate_single_limb_quotient(const Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const int shift = __builtin_clzll(divisor.storage_.words[div_limbs - 1]);
        const limb_type vtop = left_shifted_limb_at(divisor.storage_.words, div_limbs - 1, shift);
        const limb_type vnext = left_shifted_limb_at(divisor.storage_.words, div_limbs - 2, shift);
        const limb_type utop = shift ? static_cast<limb_type>(lhs.storage_.words[div_limbs - 1] >> (64 - shift)) : 0;
        const limb_type unext = left_shifted_limb_at(lhs.storage_.words, div_limbs - 1, shift);
        const limb_type uthird = left_shifted_limb_at(lhs.storage_.words, div_limbs - 2, shift);

        u128 numerator = (static_cast<u128>(utop) << 64) | unext;
        u128 qhat = numerator / vtop;
        u128 rhat = numerator - qhat * vtop;
        while (qhat == (static_cast<u128>(1) << 64) || qhat * vnext > ((rhat << 64) | uthird))
        {
            --qhat;
            rhat += vtop;
            if (rhat >= (static_cast<u128>(1) << 64))
                break;
        }

        return static_cast<limb_type>(qhat);
    }

    static Int div_large_single_limb_quotient(const Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        Int quotient;
        if (div_limbs < 2)
            return quotient;

        limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        while (mul_by_limb_greater_than(lhs, divisor, div_limbs, q))
            --q;
        quotient.storage_.words[0] = q;
        return quotient;
    }

    enum class div_large_mode
    {
        quotient_only,
        remainder_only,
        quotient_and_remainder,
    };

    template <div_large_mode Mode>
    static GINT_FORCE_INLINE Int
    div_large_core(const Int & lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int * remainder) noexcept
    {
        Int result;
        if (GINT_UNLIKELY(v_limbs == 0) || u_limbs < v_limbs)
        {
            if (Mode == div_large_mode::quotient_and_remainder)
                *remainder = lhs;
            return Mode == div_large_mode::remainder_only ? lhs : result;
        }

        std::array<limb_type, limbs + 1> u;
        std::array<limb_type, limbs + 1> v;

        int shift = __builtin_clzll(divisor.storage_.words[v_limbs - 1]);
        limb_type carry = lshift_limbs_to(lhs.storage_.words, u_limbs, u.data(), shift);
        u[u_limbs] = carry;

        carry = lshift_limbs_to(divisor.storage_.words, v_limbs, v.data(), shift);

        for (int j = static_cast<int>(u_limbs - v_limbs); j >= 0; --j)
        {
            unsigned __int128 numerator = (static_cast<unsigned __int128>(u[j + v_limbs]) << 64) | u[j + v_limbs - 1];
            // Single 128/64 division: compute quotient, derive remainder by multiply-back
            unsigned __int128 qhat = numerator / v[v_limbs - 1];
            unsigned __int128 rhat = numerator - qhat * v[v_limbs - 1];

            if (v_limbs > 1)
            {
                while (qhat == (static_cast<unsigned __int128>(1) << 64) || qhat * v[v_limbs - 2] > ((rhat << 64) | u[j + v_limbs - 2]))
                {
                    --qhat;
                    rhat += v[v_limbs - 1];
                    if (rhat >= (static_cast<unsigned __int128>(1) << 64))
                        break;
                }
            }

            unsigned __int128 borrow = 0;
            for (size_t i = 0; i < v_limbs; ++i)
            {
                unsigned __int128 p = qhat * v[i] + borrow;
                if (u[j + i] < static_cast<limb_type>(p))
                {
                    u[j + i] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + i]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + i] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + i]) - p);
                    borrow = p >> 64;
                }
            }
            if (static_cast<unsigned __int128>(u[j + v_limbs]) < borrow)
            {
                unsigned __int128 carry2 = 0;
                for (size_t i = 0; i < v_limbs; ++i)
                {
                    unsigned __int128 t2 = static_cast<unsigned __int128>(u[j + i]) + v[i] + carry2;
                    u[j + i] = static_cast<limb_type>(t2);
                    carry2 = t2 >> 64;
                }
                u[j + v_limbs] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + v_limbs]) + carry2);
                --qhat;
            }
            else
            {
                u[j + v_limbs] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + v_limbs]) - borrow);
            }
            if (Mode != div_large_mode::remainder_only)
                result.storage_.words[j] = static_cast<limb_type>(qhat);
        }

        if (Mode != div_large_mode::quotient_only)
        {
            Int & output = Mode == div_large_mode::remainder_only ? result : *remainder;
            if (shift == 0)
            {
                for (size_t i = 0; i < v_limbs; ++i)
                    output.storage_.words[i] = u[i];
            }
            else
            {
                const int inv_shift = 64 - shift;
                for (size_t i = 0; i < v_limbs; ++i)
                {
                    const limb_type next = (i + 1 < v_limbs) ? u[i + 1] : 0;
                    output.storage_.words[i] = (u[i] >> shift) | (next << inv_shift);
                }
            }
            if (Mode == div_large_mode::quotient_and_remainder)
            {
                for (size_t i = v_limbs; i < limbs; ++i)
                    output.storage_.words[i] = 0;
            }
        }
        return result;
    }

    template <bool WantRemainder>
    static GINT_NOINLINE Int div_or_rem_large_core(Int lhs, const Int & divisor, size_t v_limbs, size_t u_limbs) noexcept
    {
        constexpr div_large_mode mode = WantRemainder ? div_large_mode::remainder_only : div_large_mode::quotient_only;
        return div_large_core<mode>(lhs, divisor, v_limbs, u_limbs, nullptr);
    }

    static GINT_NOINLINE Int divmod_large_core(Int lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int & remainder) noexcept
    {
        return div_large_core<div_large_mode::quotient_and_remainder>(lhs, divisor, v_limbs, u_limbs, &remainder);
    }

    static Int div_large(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const size_t dividend_limbs = Int::used_limbs(lhs);
#if !GINT_DETAIL_X86_64_CLANG
        if (dividend_limbs == div_limbs && div_limbs >= 2)
            return div_large_single_limb_quotient(lhs, divisor, div_limbs);
#endif
        return div_or_rem_large_core<false>(lhs, divisor, div_limbs, dividend_limbs);
    }

    static GINT_FORCE_INLINE bool rem_sub_mul_limb(Int & lhs, const Int & divisor, size_t div_limbs, limb_type q) noexcept
    {
        unsigned __int128 carry = 0;
        limb_type borrow = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 p = static_cast<unsigned __int128>(divisor.storage_.words[i]) * q + carry;
            carry = p >> 64;

            unsigned __int128 subtrahend = static_cast<unsigned __int128>(static_cast<limb_type>(p)) + borrow;
            limb_type next_borrow = static_cast<unsigned __int128>(lhs.storage_.words[i]) < subtrahend;
            lhs.storage_.words[i] = static_cast<limb_type>(static_cast<unsigned __int128>(lhs.storage_.words[i]) - subtrahend);
            borrow = next_borrow;
        }
        return carry != 0 || borrow != 0;
    }

    static bool rem_sub_mul_limb_full_width(Int & lhs, const Int & divisor, limb_type q) noexcept
    {
        return rem_sub_mul_limb(lhs, divisor, limbs, q);
    }

    static GINT_FORCE_INLINE void rem_add_divisor(Int & lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        unsigned __int128 carry = 0;
        for (size_t i = 0; i < div_limbs; ++i)
        {
            unsigned __int128 sum = static_cast<unsigned __int128>(lhs.storage_.words[i]) + divisor.storage_.words[i] + carry;
            lhs.storage_.words[i] = static_cast<limb_type>(sum);
            carry = sum >> 64;
        }
    }

    static void rem_add_divisor_full_width(Int & lhs, const Int & divisor) noexcept { rem_add_divisor(lhs, divisor, limbs); }

    static Int rem_large_single_limb_quotient(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        if (div_limbs < 2)
            return lhs;

        const limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        if (div_limbs == limbs)
        {
            if (rem_sub_mul_limb_full_width(lhs, divisor, q))
                rem_add_divisor_full_width(lhs, divisor);
        }
        else if (rem_sub_mul_limb(lhs, divisor, div_limbs, q))
        {
            rem_add_divisor(lhs, divisor, div_limbs);
        }
        return lhs;
    }

#if GINT_DETAIL_X86_64_GCC
    // Keep wide remainder code out of callers to preserve inlining elsewhere.
    GINT_NOINLINE
#endif
    static Int rem_large(Int lhs, const Int & divisor, size_t div_limbs) noexcept
    {
        const size_t dividend_limbs = Int::used_limbs(lhs);
        if (dividend_limbs == div_limbs && div_limbs >= 2)
            return rem_large_single_limb_quotient(lhs, divisor, div_limbs);
        return div_or_rem_large_core<true>(lhs, divisor, div_limbs, dividend_limbs);
    }

    static GINT_FORCE_INLINE u128 sub_product(limb_type & word, u128 product) noexcept
    {
        const limb_type low = static_cast<limb_type>(product);
        word = static_cast<limb_type>(u128(word) - product);
        return (product >> 64) + (word > ~low);
    }

    // Full-width 256-bit divisors produce one quotient limb.
    template <bool WantRemainder>
    static GINT_FORCE_INLINE limb_type div_large_4_core(const Int & lhs, const Int & divisor, Int * remainder) noexcept
    {
        if (lhs.storage_.words[3] == 0)
        {
            if (WantRemainder)
                *remainder = lhs;
            return 0;
        }

        const int shift = __builtin_clzll(divisor.storage_.words[3]);
        limb_type u0;
        limb_type u1;
        limb_type u2;
        limb_type u3;
        limb_type u4;
        limb_type v0;
        limb_type v1;
        limb_type v2;
        limb_type v3;

        if (shift == 0)
        {
            u0 = lhs.storage_.words[0];
            u1 = lhs.storage_.words[1];
            u2 = lhs.storage_.words[2];
            u3 = lhs.storage_.words[3];
            u4 = 0;
            v0 = divisor.storage_.words[0];
            v1 = divisor.storage_.words[1];
            v2 = divisor.storage_.words[2];
            v3 = divisor.storage_.words[3];
        }
        else
        {
            const int inv_shift = 64 - shift;
            u0 = lhs.storage_.words[0] << shift;
            u1 = (lhs.storage_.words[1] << shift) | (lhs.storage_.words[0] >> inv_shift);
            u2 = (lhs.storage_.words[2] << shift) | (lhs.storage_.words[1] >> inv_shift);
            u3 = (lhs.storage_.words[3] << shift) | (lhs.storage_.words[2] >> inv_shift);
            u4 = lhs.storage_.words[3] >> inv_shift;
            v0 = divisor.storage_.words[0] << shift;
            v1 = (divisor.storage_.words[1] << shift) | (divisor.storage_.words[0] >> inv_shift);
            v2 = (divisor.storage_.words[2] << shift) | (divisor.storage_.words[1] >> inv_shift);
            v3 = (divisor.storage_.words[3] << shift) | (divisor.storage_.words[2] >> inv_shift);
        }

        const u128 numerator = (static_cast<u128>(u4) << 64) | u3;
        u128 qhat;
        u128 rhat;
        // One or zero normalization bits bound the estimate to three.
        if (shift <= 1)
        {
            qhat = 0;
            rhat = numerator;
            const u128 twice = u128(v3) << 1;
            if (rhat >= twice)
            {
                qhat = 2;
                rhat -= twice;
            }
            if (rhat >= v3)
            {
                ++qhat;
                rhat -= v3;
            }
        }
        else
        {
            qhat = numerator / v3;
            rhat = numerator - qhat * v3;
        }

        while (qhat == (static_cast<u128>(1) << 64) || qhat * v2 > ((rhat << 64) | u2))
        {
            --qhat;
            rhat += v3;
            if (rhat >= (static_cast<u128>(1) << 64))
                break;
        }

        u128 borrow = sub_product(u0, qhat * v0);
        borrow = sub_product(u1, qhat * v1 + borrow);
        borrow = sub_product(u2, qhat * v2 + borrow);
        borrow = sub_product(u3, qhat * v3 + borrow);

        const bool add_back = u128(u4) < borrow;
        if (add_back)
            --qhat;
        if (WantRemainder)
        {
            if (add_back)
            {
                u128 sum = u128(u0) + v0;
                u0 = static_cast<limb_type>(sum);
                sum = u128(u1) + v1 + (sum >> 64);
                u1 = static_cast<limb_type>(sum);
                sum = u128(u2) + v2 + (sum >> 64);
                u2 = static_cast<limb_type>(sum);
                sum = u128(u3) + v3 + (sum >> 64);
                u3 = static_cast<limb_type>(sum);
            }
            // The corrected normalized remainder is strictly below divisor << shift < 2^256,
            // so the fifth limb is zero and only u0..u3 contribute after unshifting.
            if (shift == 0)
            {
                remainder->storage_.words[0] = u0;
                remainder->storage_.words[1] = u1;
                remainder->storage_.words[2] = u2;
                remainder->storage_.words[3] = u3;
            }
            else
            {
                const int inv_shift = 64 - shift;
                remainder->storage_.words[0] = (u0 >> shift) | (u1 << inv_shift);
                remainder->storage_.words[1] = (u1 >> shift) | (u2 << inv_shift);
                remainder->storage_.words[2] = (u2 >> shift) | (u3 << inv_shift);
                remainder->storage_.words[3] = u3 >> shift;
            }
        }
        return static_cast<limb_type>(qhat);
    }

    template <size_t L = limbs, bool WantRemainder = false>
    static GINT_NOINLINE typename std::enable_if<(L == 4), Int>::type
    div_large_4(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        return Int(div_large_4_core<WantRemainder>(lhs, divisor, remainder));
    }

    static GINT_NOINLINE Int rem_large_4_impl(Int lhs, const Int & divisor) noexcept
    {
        Int result(typename Int::uninitialized_tag{});
        div_large_4_core<true>(lhs, divisor, &result);
        return result;
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L == 4), Int>::type rem_large_4(Int lhs, const Int & divisor) noexcept
    {
        return rem_large_4_impl(lhs, divisor);
    }

    // Stub for non-256-bit instantiations to keep dependent calls well-formed.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L != 4), Int>::type div_large_4(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return div_large(lhs, divisor, 4);
    }

    template <size_t L = limbs>
    static typename std::enable_if<(L != 4), Int>::type rem_large_4(const Int & lhs, const Int &) noexcept
    {
        return lhs;
    }

    template <size_t N>
    static GINT_FORCE_INLINE void store_remainder(Int & remainder, const limb_type * normalized, int shift) noexcept
    {
        remainder = Int();
        for (size_t i = 0; i < N; ++i)
        {
            const limb_type high = i + 1 < N ? normalized[i + 1] : 0;
            remainder.storage_.words[i] = shift ? (normalized[i] >> shift) | (high << (64 - shift)) : normalized[i];
        }
    }

    template <bool HalfBase>
    static GINT_FORCE_INLINE limb_type
    div_step_2(limb_type & uj0, limb_type & uj1, limb_type & uj2, limb_type v0, limb_type v1, u128 inv128) noexcept
    {
        u128 numerator = (static_cast<u128>(uj2) << 64) | uj1;
        // 1) Initial estimate via reciprocal multiply
        u128 qhat = HalfBase ? (numerator >> 63) : detail::mulhi_u128_no_middle_wrap(numerator, inv128);
        u128 qhat_v1 = HalfBase ? (qhat << 63) : qhat * v1;
        // The reciprocal estimate cannot overshoot; correct only the
        // possible one-step underestimate.
        if ((numerator - qhat_v1) >= v1)
        {
            ++qhat;
            qhat_v1 += v1;
        }
        // Second test (Knuth): at most one adjust in practice for two-limb divisor
        u128 rhat = numerator - qhat_v1;
        if (qhat == (static_cast<u128>(1) << 64) || qhat * v0 > ((rhat << 64) | uj0))
        {
            --qhat;
            rhat += v1;
        }
        // Reuse high-limb product
        qhat_v1 = numerator - rhat;

        unsigned __int128 borrow = 0;
        {
            unsigned __int128 p = qhat * v0 + borrow;
            if (uj0 < static_cast<limb_type>(p))
            {
                uj0 = static_cast<limb_type>(static_cast<unsigned __int128>(uj0) - p);
                borrow = (p >> 64) + 1;
            }
            else
            {
                uj0 = static_cast<limb_type>(static_cast<unsigned __int128>(uj0) - p);
                borrow = p >> 64;
            }
        }
        {
            unsigned __int128 p = static_cast<unsigned __int128>(qhat_v1) + borrow;
            if (uj1 < static_cast<limb_type>(p))
            {
                uj1 = static_cast<limb_type>(static_cast<unsigned __int128>(uj1) - p);
                borrow = (p >> 64) + 1;
            }
            else
            {
                uj1 = static_cast<limb_type>(static_cast<unsigned __int128>(uj1) - p);
                borrow = p >> 64;
            }
        }
        if (static_cast<unsigned __int128>(uj2) < borrow)
        {
            unsigned __int128 carry2 = 0;
            unsigned __int128 t0 = static_cast<unsigned __int128>(uj0) + v0 + carry2;
            uj0 = static_cast<limb_type>(t0);
            carry2 = t0 >> 64;
            unsigned __int128 t1 = static_cast<unsigned __int128>(uj1) + v1 + carry2;
            uj1 = static_cast<limb_type>(t1);
            carry2 = t1 >> 64;
            uj2 = static_cast<limb_type>(static_cast<unsigned __int128>(uj2) + carry2);
            --qhat;
        }
        else
        {
            uj2 = static_cast<limb_type>(static_cast<unsigned __int128>(uj2) - borrow);
        }
        return static_cast<limb_type>(qhat);
    }

    template <bool HalfBase>
    static GINT_FORCE_INLINE void
    div_steps_2(Int & quotient, std::array<limb_type, limbs + 1> & u, size_t n, limb_type v0, limb_type v1, u128 inv128) noexcept
    {
        if (limbs >= 4 && n == 4)
        {
            quotient.storage_.words[2] = div_step_2<HalfBase>(u[2], u[3], u[4], v0, v1, inv128);
            quotient.storage_.words[1] = div_step_2<HalfBase>(u[1], u[2], u[3], v0, v1, inv128);
            quotient.storage_.words[0] = div_step_2<HalfBase>(u[0], u[1], u[2], v0, v1, inv128);
        }
        else
        {
            for (int j = static_cast<int>(n - 2); j >= 0; --j)
                quotient.storage_.words[j] = div_step_2<HalfBase>(u[j], u[j + 1], u[j + 2], v0, v1, inv128);
        }
    }

    // Optimized specialization: two-limb divisor (divisor_limbs == 2)
    template <size_t L = limbs, bool WantRemainder = false>
    static GINT_CLANG_NOINLINE typename std::enable_if<(L >= 2), Int>::type
    div_large_2(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        Int quotient;
        const size_t n = Int::used_limbs(lhs);
        if (n < 2)
        {
            if (WantRemainder)
                *remainder = lhs;
            return quotient;
        }

        std::array<limb_type, limbs + 1> u = {{}};

        // Normalize divisor so that the top limb has its MSB set.
        const limb_type d0 = divisor.storage_.words[0];
        const limb_type d1 = divisor.storage_.words[1];
        int shift = __builtin_clzll(d1);

        u[n] = lshift_limbs_to(lhs.storage_.words, n, u.data(), shift);

        limb_type v0 = (d0 << shift);
        limb_type v1 = (d1 << shift) | (shift ? static_cast<limb_type>(d0 >> (64 - shift)) : 0);
        // A normalized high limb equal to half the limb base needs no reciprocal.
        if (v1 == (limb_type(1) << 63))
            div_steps_2<true>(quotient, u, n, v0, v1, 0);
        else
            div_steps_2<false>(quotient, u, n, v0, v1, ~u128(0) / v1);
        if (WantRemainder)
            store_remainder<2>(*remainder, u.data(), shift);
        return quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a two-limb divisor. Normal operator dispatch never reaches this overload.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L < 2), Int>::type div_large_2(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    // Optimized specialization: three-limb divisor (divisor_limbs == 3)
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L >= 3), Int>::type div_large_3(Int lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        Int quotient;
        const size_t n = Int::used_limbs(lhs);
        if (n < 3)
        {
            if (WantRemainder)
                *remainder = lhs;
            return quotient;
        }

        std::array<limb_type, limbs + 1> u = {{}};
        std::array<limb_type, 3> v = {{}};

        // Normalize divisor: ensure MSB of v[2] is set
        int shift = __builtin_clzll(divisor.storage_.words[2]);
        // GCC and Clang on x86 generate a shorter correction path when
        // normalization keeps the shift test in the dividend loop.
        u[n] = lshift_limbs_to<!GINT_ARCH_X86_64>(lhs.storage_.words, n, u.data(), shift);
        lshift_limbs_to(divisor.storage_.words, 3, v.data(), shift);

        for (int j = static_cast<int>(n - 3); j >= 0; --j)
        {
            unsigned __int128 numerator = (static_cast<unsigned __int128>(u[j + 3]) << 64) | u[j + 2];
            u128 qhat;
            u128 rhat;
#if GINT_ARCH_X86_64
            limb_type high = u[j + 3];
            if (high < v[2])
            {
                qhat = detail::divrem_u128_u64(u[j + 2], v[2], high);
                rhat = high;
            }
            else
#endif
            {
                qhat = numerator / v[2];
                rhat = numerator - qhat * v[2];
            }

            while (qhat == (static_cast<unsigned __int128>(1) << 64) || qhat * v[1] > ((rhat << 64) | u[j + 1]))
            {
                --qhat;
                rhat += v[2];
                if (rhat >= (static_cast<unsigned __int128>(1) << 64))
                    break;
            }

            // Reuse high-limb product: qhat*v[2] = numerator - rhat
            const unsigned __int128 qhat_v2 = numerator - rhat;

            unsigned __int128 borrow = 0;
            {
                unsigned __int128 p = qhat * v[0] + borrow;
                if (u[j + 0] < static_cast<limb_type>(p))
                {
                    u[j + 0] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 0]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 0] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 0]) - p);
                    borrow = p >> 64;
                }
            }
            {
                unsigned __int128 p = qhat * v[1] + borrow;
                if (u[j + 1] < static_cast<limb_type>(p))
                {
                    u[j + 1] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 1]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 1] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 1]) - p);
                    borrow = p >> 64;
                }
            }
            {
                unsigned __int128 p = qhat_v2 + borrow;
                if (u[j + 2] < static_cast<limb_type>(p))
                {
                    u[j + 2] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 2]) - p);
                    borrow = (p >> 64) + 1;
                }
                else
                {
                    u[j + 2] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 2]) - p);
                    borrow = p >> 64;
                }
            }

            if (static_cast<unsigned __int128>(u[j + 3]) < borrow)
            {
                unsigned __int128 carry2 = 0;
                for (size_t i = 0; i < 3; ++i)
                {
                    unsigned __int128 t2 = static_cast<unsigned __int128>(u[j + i]) + v[i] + carry2;
                    u[j + i] = static_cast<limb_type>(t2);
                    carry2 = t2 >> 64;
                }
                u[j + 3] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 3]) + carry2);
                --qhat;
            }
            else
            {
                u[j + 3] = static_cast<limb_type>(static_cast<unsigned __int128>(u[j + 3]) - borrow);
            }
            quotient.storage_.words[j] = static_cast<limb_type>(qhat);
        }
        if (WantRemainder)
            store_remainder<3>(*remainder, u.data(), shift);
        return quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a three-limb divisor. Normal operator dispatch never reaches this overload.
    template <size_t L = limbs, bool WantRemainder = false>
    static typename std::enable_if<(L < 3), Int>::type div_large_3(Int lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    static GINT_NOINLINE Int divmod_large_single_limb_quotient(Int lhs, const Int & divisor, size_t div_limbs, Int & remainder) noexcept
    {
        if (div_limbs < 2)
        {
            remainder = lhs;
            return Int();
        }

        // For equal-length magnitudes with lhs > divisor, the estimate is exact or one too large.
        limb_type q = estimate_single_limb_quotient(lhs, divisor, div_limbs);
        if (div_limbs == limbs)
        {
            if (rem_sub_mul_limb_full_width(lhs, divisor, q))
            {
                --q;
                rem_add_divisor_full_width(lhs, divisor);
            }
        }
        else if (rem_sub_mul_limb(lhs, divisor, div_limbs, q))
        {
            --q;
            rem_add_divisor(lhs, divisor, div_limbs);
        }
        // Limbs above div_limbs were zero on entry and remain untouched.
        remainder = lhs;
        return Int(q);
    }

    static divmod_result<Int> divmod_signed_wide(const Int & dividend, const Int & divisor)
    {
        const bool lhs_neg = dividend.storage_.words[limbs - 1] >> 63;
        const bool rhs_neg = divisor.storage_.words[limbs - 1] >> 63;
        const auto result = gint::divmod(magnitude(dividend, lhs_neg), magnitude(divisor, rhs_neg));
        return {restore_sign(result.quotient, lhs_neg != rhs_neg), restore_sign(result.remainder, lhs_neg)};
    }
    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & dividend, const Int & divisor)
    {
        if (Bits == 64)
        {
            if (GINT_UNLIKELY(divisor.is_zero()))
            {
                GINT_DIVZERO_CHECK(true);
                return {Int(), dividend};
            }
            // Unsigned magnitudes keep INT64_MIN / -1 defined and let the compiler share the divide.
            const limb_type lhs = dividend.storage_.words[0], rhs = divisor.storage_.words[0];
            const bool neg_lhs = std::is_same<Signed, signed>::value && (lhs >> 63);
            const bool neg_rhs = std::is_same<Signed, signed>::value && (rhs >> 63);
            const limb_type a = neg_lhs ? -lhs : lhs, b = neg_rhs ? -rhs : rhs;
            const limb_type q = a / b, r = a % b;
            return {Int(neg_lhs != neg_rhs ? -q : q), Int(neg_lhs ? -r : r)};
        }

        if (std::is_same<Signed, signed>::value)
            return divmod_signed_wide(dividend, divisor);

        // Avoid the full divisor scan when the top word decides the result.
        if ((limbs == 4 || GINT_DETAIL_X86_64_GCC) && dividend.storage_.words[limbs - 1] < divisor.storage_.words[limbs - 1])
            return {Int(), dividend};

        const size_t divisor_limbs = Int::used_limbs(divisor);
        if (GINT_UNLIKELY(divisor_limbs == 0))
        {
            GINT_DIVZERO_CHECK(true);
            return {Int(), dividend};
        }

        size_t different = limbs;
        while (different != 0 && dividend.storage_.words[different - 1] == divisor.storage_.words[different - 1])
            --different;
        if (different == 0)
            return {Int(1), Int()};
        if (dividend.storage_.words[different - 1] < divisor.storage_.words[different - 1])
            return {Int(), dividend};

        // Reuse the fixed-width power-of-two path for 256 bits to limit dispatch expansion.
        if (limbs == 4)
        {
            int shift;
            if (is_power_of_two(divisor, shift))
                return {dividend >> shift, dividend & (divisor - Int(1))};
        }

        divmod_result<Int> result;
        if (divisor_limbs == 1)
        {
            result.remainder = Int(div_mod_small(dividend, divisor.storage_.words[0], result.quotient));
            return result;
        }

        if (limbs != 4)
        {
            const limb_type top = divisor.storage_.words[divisor_limbs - 1];
            if ((top & (top - 1)) == 0)
            {
                limb_type lower = 0;
                for (size_t i = 0; i < divisor_limbs - 1; ++i)
                    lower |= divisor.storage_.words[i];
                if (lower == 0)
                {
                    const size_t shift = (divisor_limbs - 1) * 64 + __builtin_ctzll(top);
                    return {Int::shift_right_value(dividend, static_cast<int>(shift)), dividend & (divisor - Int(1))};
                }
            }
        }

        if (divisor_limbs == 2)
            result.quotient = div_large_2<limbs, true>(dividend, divisor, &result.remainder);
        else if (divisor_limbs == 3)
            result.quotient = div_large_3<limbs, true>(dividend, divisor, &result.remainder);
        else if (limbs == 4)
            result.quotient = div_large_4<limbs, true>(dividend, divisor, &result.remainder);
        else
        {
            const size_t dividend_limbs = Int::used_limbs(dividend);
            if (dividend_limbs == divisor_limbs)
                result.quotient = divmod_large_single_limb_quotient(dividend, divisor, divisor_limbs, result.remainder);
            else
                result.quotient = divmod_large_core(dividend, divisor, divisor_limbs, dividend_limbs, result.remainder);
        }
        return result;
    }
};

template <typename Signed>
struct division_ops<128, Signed>
{
    using Int = integer<128, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;

    enum class div128_output
    {
        quotient,
        remainder,
        both
    };

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 select(u128 quotient, u128 remainder, u128 & remainder_out) noexcept
    {
        if (Output == div128_output::both)
            remainder_out = remainder;
        return Output == div128_output::remainder ? remainder : quotient;
    }

    template <div128_output Output>
    static GINT_FORCE_INLINE u128
    div_or_mod_128_two_limbs_kernel(u128 dividend, u128 divisor, limb_type high, u128 & remainder_out) noexcept
    {
        limb_type lower;
        // Rounding d up to (high + 1) * 2^64 costs less than one quotient unit:
        // n * 2^64 / d^2 < 1 for d >= 2^96. The dispatcher guarantees d < 2^126.
        if (!GINT_ARCH_X86_64 && (high >> 32))
            lower = static_cast<limb_type>(dividend >> 64) / (high + 1);
        else
        {
            if (dividend < divisor)
                return select<Output>(0, dividend, remainder_out);
            const int shift = __builtin_clzll(high);
            const limb_type normalized_high = static_cast<limb_type>((divisor << shift) >> 64);
            // Truncating the normalized divisor overestimates the quotient by at most one.
            const u128 half = dividend >> 1;
#if GINT_ARCH_X86_64
            // The high word of half is smaller than normalized_high, so divq cannot overflow.
            limb_type hi = static_cast<limb_type>(half >> 64);
            const limb_type estimate = detail::divrem_u128_u64(static_cast<limb_type>(half), normalized_high, hi) >> (63 - shift);
#else
            const limb_type estimate = static_cast<limb_type>(half / normalized_high) >> (63 - shift);
#endif
            lower = estimate - 1;
        }
        const u128 remainder = dividend - lower * divisor;
        const bool adjust = remainder >= divisor;
        return select<Output>(lower + adjust, adjust ? remainder - divisor : remainder, remainder_out);
    }

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 div128_native(u128 dividend, u128 divisor, u128 & remainder) noexcept
    {
        if (Output == div128_output::remainder)
            return dividend % divisor;
        u128 quotient = dividend / divisor;
        if (Output == div128_output::both)
        {
#if GINT_DETAIL_AARCH64_GCC
            // GCC can turn the multiply-back into a second wide runtime division.
            if (!__builtin_constant_p(divisor))
                __asm__("" : "+r"(quotient));
#endif
            remainder = dividend - quotient * divisor;
        }
        return quotient;
    }

    static GINT_FORCE_INLINE u128 div128_constant_remainder(u128 dividend, u128 divisor) noexcept
    {
        // Compilers may call the wide remainder helper for these constants.
        // Reduce each limb in radix 2^64. The reduced product plus the low
        // remainder fits in 64 bits.
        if (divisor > UINT16_MAX && divisor <= UINT32_MAX)
        {
            const limb_type narrow = static_cast<limb_type>(divisor);
            const limb_type radix = static_cast<limb_type>((u128(1) << 64) % narrow);
            const limb_type high = static_cast<limb_type>(dividend >> 64) % narrow;
            const limb_type low = static_cast<limb_type>(dividend) % narrow;
            return (high * radix + low) % narrow;
        }
        return dividend % divisor;
    }

    template <div128_output Output>
    static GINT_FORCE_INLINE u128 div128_signed_power_of_two_constant(u128 lhs, u128 rhs, u128 & remainder) noexcept
    {
        // Use the signed expression so the compiler can select the bias and
        // shift directly. Handle -1 in the unsigned domain to wrap the minimum.
        using s128 = __int128;
        if (rhs == u128(-1))
            return select<Output>(-lhs, 0, remainder);
        if (Output == div128_output::remainder)
            return u128(s128(lhs) % s128(rhs));
        const u128 quotient = u128(s128(lhs) / s128(rhs));
        if (Output == div128_output::both)
            remainder = lhs - quotient * rhs;
        return quotient;
    }

    template <div128_output Output>
    static GINT_NOINLINE u128 div_or_mod_128_by_two_limbs(u128 dividend, u128 divisor, limb_type high) noexcept
    {
        u128 unused = 0;
        return div_or_mod_128_two_limbs_kernel<Output>(dividend, divisor, high, unused);
    }

    static GINT_FORCE_INLINE bool div128_try_subtract(u128 & dividend, u128 divisor) noexcept
    {
#if GINT_DETAIL_HAS_BUILTIN(__builtin_sub_overflow) || (!GINT_DETAIL_CLANG_FRONTEND && __GNUC__ >= 5)
        // Reuse the borrow from the subtraction for both outputs.
        u128 reduced;
        const bool fits = !__builtin_sub_overflow(dividend, divisor, &reduced);
        dividend = fits ? reduced : dividend;
#else
        const bool fits = dividend >= divisor;
        if (fits)
            dividend -= divisor;
#endif
        return fits;
    }

    template <div128_output Output, bool SignedDividend>
    static GINT_FORCE_INLINE u128
    div128_power_of_two(u128 lhs, u128 mask, limb_type low, limb_type high, bool rhs_negative, u128 & remainder) noexcept
    {
        if (Output != div128_output::quotient)
        {
            const u128 tail = lhs & mask;
            remainder = SignedDividend && static_cast<__int128>(lhs) < 0 && tail != 0 ? tail - mask - 1 : tail;
        }
        if (Output == div128_output::remainder)
            return remainder;
        // Exactly one limb contains the set bit.
        const int shift = __builtin_ctzll(low | high) + (low == 0 ? 64 : 0);
        // Bias a negative dividend before shifting toward zero.
        const u128 bias = SignedDividend ? u128(static_cast<__int128>(lhs) >> 127) & mask : 0;
        const u128 biased = lhs + bias;
        const u128 quotient = SignedDividend ? u128(static_cast<__int128>(biased) >> shift) : biased >> shift;
        return rhs_negative ? -quotient : quotient;
    }

    template <div128_output Output, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE u128 div_or_mod_128_dispatch(u128 lhs_bits, u128 rhs_bits, u128 & remainder)
    {
        constexpr bool WantRemainder = Output == div128_output::remainder;
        constexpr bool WantBoth = Output == div128_output::both;
        const limb_type rhs_low = static_cast<limb_type>(rhs_bits);
        const limb_type rhs_high = static_cast<limb_type>(rhs_bits >> 64);
        const limb_type lhs_high = static_cast<limb_type>(lhs_bits >> 64);
        // A const initializer can fold __builtin_constant_p before inlining.
        bool known_divisor = __builtin_constant_p(rhs_low) && __builtin_constant_p(rhs_high);
        if (!SignedDividend && !SignedDivisor && !known_divisor && GINT_LIKELY((rhs_low & (rhs_low - 1)) != 0 && rhs_high == 0))
            return div128_native<Output>(lhs_bits, rhs_low, remainder);

        if (GINT_UNLIKELY((SmallDivisor ? rhs_low : rhs_low | rhs_high) == 0))
        {
            if (WantRemainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return select<Output>(0, lhs_bits, remainder);
        }

        const bool rhs_neg = SignedDivisor && (rhs_high >> 63);
        const u128 divisor = rhs_neg ? -rhs_bits : rhs_bits;
        const limb_type low = static_cast<limb_type>(divisor);
        const limb_type high = SmallDivisor ? 0 : static_cast<limb_type>(divisor >> 64);
        const limb_type mask_low = low - 1;
        const limb_type mask_high = SmallDivisor ? 0 : high - (low == 0);
        const u128 mask = (u128(mask_high) << 64) | mask_low;
        const bool power_of_two = ((low & mask_low) | (high & mask_high)) == 0;

        if (known_divisor)
        {
            // Test the narrow dividend directly so GCC can fold a zero-extended
            // load before it needs to reason about the combined 128-bit value.
            if (high != 0 && lhs_high == 0)
                return select<Output>(0, lhs_bits, remainder);
            if (!SignedDividend && !SignedDivisor)
            {
                return WantRemainder ? div128_constant_remainder(lhs_bits, rhs_bits) : div128_native<Output>(lhs_bits, rhs_bits, remainder);
            }
            if (power_of_two)
            {
                if (SignedDividend && (SignedDivisor || (high >> 63) == 0))
                    return div128_signed_power_of_two_constant<Output>(lhs_bits, rhs_bits, remainder);
                return div128_power_of_two<Output, SignedDividend>(lhs_bits, mask, low, high, rhs_neg, remainder);
            }
            if (WantRemainder && SignedDividend && high == 0 && low <= (limb_type(1) << 63))
            {
                const bool negative = (lhs_high >> 63) != 0;
                if (low > UINT16_MAX && low <= UINT32_MAX)
                {
                    // A negative bit pattern represents lhs_bits minus 2^128.
                    // Reduce that offset at compile time and restore a nonpositive remainder.
                    const int64_t residue = static_cast<int64_t>(div128_constant_remainder(lhs_bits, low));
                    const int64_t offset = static_cast<int64_t>((~u128(0) % low + 1) % low);
                    const int64_t tail = residue - offset;
                    return u128(negative ? (tail > 0 ? tail - int64_t(low) : tail) : residue);
                }
                const u128 magnitude = negative ? -lhs_bits : lhs_bits;
                const limb_type tail = static_cast<limb_type>(div128_constant_remainder(magnitude, low));
                return u128(static_cast<int64_t>(negative ? -tail : tail));
            }
        }
        else if (power_of_two)
            return div128_power_of_two<Output, SignedDividend>(lhs_bits, mask, low, high, rhs_neg, remainder);

        // Unsigned negation also gives the magnitude of the signed minimum without overflow.
        const bool lhs_neg = SignedDividend && (lhs_high >> 63);
        const u128 dividend = lhs_neg ? -lhs_bits : lhs_bits;
        u128 result;
        if (known_divisor)
            result = div128_native<Output>(dividend, divisor, remainder);
        else if (high == 0)
            result = div128_native<Output>(dividend, low, remainder);
        else if (lhs_high == 0)
            return select<Output>(0, lhs_bits, remainder);
        // A signed dividend cannot fit twice any non-power-of-two divisor in this band.
        else if (SignedDividend ? (high >> 62) != 0 : (high >> 63) != 0)
        {
            const bool fits = dividend >= divisor;
            result = select<Output>(fits, fits ? dividend - divisor : dividend, remainder);
        }
        else if (high >> 62)
        {
            u128 tail = dividend;
            const bool twice = div128_try_subtract(tail, divisor << 1);
            const bool once = div128_try_subtract(tail, divisor);
            result = select<Output>(2 * unsigned(twice) + unsigned(once), tail, remainder);
        }
        else if (WantBoth)
            result = div_or_mod_128_two_limbs_kernel<Output>(dividend, divisor, high, remainder);
        else
            result = div_or_mod_128_by_two_limbs<Output>(dividend, divisor, high);

        if (WantBoth && lhs_neg)
            remainder = -remainder;
        const bool negative = WantRemainder ? lhs_neg : lhs_neg != rhs_neg;
        return negative ? -result : result;
    }

    template <bool WantRemainder, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE Int dispatch_scalar(u128 lhs, u128 rhs)
    {
        u128 unused = 0;
        constexpr auto output = WantRemainder ? div128_output::remainder : div128_output::quotient;
        return Int(div_or_mod_128_dispatch<output, SignedDividend, SignedDivisor, SmallDivisor>(lhs, rhs, unused));
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        constexpr bool SignedScalar = detail::is_signed<T>::value;
        constexpr bool SmallDivisor = sizeof(T) <= sizeof(limb_type);
        const u128 divisor = static_cast<u128>(rhs);
        if (SmallDivisor && !Int::is_signed && SignedScalar && static_cast<__int128>(divisor) < 0)
            return dispatch_scalar<WantRemainder, false, false>(lhs.storage_.value_, divisor);
        return dispatch_scalar < WantRemainder, Int::is_signed, Int::is_signed && SignedScalar,
               SmallDivisor > (lhs.storage_.value_, divisor);
    }

    template <typename T>
    static GINT_FORCE_INLINE Int divide(const Int & lhs, T rhs)
    {
        return scalar_rhs<false>(lhs, rhs);
    }

    template <typename T>
    static GINT_FORCE_INLINE Int remainder(const Int & lhs, T rhs)
    {
        return scalar_rhs<true>(lhs, rhs);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int reverse_scalar(T lhs, const Int & rhs)
    {
        return dispatch_scalar < WantRemainder, Int::is_signed && detail::is_signed<T>::value,
               Int::is_signed > (static_cast<u128>(lhs), rhs.storage_.value_);
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & lhs, const Int & rhs)
    {
        u128 remainder = 0;
        const u128 quotient = div_or_mod_128_dispatch<div128_output::both, Int::is_signed, Int::is_signed>(
            lhs.storage_.value_, rhs.storage_.value_, remainder);
        return {Int(quotient), Int(remainder)};
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        const u128 numerator = self.storage_.value_;
        const u128 q = numerator / Divisor;
        quotient.storage_.value_ = q;
        return static_cast<limb_type>(numerator - q * Divisor);
    }
};
} // namespace detail

/// Quotient and remainder produced by a single public division operation.
template <typename Integer>
struct divmod_result
{
    Integer quotient;
    Integer remainder;
};

/// Compute quotient and remainder while sharing the expensive quotient work.
template <size_t Bits, typename Signed>
inline divmod_result<integer<Bits, Signed>> divmod(const integer<Bits, Signed> & dividend, const integer<Bits, Signed> & divisor)
{
    return detail::division_ops<Bits, Signed>::divmod(dividend, divisor);
}

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
