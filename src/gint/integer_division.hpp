#pragma once

#include "integer_type.hpp"

// Division and remainder kernels.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

/// Quotient and remainder produced by a single public division operation.
template <typename Integer>
struct divmod_result
{
    Integer quotient;
    Integer remainder;
};

namespace detail
{
enum class division_output
{
    quotient,
    remainder,
    both
};

// Powers of two have already been handled by shifts. For B = 2^64 and
// inv = floor(B^2/d), the two halves of inv sum to less than B, so the
// middle product cannot wrap. The estimate is exact or one too small.
template <typename Q, typename R>
GINT_FORCE_INLINE Q divide_reciprocal(unsigned __int128 numerator, uint64_t d, unsigned __int128 inv, R & rem) noexcept
{
    using u128 = unsigned __int128;
    Q q = static_cast<Q>(mulhi_u128_no_middle_wrap(numerator, inv, sizeof(R) == 8 && d <= UINT32_MAX));
    rem = static_cast<R>(numerator - u128(q) * d);
    // Before correction the remainder is below 2*d. For a known
    // divisor up to 2^63 we need only the low half of the product.
    if (sizeof(Q) == 16 && d <= (uint64_t(1) << 63))
        rem = uint64_t(rem);
    const R r = rem - d;
    q += r < rem;
    rem = r < rem ? r : rem;
    return q;
}

template <size_t Bits, typename Signed>
struct division_ops
{
    using Int = integer<Bits, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;
    using signed_limb_type = typename Int::signed_limb_type;
    using Unsigned = integer<Bits, unsigned>;
    using UnsignedOps = division_ops<Bits, unsigned>;
    static constexpr size_t limbs = Int::limbs;

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        if (GINT_UNLIKELY(rhs == 0))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? lhs : Int();
        }
        if (sizeof(T) > sizeof(limb_type))
        {
            if (Bits == 64)
            {
                if (detail::is_unsigned<T>::value && (u128(rhs) >> 64))
                    return Remainder ? lhs : Int();
                const __int128 a = static_cast<__int128>(lhs);
                const __int128 d = static_cast<__int128>(rhs);
                return Int(Remainder ? a % d : a / d);
            }
            return div_or_mod<Remainder>(lhs, Int(rhs));
        }

        const bool negative = detail::is_signed<T>::value && static_cast<__int128>(rhs) < 0;
        if (!Int::is_signed)
        {
            if (negative)
                return div_or_mod<Remainder>(lhs, Int(rhs));
            Int q(typename Int::uninitialized_tag{});
            const limb_type r = div_small<!Remainder>(lhs, limb_type(rhs), &q);
            return Remainder ? Int(r) : q;
        }
        const limb_type magnitude = negative ? -limb_type(rhs) : limb_type(rhs);
        if ((magnitude & (magnitude - 1)) == 0)
        {
            const limb_type low = lhs.storage_.words[0] & (magnitude - 1);
            const limb_type sign = limb_type(signed_limb_type(lhs.storage_.words[limbs - 1]) >> 63);
            const bool adjust = (sign & low) != 0;
            if (Remainder)
                return Int(signed_limb_type(low - (adjust ? magnitude : 0)));
            if (magnitude == 1)
                return negative ? -lhs : lhs;
            const unsigned s = __builtin_ctzll(magnitude);
            Int result;
            const limb_type mask = -limb_type(negative);
            const limb_type carry = negative != adjust;
            for (size_t i = 0; i + 1 < limbs; ++i)
                result.storage_.words[i] = limb_type(((u128(lhs.storage_.words[i + 1]) << 64) | lhs.storage_.words[i]) >> s) ^ mask;
            result.storage_.words[limbs - 1] = limb_type(signed_limb_type(lhs.storage_.words[limbs - 1]) >> s) ^ mask;
            result += carry;
            return result;
        }
        return positive_limb<Remainder>(lhs, magnitude, negative);
    }

    template <bool Remainder, typename T>
    static Int reverse_scalar(T lhs, const Int & rhs)
    {
        return div_or_mod<Remainder>(Int(lhs), rhs);
    }

    template <bool NeedShift = true>
    static GINT_FORCE_INLINE int power_mask(const Int & value, Int & mask) noexcept
    {
        const bool negative = Int::is_signed && (value.storage_.words[limbs - 1] >> 63);
        // Compute abs(value) - 1 while locating the first nonzero limb.
        // Positive values borrow across zeros. For negative ones the mask is ~value.
        limb_type any = 0, overlap = 0;
        size_t at = 0;
        for (size_t j = 0; j < limbs; ++j)
        {
            const limb_type x = value.storage_.words[j];
            const limb_type dec = x - (any == 0);
            const limb_type magnitude = negative ? ~dec : x;
            mask.storage_.words[j] = negative ? ~x : dec;
            overlap |= magnitude & mask.storage_.words[j];
            any |= magnitude;
            at |= magnitude ? j : 0;
        }
        if (!any || overlap)
            return -1;
        return NeedShift ? int(at * 64) + __builtin_ctzll(any) : 0;
    }

    static GINT_FORCE_INLINE divmod_result<Int> by_power(const Int & lhs, const Int & rhs, const Int & mask, int shift) noexcept
    {
        const bool negative = Int::is_signed && (lhs.storage_.words[limbs - 1] >> 63);
        const bool reverse = Int::is_signed && (rhs.storage_.words[limbs - 1] >> 63);
        const Int q = (negative ? lhs + mask : lhs) >> (unsigned(shift) & (Bits - 1));
        const Int r = lhs & mask;
        return {reverse ? -q : q, negative && !r.is_zero() ? (r | ~mask) : r};
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_unsigned(const Int & lhs, const Int & rhs)
    {
        const size_t n = Int::used_limbs(rhs);
        if (GINT_UNLIKELY(n == 0))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? lhs : Int();
        }
        // All one-limb magnitudes were handled in div_or_mod.
        constexpr auto output = Remainder ? division_output::remainder : division_output::quotient;
        return div_multi<output>(lhs, rhs, n, nullptr);
    }

    template <division_output Mode>
    static GINT_X86_GCC_OUTLINE Int div_multi(const Int & lhs, const Int & rhs, size_t n, Int * remainder)
    {
        if (n == 2)
            return div_large_2<Mode>(lhs, rhs, remainder);
        if (n == 3)
            return div_large_3<Mode>(lhs, rhs, remainder);
        if (limbs == 4)
            return full_width<Mode>(lhs, rhs, remainder);
        return div_large<Mode>(lhs, rhs, n, remainder);
    }

    using quotient_limb = typename std::conditional<Int::is_signed, signed_limb_type, limb_type>::type;

    static GINT_FORCE_INLINE bool estimate(const Int & lhs, const Int & rhs, quotient_limb & result) noexcept
    {
        const limb_type x = lhs.storage_.words[limbs - 1];
        const limb_type y = rhs.storage_.words[limbs - 1];
        // In units of the top limb, the magnitudes lie in [a,a+1] and
        // [b,b+1]. Complementing the top word of a negative value keeps
        // the possible carry from its lower limbs inside those bounds.
        const limb_type a = Int::is_signed ? x ^ limb_type(signed_limb_type(x) >> 63) : x;
        const limb_type b = Int::is_signed ? y ^ limb_type(signed_limb_type(y) >> 63) : y;
        if (!b)
            return false;
        if (!Int::is_signed && (a >> 1) < b)
        {
            result = a == b ? lhs >= rhs : a > b;
            return true;
        }
        if (Int::is_signed && (a + 1) / 2 < b && (a + 1 - b) > 1)
        {
            result = quotient_limb(a > b) * ((x ^ y) >> 63 ? -1 : 1);
            return true;
        }
        // With a = q*b + r, r >= q gives q*(b+1) <= a. The upper bound
        // needs a+1 < (q+1)*b, or <= for a strictly smaller unsigned input.
        const limb_type q = a / b;
        const limb_type r = a % b;
        if (GINT_UNLIKELY((r < q) | (Int::is_signed && r >= b - 1)))
            return false;
        result = (Int::is_signed && ((x ^ y) >> 63)) ? -quotient_limb(q) : quotient_limb(q);
        return true;
    }

    static GINT_NOINLINE Int estimated_remainder(const Int & lhs, const Int & rhs, quotient_limb q) noexcept
    {
        if (q == 1)
            return lhs - rhs;
        if (Int::is_signed && q == quotient_limb(-1))
            return lhs + rhs;
        return Int::is_signed && signed_limb_type(q) < 0 ? lhs + rhs * limb_type(-q) : lhs - rhs * limb_type(q);
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_or_mod(const Int & lhs, const Int & rhs)
    {
        if (Bits == 64)
        {
            if (Remainder)
                GINT_MODZERO_CHECK(rhs.is_zero());
            const auto pair = divmod(lhs, rhs);
            return Remainder ? pair.remainder : pair.quotient;
        }
        const limb_type d = rhs.storage_.words[0];
        const bool rhs_neg = Int::is_signed && (rhs.storage_.words[limbs - 1] >> 63);
        if (!d || (!Remainder && (d & (d - 1)) == 0))
        {
            Int mask;
            const int shift = power_mask<!Remainder>(rhs, mask);
            if (shift >= 0)
            {
                const auto qr = by_power(lhs, rhs, mask, shift);
                return Remainder ? qr.remainder : qr.quotient;
            }
        }
        if (Int::high_is(rhs.storage_, -limb_type(rhs_neg)) && d)
        {
            if (!Int::is_signed && Bits == 256 && Int::high_is(lhs.storage_, 0))
                return Int(Remainder ? lhs.storage_.words[0] % d : lhs.storage_.words[0] / d);
            return positive_limb<Remainder>(lhs, rhs_neg ? -d : d, rhs_neg);
        }
        return divide_wide<Remainder>(lhs, rhs, rhs_neg);
    }

    template <bool Remainder>
    static inline Int divide_wide(const Int & lhs, const Int & rhs, bool rhs_neg)
    {
        quotient_limb q;
        if (estimate(lhs, rhs, q))
            return Remainder ? (q ? estimated_remainder(lhs, rhs, q) : lhs) : Int(q);
        if (!Int::is_signed)
            return div_unsigned<Remainder>(lhs, rhs);
        const bool lhs_neg = lhs.storage_.words[limbs - 1] >> 63;
        const Unsigned out = UnsignedOps::template div_unsigned<Remainder>(magnitude(lhs, lhs_neg), magnitude(rhs, rhs_neg));
        return restore_sign(out, Remainder ? lhs_neg : lhs_neg != rhs_neg);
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

    // Store quotient limbs only for callers that request them.
#if GINT_ARCH_X86_64
    template <bool WantQuotient>
    static GINT_FORCE_INLINE limb_type scan_divq(const Int & self, size_t n, limb_type div, Int * quotient) noexcept
    {
        limb_type rem = 0;
        const limb_type first = self.storage_.words[n - 1];
        // A two-word scan in a 256-bit value is cheaper without this shortcut.
        // For wider types, a length check can serialize consecutive divisions.
        // Test first < 2*div without overflow. The leading quotient is then 0 or 1.
        if ((limbs > 4 || n > 2) && (first >> 1) < div)
        {
            --n;
            rem = first - (-limb_type(first >= div) & div);
            if (WantQuotient)
                quotient->storage_.words[n] = first >= div;
        }
        for (size_t i = n; i-- > 0;)
        {
            const limb_type q = detail::divrem_u128_u64(self.storage_.words[i], div, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return rem;
    }
#endif

    template <bool WantQuotient, typename R = limb_type>
    static GINT_FORCE_INLINE limb_type scan_reciprocal_limb(const Int & self, size_t n, limb_type div, u128 inv, Int * quotient) noexcept
    {
        R rem = 0;
        if (sizeof(R) == 16 || div > UINT32_MAX || __builtin_constant_p(div) || (GINT_ARCH_AARCH64 && limbs == 4))
        {
            const limb_type word = self.storage_.words[--n];
            const limb_type q = word / div;
            rem = word - q * div;
            if (WantQuotient)
                quotient->storage_.words[n] = q;
        }
        for (size_t i = n; i-- > 0;)
        {
            const limb_type word = self.storage_.words[i];
            const limb_type q = divide_reciprocal<limb_type>((u128(rem) << 64) | word, div, inv, rem);
            if (WantQuotient)
                quotient->storage_.words[i] = q;
        }
        return static_cast<limb_type>(rem);
    }

    template <bool WantQuotient, limb_type Fixed = 0>
    static GINT_FORCE_INLINE limb_type div_small(const Int & self, limb_type divisor, Int * quotient) noexcept
    {
        // When requested, write every quotient limb, including zeros above
        // the dividend. Callers can then pass uninitialized storage.
        const limb_type div = Fixed ? Fixed : divisor;
        if ((div & (div - 1)) == 0)
        {
            const limb_type r = self.storage_.words[0] & (div - 1);
            if (WantQuotient)
            {
                const unsigned s = static_cast<unsigned>(__builtin_ctzll(div));
                // Widen the incoming word so division by one (s == 0)
                // never shifts a 64-bit word by its width.
                for (size_t i = 0; i + 1 < limbs; ++i)
                {
                    const u128 high = u128(self.storage_.words[i + 1]) << 64;
                    quotient->storage_.words[i] = (self.storage_.words[i] >> s) | limb_type(high >> s);
                }
                quotient->storage_.words[limbs - 1] = self.storage_.words[limbs - 1] >> s;
            }
            return r;
        }
        size_t n = limbs;
        if (WantQuotient)
        {
            // Clear leading pairs as we skip them. The decimal path can
            // process a leading zero together with the next digit.
            while (n > 2 && !(self.storage_.words[n - 1] | self.storage_.words[n - 2]))
            {
                quotient->storage_.words[--n] = 0;
                quotient->storage_.words[--n] = 0;
            }
            if (!Fixed && n > 1 && !self.storage_.words[n - 1])
                quotient->storage_.words[--n] = 0;
        }
        else
            n = Int::used_limbs(self);
        if (n <= 1)
        {
            const limb_type low = self.storage_.words[0];
            if (WantQuotient)
                quotient->storage_.words[0] = low / div;
            return low % div;
        }
        if ((Fixed || __builtin_constant_p(div)) && div <= UINT64_C(10000000000000000000))
        {
            if (!WantQuotient && div <= UINT32_MAX)
            {
                const limb_type radix = (u128(1) << 64) % div;
                u128 sum = self.storage_.words[0];
                limb_type weight = radix;
                for (size_t i = 1; i < limbs; ++i)
                {
                    sum += u128(self.storage_.words[i]) * weight;
                    weight = weight * radix % div;
                }
                const u128 next = u128(radix) * limbs * div <= UINT64_MAX ? sum : limb_type(sum) + u128(limb_type(sum >> 64)) * radix;
                const limb_type low = static_cast<limb_type>(next);
                const limb_type folded = low + limb_type(next >> 64) * radix;
                return (folded + (folded < low ? radix : 0)) % div;
            }
            // Small quotient-producing divisors use the cheaper 32-bit
            // reduction below. Fixed divisors also serve decimal formatting.
            if (Fixed || !WantQuotient)
                return scan_reciprocal_limb<WantQuotient>(self, !Fixed && limbs == 4 ? 4 : n, div, ~u128(0) / div, quotient);
        }
        if (div <= UINT32_MAX)
        {
            // B = 2^64 = h*div + radix. The low word of floor(B^2/div)
            // is floor(B*radix/div). The estimate misses by less than
            // radix^3/(B*div) + 1, so its integer error is at most one.
            const limb_type h = ~limb_type(0) / div;
            const limb_type radix = -h * div;
            const limb_type low = h * radix;
            const limb_type approx = low + limb_type((u128(low) * radix) >> 64);
            // The residual is in [0, 2*div). Adding 2^32 - div puts
            // the correction bit at position 32 without a comparison.
            const limb_type residual = -approx * div;
            const limb_type lo = approx + ((residual + (limb_type(1) << 32) - div) >> 32);
            // Delay remainder correction. Carrying r + div into the
            // next step adds B to its quotient, leaving the low word intact.
            limb_type r = 0;
            for (size_t i = limbs == 4 ? 4 : n; i-- > 0;)
            {
                const limb_type word = self.storage_.words[i];
                const u128 sum = u128(word) * h + u128(r) * lo;
                const limb_type mid = limb_type(sum >> 64);
                const limb_type q = r * h + mid;
                r = word - q * div;
                if (WantQuotient)
                    quotient->storage_.words[i] = q + (r >= div);
            }
            return r >= div ? r - div : r;
        }
#if GINT_ARCH_X86_64
        return scan_divq<WantQuotient>(self, n, div, quotient);
#else
        return scan_reciprocal_limb<WantQuotient, u128>(self, limbs == 4 ? 4 : n, div, ~u128(0) / div, quotient);
#endif
    }

    template <limb_type Divisor>
    static limb_type div_mod_small_constant(const Int & self, Int & quotient) noexcept
    {
        return div_small<true, Divisor>(self, Divisor, &quotient);
    }

    // Keep the long scan out of the short signed path. Otherwise x86 GCC
    // can evaluate both quotients even for a constant divisor.
    template <bool Remainder>
    static GINT_X86_GCC_OUTLINE Int divide_magnitude(const Int & lhs, limb_type divisor, bool reverse) noexcept
    {
        const bool negative = Int::is_signed && (lhs.storage_.words[limbs - 1] >> 63);
        Int result(typename Int::uninitialized_tag{});
        const limb_type r = negative ? div_small<!Remainder>(-lhs, divisor, &result) : div_small<!Remainder>(lhs, divisor, &result);
        if (Remainder)
            result = Int(negative ? -__int128(r) : __int128(r));
        else if (negative != reverse)
            Int::negate_in_place(result);
        return result;
    }

    template <bool Remainder>
    static inline Int positive_limb(const Int & lhs, limb_type divisor, bool reverse) noexcept
    {
        if (Remainder && Int::is_signed && __builtin_constant_p(divisor) && divisor <= UINT32_MAX)
        {
            limb_type bias = 1;
            for (size_t i = 0; i < limbs; ++i)
                bias = (bias * limb_type((u128(1) << 64) % divisor)) % divisor;
            const limb_type rem = div_small<false>(lhs, divisor, nullptr);
            if (lhs.storage_.words[limbs - 1] >> 63)
                return Int(signed_limb_type(rem - bias - (rem > bias ? divisor : 0)));
            return Int(rem);
        }
        // Keep the short UInt256 scan on x86. Narrowing is useful when
        // it avoids a long scan or a signed wide magnitude conversion.
        if (Bits > 64 && (Int::is_signed || !GINT_ARCH_X86_64 || Bits > 256))
        {
            const __int128 value = static_cast<__int128>(lhs);
            if (Int::high_is(lhs.storage_, Int::is_signed ? limb_type(value >> 127) : 0, 2))
            {
                const bool neg = Int::is_signed && value < 0;
                const u128 magnitude = neg ? -u128(value) : u128(value);
                const u128 result = Remainder ? magnitude % divisor : magnitude / divisor;
                return neg != (!Remainder && reverse) ? Int(__int128(-result)) : Int(result);
            }
        }
        return divide_magnitude<Remainder>(lhs, divisor, reverse);
    }

    // Left-shift an array of limbs by 'shift' bits (0..63) into dst, returning the carry-out limb.
    // The source and destination may alias; the operation proceeds from low to high.
    static GINT_FORCE_INLINE limb_type lshift_limbs_to(const limb_type * src, size_t n, limb_type * dst, int shift) noexcept
    {
        if (!shift)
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
            carry = cur >> (64 - shift);
        }
        return carry;
    }

    static GINT_FORCE_INLINE limb_type left_shifted_limb_at(const limb_type * src, size_t i, int shift) noexcept
    {
        return Int::shift_left_pair(src[i], i ? src[i - 1] : 0, shift);
    }

    // high < top and top has its high bit set.
    static GINT_FORCE_INLINE limb_type normalized_quotient(limb_type high, limb_type low, limb_type top, limb_type & rem) noexcept
    {
        if (top == (limb_type(1) << 63))
        {
            rem = low & (top - 1);
            return (high << 1) | (low >> 63);
        }
#if GINT_ARCH_X86_64
        rem = high;
        return detail::divrem_u128_u64(low, top, rem);
#else
        const limb_type q = static_cast<limb_type>(((u128(high) << 64) | low) / top);
        rem = low - q * top;
        return q;
#endif
    }

    // For B = 2^64 and B/2 <= d < B this returns floor((B^2-1)/d) - B.
    static GINT_FORCE_INLINE limb_type inverse_limb(limb_type d) noexcept
    {
        if (GINT_UNLIKELY((d << 1) == 0))
            return ~limb_type(0);
#if GINT_ARCH_X86_64
        limb_type rem = ~d;
        return detail::divrem_u128_u64(~limb_type(0), d, rem);
#else
        return static_cast<limb_type>(~u128(0) / d);
#endif
    }

    template <typename R>
    static GINT_FORCE_INLINE limb_type estimate_normalized(limb_type hi, limb_type lo, limb_type d, limb_type inv, R & rem) noexcept
    {
        const u128 product = u128(hi) * inv + lo;
        limb_type q = hi + 1 + limb_type(product >> 64);
        limb_type r = lo - q * d;
        const limb_type over = r > limb_type(product);
        q -= over;
        r += -over & d;
        if (GINT_UNLIKELY(r >= d))
        {
            ++q;
            r -= d;
        }
        rem = r;
        return q;
    }

    static GINT_FORCE_INLINE limb_type trial_digit(limb_type hi, limb_type lo, limb_type d, limb_type inv, u128 & rem) noexcept
    {
        if (GINT_UNLIKELY(hi == d))
        {
            rem = u128(lo) + d;
            return ~limb_type(0);
        }
        if (d == (limb_type(1) << 63))
        {
            rem = lo & (d - 1);
            return (hi << 1) | (lo >> 63);
        }
        return estimate_normalized(hi, lo, d, inv, rem);
    }

    template <bool Write = true>
    static GINT_FORCE_INLINE limb_type sub_multiple(limb_type * u, const limb_type * v, size_t n, limb_type q) noexcept
    {
        limb_type borrow = 0;
        for (size_t i = 0; i < n; ++i)
        {
            // Complementing the minuend turns subtraction into addition.
            // For B = 2^64 the sum is at most (B-1)^2 + 2(B-1) = B^2-1.
            const u128 product = u128(q) * v[i] + borrow + ~u[i];
            if (Write)
                u[i] = ~limb_type(product);
            borrow = limb_type(product >> 64);
        }
        return borrow;
    }

    static GINT_X86_GCC_OUTLINE bool add_back(limb_type * u, const limb_type * v, size_t n) noexcept
    {
        u128 carry = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const u128 sum = u128(u[i]) + v[i] + carry;
            u[i] = static_cast<limb_type>(sum);
            carry = sum >> 64;
        }
        return carry != 0;
    }

    // The dividend fits in n limbs, the divisor uses exactly n >= 2.
    template <bool WantRemainder>
    static GINT_FORCE_INLINE limb_type single_quotient(Int & lhs, const Int & divisor, size_t n) noexcept
    {
        const limb_type a = lhs.storage_.words[n - 1];
        const limb_type b = divisor.storage_.words[n - 1];
        if (a < b)
            return 0;
        if (a - b < b)
        {
            if (a == b && lhs < divisor)
                return 0;
            if (WantRemainder)
                lhs -= divisor;
            return 1;
        }

        limb_type q;
        if (b >> 32)
        {
            q = a / b;
            if (!WantRemainder && a % b >= q)
                return q;
        }
        else
        {
            const int s = __builtin_clzll(b);
            const limb_type top = left_shifted_limb_at(divisor.storage_.words, n - 1, s);
            const limb_type low = left_shifted_limb_at(lhs.storage_.words, n - 1, s);
            limb_type rem;
            q = normalized_quotient(a >> (64 - s), low, top, rem);
            // The omitted fraction of the divisor is below one. A second
            // correction is possible only when the estimate exceeds its top word.
            if (!WantRemainder && rem >= q)
                return q;
            if (GINT_UNLIKELY(q > top)
                && u128(q) * left_shifted_limb_at(divisor.storage_.words, n - 2, s)
                    > ((u128(rem) << 64) | left_shifted_limb_at(lhs.storage_.words, n - 2, s)))
                --q;
        }

        if (sub_multiple<WantRemainder>(lhs.storage_.words, divisor.storage_.words, n, q))
        {
            --q;
            if (WantRemainder)
                add_back(lhs.storage_.words, divisor.storage_.words, n);
        }
        return q;
    }

    template <division_output Mode>
    static GINT_FORCE_INLINE Int
    div_large_core(const Int & lhs, const Int & divisor, size_t v_limbs, size_t u_limbs, Int * remainder) noexcept
    {
        Int result;
        if (GINT_UNLIKELY(v_limbs == 0) || u_limbs < v_limbs)
        {
            if (Mode == division_output::both)
                *remainder = lhs;
            return Mode == division_output::remainder ? lhs : result;
        }

        std::array<limb_type, limbs + 1> u;
        std::array<limb_type, limbs> v;

        int shift = __builtin_clzll(divisor.storage_.words[v_limbs - 1]);
        u[u_limbs] = lshift_limbs_to(lhs.storage_.words, u_limbs, u.data(), shift);

        lshift_limbs_to(divisor.storage_.words, v_limbs, v.data(), shift);

        const limb_type top = v[v_limbs - 1];
        const limb_type inv = inverse_limb(top);
        for (int j = static_cast<int>(u_limbs - v_limbs); j >= 0; --j)
        {
            const limb_type high = u[j + v_limbs], low = u[j + v_limbs - 1];
            u128 rhat;
            limb_type qhat = trial_digit(high, low, top, inv, rhat);
            const limb_type borrow = sub_multiple(u.data() + j, v.data(), v_limbs - 1, qhat);
            u[j + v_limbs - 1] = static_cast<limb_type>(rhat) - borrow;
            if (rhat < borrow)
            {
                // The trial digit is at most two high. A carry out cancels the borrow.
                do
                    --qhat;
                while (!add_back(u.data() + j, v.data(), v_limbs));
            }
            if (Mode != division_output::remainder)
                result.storage_.words[j] = static_cast<limb_type>(qhat);
        }

        if (Mode != division_output::quotient)
        {
            Int & output = Mode == division_output::remainder ? result : *remainder;
            store_remainder(output, u.data(), shift, v_limbs);
        }
        return result;
    }

    template <division_output Mode>
    static GINT_NOINLINE Int div_large(Int lhs, const Int & divisor, size_t div_limbs, Int * remainder = nullptr) noexcept
    {
        const size_t n = Int::used_limbs(lhs);
        if (n != div_limbs || n < 2)
            return div_large_core<Mode>(lhs, divisor, div_limbs, n, remainder);
        return full_width<Mode>(lhs, divisor, remainder, n);
    }

    template <division_output Mode>
    static GINT_NOINLINE Int full_width(Int lhs, const Int & divisor, Int * remainder = nullptr, size_t n = limbs) noexcept
    {
        const limb_type q = single_quotient<Mode != division_output::quotient>(lhs, divisor, n);
        if (Mode == division_output::both)
            *remainder = lhs;
        return Mode == division_output::remainder ? lhs : Int(q);
    }

    static GINT_FORCE_INLINE void store_remainder(Int & remainder, const limb_type * normalized, int shift, size_t n) noexcept
    {
        remainder = Int();
        for (size_t i = 0; i < n; ++i)
        {
            const limb_type high = i + 1 < n ? normalized[i + 1] : 0;
            remainder.storage_.words[i] = Int::shift_right_pair_wide(normalized[i], high, shift);
        }
    }

    static GINT_FORCE_INLINE limb_type div_step_2(limb_type uj0, u128 & rem, limb_type v0, limb_type v1, limb_type inv) noexcept
    {
        const limb_type uj1 = limb_type(rem);
        const limb_type uj2 = limb_type(rem >> 64);
        u128 r;
        limb_type q = trial_digit(uj2, uj1, v1, inv, r);
        const u128 tail = (r << 64) | uj0;
        const u128 product = u128(q) * v0;
        // A saturated trial digit can leave a 65-bit remainder. Its extra bit
        // absorbs the borrow from subtracting the low product.
        const bool negative = (r >> 64) == 0 && tail < product;
        r = tail - product;
        if (negative)
        {
            const u128 divisor = (u128(v1) << 64) | v0;
            --q;
            r += divisor;
            // If the add-back did not wrap, the residual is still negative.
            if (r >= divisor)
            {
                --q;
                r += divisor;
            }
        }
        rem = r;
        return q;
    }

    template <division_output Mode = division_output::quotient, size_t L = limbs>
    static GINT_FORCE_INLINE typename std::enable_if<(L >= 2), Int>::type
    div_large_2(const Int & lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        const limb_type d0 = divisor.storage_.words[0];
        const limb_type d1 = divisor.storage_.words[1];
        const size_t n = Int::used_limbs(lhs);
        if (n <= 2)
        {
            using Narrow = integer<128, unsigned>;
            const auto qr = gint::divmod(Narrow(lhs), Narrow(divisor));
            if (Mode == division_output::both)
                *remainder = Int(qr.remainder);
            return Mode == division_output::remainder ? Int(qr.remainder) : Int(qr.quotient);
        }

        Int quotient;
        const int shift = __builtin_clzll(d1);
        const limb_type v0 = d0 << shift;
        const limb_type v1 = Int::shift_left_pair(d1, d0, shift);
        const limb_type inv = inverse_limb(v1);

        // Normalize one more digit at a time. The residual is a multiple
        // of 2^shift, so the next carry fits in its zero low bits.
        u128 rem = u128(lhs.storage_.words[n - 1]) << shift;
        for (size_t j = n - 1; j-- > 0;)
        {
            const limb_type digit = lhs.storage_.words[j];
            rem |= Int::shift_left_pair(0, digit, shift);
            const limb_type q = div_step_2(digit << shift, rem, v0, v1, inv);
            if (Mode != division_output::remainder)
                quotient.storage_.words[j] = q;
        }
        if (Mode == division_output::both)
            *remainder = Int(rem >> shift);
        return Mode == division_output::remainder ? Int(rem >> shift) : quotient;
    }

    // Safe fallback for a direct test/internal call on a type that cannot have
    // a two-limb divisor. Normal operator dispatch never reaches this overload.
    template <division_output Mode = division_output::quotient, size_t L = limbs>
    static typename std::enable_if<(L < 2), Int>::type div_large_2(const Int & lhs, const Int & divisor, Int * = nullptr) noexcept
    {
        return lhs / divisor;
    }

    template <division_output Mode = division_output::quotient>
    static GINT_NOINLINE Int div_large_3(const Int & lhs, const Int & divisor, Int * remainder = nullptr) noexcept
    {
        return div_large_core<Mode>(lhs, divisor, 3, Int::used_limbs(lhs), remainder);
    }

    static divmod_result<Int> divmod_signed_wide(const Int & dividend, const Int & divisor)
    {
        const __int128 lhs = static_cast<__int128>(dividend);
        const limb_type rhs = divisor.storage_.words[0];
        if (rhs && Int::high_is(divisor.storage_, 0) && Int::high_is(dividend.storage_, limb_type(lhs >> 127), 2))
        {
            using Narrow = integer<128, Signed>;
            const auto result = gint::divmod(Narrow(lhs), Narrow(rhs));
            return {Int(result.quotient), Int(result.remainder)};
        }
        const bool lhs_neg = dividend.storage_.words[limbs - 1] >> 63;
        const bool rhs_neg = divisor.storage_.words[limbs - 1] >> 63;
        const auto result = gint::divmod(magnitude(dividend, lhs_neg), magnitude(divisor, rhs_neg));
        return {restore_sign(result.quotient, lhs_neg != rhs_neg), restore_sign(result.remainder, lhs_neg)};
    }

    static inline divmod_result<Int> large_pair(const Int & dividend, const Int & divisor)
    {
        quotient_limb estimate_q;
        if (estimate(dividend, divisor, estimate_q))
            return {Int(estimate_q), estimate_q ? estimated_remainder(dividend, divisor, estimate_q) : dividend};
        // For a nonzero low word a power of two fits in a single limb.
        // Leave that case to div_small, including after sign conversion.
        if (!divisor.storage_.words[0])
        {
            Int mask;
            const int shift = power_mask(divisor, mask);
            if (shift >= 0)
                return by_power(dividend, divisor, mask, shift);
        }
        if (Int::is_signed)
            return divmod_signed_wide(dividend, divisor);
        Int r;
        const Int q = div_multi<division_output::both>(dividend, divisor, Int::used_limbs(divisor), &r);
        return {q, r};
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & dividend, const Int & divisor)
    {
        if (Bits == 64)
        {
            GINT_DIVZERO_CHECK(divisor.is_zero());
            using Word = typename std::conditional<Int::is_signed, signed_limb_type, limb_type>::type;
            const Word a = static_cast<Word>(dividend.storage_.words[0]);
            const Word b = static_cast<Word>(divisor.storage_.words[0]);
            if (GINT_UNLIKELY(!b || (Int::is_signed && b == Word(-1))))
                return b ? divmod_result<Int>{-dividend, Int()} : divmod_result<Int>{Int(), dividend};
            return {Int(a / b), Int(a % b)};
        }

        // A zero-extended divisor can skip the wide estimate and normalization.
        if (!Int::is_signed && Int::used_limbs(divisor) <= 1)
        {
            const limb_type d = divisor.storage_.words[0];
            if (GINT_UNLIKELY(!d))
            {
                GINT_DIVZERO_CHECK(true);
                return {Int(), dividend};
            }
            const size_t dividend_limbs = Int::used_limbs(dividend);
            if (!dividend_limbs)
                return {Int(), Int()};
            if (dividend_limbs == 1)
            {
                const limb_type a = dividend.storage_.words[0];
                return {Int(a / d), Int(a % d)};
            }
            return small_pair(dividend, d);
        }
        if (!Int::is_signed && dividend.storage_.words[limbs - 1] < divisor.storage_.words[limbs - 1])
            return {Int(), dividend};
        return large_pair(dividend, divisor);
    }

    // On x86 Clang, inlining keeps the known divisor range visible
    // and drops the 32-bit reciprocal path for a full-width divisor.
#if GINT_DETAIL_X86_64_CLANG
    __attribute__((always_inline))
#endif
    static inline divmod_result<Int>
    small_pair(const Int & dividend, limb_type d)
    {
        // At 256 bits GCC can write directly into the result. For wider
        // quotients, avoid clearing all the words before div_small fills them.
        if (Bits > 256)
        {
            Int q(typename Int::uninitialized_tag{});
            const limb_type r = div_small<true>(dividend, d, &q);
            return {q, Int(r)};
        }
        divmod_result<Int> result;
        result.remainder.storage_.words[0] = div_small<true>(dividend, d, &result.quotient);
        return result;
    }
};

template <typename Signed>
struct division_ops<128, Signed>
{
    using Int = integer<128, Signed>;
    using u128 = unsigned __int128;
    using limb_type = typename Int::limb_type;

    struct pair128
    {
        u128 quotient;
        u128 remainder;
    };

    static GINT_FORCE_INLINE pair128 div_or_mod_128_two_limbs_kernel(u128 dividend, u128 divisor, limb_type high) noexcept
    {
        // A truncated divisor gives an upper bound, at most one too
        // high. Use 32 or 64 bits when their truncation error allows it.
        limb_type q;
        if (high >> 48)
            q = uint32_t(dividend >> 96) / uint32_t(high >> 32);
        else if ((high >> 32) || static_cast<limb_type>(divisor) <= high * high)
            q = static_cast<limb_type>(dividend >> 64) / high;
        else
        {
            const int shift = __builtin_clzll(high);
            const limb_type normalized = static_cast<limb_type>((divisor << shift) >> 64);
            const u128 scaled = dividend >> 1;
#if GINT_ARCH_X86_64
            limb_type upper = static_cast<limb_type>(scaled >> 64);
            q = detail::divrem_u128_u64(static_cast<limb_type>(scaled), normalized, upper) >> (63 - shift);
#else
            q = static_cast<limb_type>(scaled / normalized) >> (63 - shift);
#endif
        }
        const u128 r = dividend - q * divisor;
        // The caller has ruled out divisors >= 2^127. A negative
        // residual wraps into the upper half of the unsigned range.
        const bool over = (r >> 127) != 0;
        return {q - over, over ? r + divisor : r};
    }

    static GINT_FORCE_INLINE pair128 div128_reciprocal(u128 dividend, limb_type divisor) noexcept
    {
        u128 r;
        const u128 q = divide_reciprocal<u128>(dividend, divisor, ~u128(0) / divisor, r);
        return {q, r};
    }

    template <division_output Output>
    static GINT_FORCE_INLINE pair128 div128_native(u128 dividend, u128 divisor) noexcept
    {
        if ((Output != division_output::remainder || divisor > UINT32_MAX) && __builtin_constant_p(divisor) && divisor > UINT16_MAX
            && divisor <= UINT64_MAX && (divisor & (divisor - 1)))
            return div128_reciprocal(dividend, limb_type(divisor));
        if (Output == division_output::remainder)
            return {0, dividend % divisor};
        u128 quotient = dividend / divisor;
        if (Output == division_output::both)
        {
#if GINT_DETAIL_AARCH64_GCC && !GINT_DETAIL_CLANG_FRONTEND
            // GCC can turn the multiply-back into a second wide runtime division.
            if (!__builtin_constant_p(divisor))
                __asm__("" : "+r"(quotient));
#endif
            return {quotient, dividend - quotient * divisor};
        }
        return {quotient, 0};
    }

    static GINT_FORCE_INLINE pair128 div128_by_limb(u128 dividend, limb_type divisor) noexcept
    {
        // Compute both outputs so adjacent / and % can share one division.
        if (divisor > UINT32_MAX)
            return div128_native<division_output::both>(dividend, divisor);
        // B = 2^64 = h * divisor + radix, with 1 <= radix <= divisor.
        // Fold the high word, then its carry. Both radix^2 and
        // radix^2 + radix fit in one word even if the divisor divides B.
        const limb_type h = ~limb_type(0) / divisor;
        const limb_type radix = -h * divisor;
        const limb_type lo = limb_type(dividend), hi = limb_type(dividend >> 64);
        const u128 p = u128(hi) * radix + lo;
        const limb_type middle = limb_type(p >> 64);
        const limb_type x = middle * radix + limb_type(p);
        const limb_type carry = x < limb_type(p);
        const limb_type folded = x + (carry ? radix : 0);
        const limb_type estimate = limb_type((u128(folded) * h) >> 64);
        const limb_type r = folded - estimate * divisor;
        const bool step = r >= divisor;
        // (middle + carry) * h can exceed one word for powers of two.
        const u128 q = u128(hi) * h + u128(middle + carry) * h + estimate;
        return {q + step, r - (step ? divisor : 0)};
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

    template <bool SignedDividend>
    static GINT_FORCE_INLINE pair128 div128_power_of_two(u128 lhs, u128 mask, limb_type low, limb_type high, bool rhs_negative) noexcept
    {
        // Exactly one limb contains the set bit.
        const int shift = __builtin_ctzll(low | high) + (low == 0 ? 64 : 0);
        // Bias a negative dividend before shifting toward zero.
        const u128 bias = SignedDividend ? u128(static_cast<__int128>(lhs) >> 127) & mask : 0;
        // The low bits of the biased value give the signed remainder
        // after undoing the same bias, including for exact multiples.
        const u128 biased = lhs + bias;
        const u128 quotient = SignedDividend ? u128(static_cast<__int128>(biased) >> shift) : biased >> shift;
        return {rhs_negative ? -quotient : quotient, (biased & mask) - bias};
    }

    template <division_output Output, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE pair128 div_or_mod_128_dispatch(u128 lhs_bits, u128 rhs_bits)
    {
        constexpr bool WantRemainder = Output == division_output::remainder;
        constexpr bool WantBoth = Output == division_output::both;
        const limb_type rhs_low = static_cast<limb_type>(rhs_bits);
        const limb_type rhs_high = static_cast<limb_type>(rhs_bits >> 64);
        const limb_type lhs_high = static_cast<limb_type>(lhs_bits >> 64);
        // On GCC 8, a const initializer can fold this test before inlining.
        bool known_divisor = WantBoth ? __builtin_constant_p(rhs_bits) : __builtin_constant_p(rhs_low) && __builtin_constant_p(rhs_high);
        if (GINT_UNLIKELY((SmallDivisor ? rhs_low : rhs_low | rhs_high) == 0))
        {
            if (WantRemainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return {0, lhs_bits};
        }

        const bool rhs_neg = SignedDivisor && (rhs_high >> 63);
        const u128 divisor = rhs_neg ? -rhs_bits : rhs_bits;
        const limb_type low = static_cast<limb_type>(divisor);
        const limb_type high = SmallDivisor ? 0 : static_cast<limb_type>(divisor >> 64);
        const limb_type mask_low = low - 1;
        const limb_type mask_high = SmallDivisor ? 0 : high - (low == 0);
        const u128 mask = (u128(mask_high) << 64) | mask_low;
        const bool power_of_two = ((low & mask_low) | (high & mask_high)) == 0;

        // On x86 GCC, restoring the sign once after the shift keeps
        // the signed quotient in registers across divisor classes.
        constexpr bool shift_magnitude = GINT_DETAIL_X86_64_GCC && SignedDividend && !SmallDivisor && Output == division_output::quotient;
        if (!shift_magnitude && !known_divisor && power_of_two)
            return div128_power_of_two<SignedDividend>(lhs_bits, mask, low, high, rhs_neg);
        if (known_divisor)
        {
            // Test the narrow dividend directly so GCC can fold a zero-extended
            // load before it needs to reason about the combined 128-bit value.
            if (high != 0 && !power_of_two && lhs_high == 0)
                return {0, lhs_bits};
            if (!SignedDividend && !SignedDivisor)
            {
                if (WantRemainder)
                    return {0, div128_constant_remainder(lhs_bits, rhs_bits)};
                return div128_native<Output>(lhs_bits, rhs_bits);
            }
            if (power_of_two)
            {
                // A one-word power of two is at most 2^63. Its signed
                // remainder fits in a word even when the dividend does not.
                if (SignedDividend && WantRemainder && !high)
                {
                    const limb_type bias = limb_type(int64_t(lhs_high) >> 63) & mask_low;
                    const limb_type tail = (limb_type(lhs_bits) + bias) & mask_low;
                    return {0, u128(int64_t(tail - bias))};
                }
                return div128_power_of_two<SignedDividend>(lhs_bits, mask, low, high, rhs_neg);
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
                    return {0, u128(negative ? (tail > 0 ? tail - int64_t(low) : tail) : residue)};
                }
                const u128 magnitude = negative ? -lhs_bits : lhs_bits;
                const limb_type tail = static_cast<limb_type>(div128_constant_remainder(magnitude, low));
                return {0, u128(static_cast<int64_t>(negative ? -tail : tail))};
            }
        }
        // Unsigned negation also gives the magnitude of the signed minimum without overflow.
        const bool lhs_neg = SignedDividend && (lhs_high >> 63);
        const u128 dividend = lhs_neg ? -lhs_bits : lhs_bits;
        pair128 result;
        if (shift_magnitude && !known_divisor && power_of_two)
            result = div128_power_of_two<false>(dividend, mask, low, high, false);
        // For a runtime one-word divisor let GCC combine adjacent / and %.
        // Keep the reduction below when the upper half is known to be zero.
        else if (known_divisor || (GINT_DETAIL_X86_64_GCC && !__builtin_constant_p(low >> 32) && !high))
            result = div128_native<Output>(dividend, divisor);
        else if (!high)
            result = div128_by_limb(dividend, low);
        else if (high > limb_type(dividend >> 65))
        {
            const bool fits = dividend >= divisor;
            result = {fits, fits ? dividend - divisor : dividend};
        }
        else
            result = div_or_mod_128_two_limbs_kernel(dividend, divisor, high);

        return {lhs_neg != rhs_neg ? -result.quotient : result.quotient, lhs_neg ? -result.remainder : result.remainder};
    }

    template <bool WantRemainder, bool SignedDividend, bool SignedDivisor, bool SmallDivisor = false>
    static GINT_FORCE_INLINE Int dispatch_scalar(u128 lhs, u128 rhs)
    {
        constexpr auto output = WantRemainder ? division_output::remainder : division_output::quotient;
        const auto pair = div_or_mod_128_dispatch<output, SignedDividend, SignedDivisor, SmallDivisor>(lhs, rhs);
        return Int(WantRemainder ? pair.remainder : pair.quotient);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int scalar_rhs(const Int & lhs, T rhs)
    {
        constexpr bool SignedScalar = detail::is_signed<T>::value;
        constexpr bool SmallDivisor = sizeof(T) <= sizeof(limb_type);
        const u128 divisor = static_cast<u128>(rhs);
        if (SmallDivisor && !Int::is_signed && SignedScalar && static_cast<__int128>(divisor) < 0)
            return dispatch_scalar<WantRemainder, false, false>(lhs.storage_.value_, divisor);
        constexpr bool SignedDivisor = Int::is_signed && SignedScalar;
        return dispatch_scalar<WantRemainder, Int::is_signed, SignedDivisor, SmallDivisor>(lhs.storage_.value_, divisor);
    }

    template <bool Remainder>
    static GINT_FORCE_INLINE Int div_or_mod(const Int & lhs, const Int & rhs)
    {
        return dispatch_scalar<Remainder, Int::is_signed, Int::is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    template <bool WantRemainder, typename T>
    static GINT_FORCE_INLINE Int reverse_scalar(T lhs, const Int & rhs)
    {
        constexpr bool SignedDividend = Int::is_signed && detail::is_signed<T>::value;
        return dispatch_scalar<WantRemainder, SignedDividend, Int::is_signed>(static_cast<u128>(lhs), rhs.storage_.value_);
    }

    static GINT_FORCE_INLINE divmod_result<Int> divmod(const Int & lhs, const Int & rhs)
    {
        const auto pair
            = div_or_mod_128_dispatch<division_output::both, Int::is_signed, Int::is_signed>(lhs.storage_.value_, rhs.storage_.value_);
        return {Int(pair.quotient), Int(pair.remainder)};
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

/// Compute quotient and remainder while sharing the expensive quotient work.
template <size_t Bits, typename Signed>
GINT_FORCE_INLINE divmod_result<integer<Bits, Signed>> divmod(const integer<Bits, Signed> & dividend, const integer<Bits, Signed> & divisor)
{
    return detail::division_ops<Bits, Signed>::divmod(dividend, divisor);
}

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
