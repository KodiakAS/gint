#pragma once

#include "limb_ops.hpp"

// Integer storage, conversions, operators, and common helpers.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

//=== String and stream declarations =========================================
template <size_t Bits, typename Signed>
std::string to_string(const integer<Bits, Signed> & value);

namespace detail
{
template <size_t Bits, typename Signed>
struct division_ops;

template <size_t Bits, typename Signed>
char * write_base(char * end, const integer<Bits, Signed> & value, unsigned base, bool uppercase) noexcept;

struct uninitialized_storage
{
};
struct limb_pack
{
};

template <size_t Bits>
struct integer_storage
{
    using limb_type = uint64_t;
    alignas((GINT_ARCH_AARCH64 || Bits == 64) ? alignof(uint64_t) : 16) uint64_t words[Bits / 64];

    constexpr integer_storage() noexcept
        : words{}
    {
    }
    explicit integer_storage(uninitialized_storage) noexcept { }

    template <typename... Words>
    constexpr integer_storage(limb_pack, Words... values) noexcept
        : words{values...}
    {
    }

    template <typename T>
    constexpr explicit integer_storage(T value) noexcept
        : integer_storage(value, typename make_index_sequence<Bits / 64>::type())
    {
    }

    constexpr uint64_t limb(size_t index) const noexcept { return words[index]; }
    GINT_CONSTEXPR14 void set_limb(size_t index, uint64_t value) noexcept { words[index] = value; }

private:
    template <typename T, size_t... I>
    constexpr integer_storage(T value, index_sequence<I...>) noexcept
        : words{limb_from<T, I>(value)...}
    {
    }

    template <typename T, size_t I>
    static constexpr limb_type limb_from(T v) noexcept
    {
        // Conversion to unsigned __int128 extends the source modulo 2^128.
        // Higher limbs repeat the sign bit of the original scalar.
        return I < 2 ? static_cast<limb_type>(static_cast<unsigned __int128>(v) >> ((I % 2) * 64))
                     : -limb_type(detail::is_signed<T>::value && static_cast<__int128>(v) < 0);
    }
};

template <>
struct integer_storage<128>
{
    using u128 = unsigned __int128;
    u128 value_;

    constexpr integer_storage() noexcept
        : value_(0)
    {
    }
    constexpr explicit integer_storage(u128 value) noexcept
        : value_(value)
    {
    }
    constexpr integer_storage(limb_pack, uint64_t low, uint64_t high) noexcept
        : value_((u128(high) << 64) | low)
    {
    }

    constexpr uint64_t limb(size_t index) const noexcept { return uint64_t(value_ >> (index ? 64 : 0)); }
    GINT_CONSTEXPR14 void set_limb(size_t index, uint64_t value) noexcept
    {
        const unsigned shift = index ? 64 : 0;
        value_ = (value_ & ~(u128(UINT64_MAX) << shift)) | (u128(value) << shift);
    }
};

using native_storage = integer_storage<128>;

// GCC reports mixed floating-point word order explicitly. Clang's little-endian
// AArch64 and x86-64 targets use the same byte order for integers and floats.
#if defined(__FLOAT_WORD_ORDER__)
constexpr bool float_word_order_matches = __FLOAT_WORD_ORDER__ == __BYTE_ORDER__;
#elif GINT_ARCH_AARCH64 || GINT_ARCH_X86_64
constexpr bool float_word_order_matches = __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__;
#else
constexpr bool float_word_order_matches = false;
#endif

template <typename Float>
struct ieee_binary
{
    static constexpr bool binary32 = std::is_same<Float, float>::value;
    using word_type = typename std::conditional<binary32, uint32_t, uint64_t>::type;
    static constexpr int fraction_bits = binary32 ? 23 : 52;
    static constexpr int exponent_bias = binary32 ? 127 : 1023;
    static constexpr int special_exponent = 2 * exponent_bias + 1;
    static constexpr bool enabled = (binary32 || std::is_same<Float, double>::value) && float_word_order_matches
        && std::numeric_limits<Float>::is_iec559 && std::numeric_limits<Float>::radix == 2 && sizeof(Float) == sizeof(word_type)
        && std::numeric_limits<Float>::digits == fraction_bits + 1 && std::numeric_limits<Float>::min_exponent == 2 - exponent_bias
        && std::numeric_limits<Float>::max_exponent == exponent_bias + 1;

    static Float power_of_two(int exponent) noexcept
    {
        const word_type bits = word_type(exponent + exponent_bias) << fraction_bits;
        Float result;
        std::memcpy(&result, &bits, sizeof(bits));
        return result;
    }
    word_type bits;

    explicit ieee_binary(Float value) noexcept { std::memcpy(&bits, &value, sizeof(bits)); }

    bool negative() const noexcept { return bits >> (sizeof(bits) * 8 - 1); }
    bool is_zero() const noexcept { return (bits & (std::numeric_limits<word_type>::max() >> 1)) == 0; }
    word_type fraction() const noexcept { return bits & ((word_type(1) << fraction_bits) - 1); }
    int biased_exponent() const noexcept { return (bits >> fraction_bits) & special_exponent; }
    int significand_shift() const noexcept { return biased_exponent() - exponent_bias - fraction_bits; }
    word_type significand() const noexcept { return fraction() | (word_type(1) << fraction_bits); }

    unsigned __int128 truncated_magnitude(int shift) const noexcept
    {
        using u128 = unsigned __int128;
        if (shift < -fraction_bits || shift >= 128)
            return 0;
        return shift < 0 ? significand() >> -shift : u128(significand()) << shift;
    }
};

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
// These instructions read the current rounding mode even with constant inputs.
template <typename Float>
GINT_FORCE_INLINE Float round_i64_to_binary(int64_t value) noexcept
{
    Float result;
#    if GINT_ARCH_AARCH64
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("scvtf %s0, %x1" : "=w"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("scvtf %d0, %x1" : "=w"(result) : "r"(value) : "memory");
#    else
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("pxor %0, %0\n\tcvtsi2ss{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("pxor %0, %0\n\tcvtsi2sd{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
#    endif
    return result;
}

template <typename Float>
GINT_FORCE_INLINE Float scale_binary(Float value, Float factor) noexcept
{
#    if GINT_ARCH_AARCH64
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("fmul %s0, %s0, %s1" : "+w"(value) : "w"(factor) : "memory");
    else
        __asm__ __volatile__("fmul %d0, %d0, %d1" : "+w"(value) : "w"(factor) : "memory");
#    else
    if (ieee_binary<Float>::binary32)
        __asm__ __volatile__("mulss {%1,%0|%0,%1}" : "+x"(value) : "x"(factor) : "memory");
    else
        __asm__ __volatile__("mulsd {%1,%0|%0,%1}" : "+x"(value) : "x"(factor) : "memory");
#    endif
    return value;
}
#endif
}

template <size_t Bits, typename Signed>
integer<Bits, Signed> from_string(const std::string & text, unsigned base = 0);

template <size_t Bits, typename Signed>
integer<Bits, Signed> from_string(const char * text, unsigned base = 0);

template <typename Int>
Int from_string(const std::string & text, unsigned base = 0);

template <typename Int>
Int from_string(const char * text, unsigned base = 0);

template <size_t Bits, typename Signed>
std::ostream & operator<<(std::ostream & out, const integer<Bits, Signed> & value);

//=== Core integer type ======================================================
template <size_t Bits, typename Signed>
class integer
{
public:
    static constexpr size_t bits = Bits;
    static constexpr size_t limbs = detail::storage_count<Bits>::value;
    using limb_type = uint64_t;
    using signed_limb_type = int64_t;
    using signed_tag = Signed;
    // Constrain Signed to be exactly 'signed' or 'unsigned' tag types.
    static_assert(std::is_same<Signed, signed>::value || std::is_same<Signed, unsigned>::value, "Signed must be 'signed' or 'unsigned'.");
    template <size_t, typename>
    friend class integer;
    friend class std::numeric_limits<integer<Bits, Signed>>;
    friend struct std::hash<integer<Bits, Signed>>;
#ifdef GINT_TEST_ACCESS
    friend struct detail::integer_test_access<Bits, Signed>;
#endif

private:
    template <size_t, typename>
    friend struct detail::division_ops;
    using Division = detail::division_ops<Bits, Signed>;
    using u128 = unsigned __int128;
    using s128 = __int128;
    static constexpr bool is_signed = std::is_same<Signed, signed>::value;
    using native128 = typename std::conditional<is_signed, s128, u128>::type;

    using storage_type = detail::integer_storage<Bits>;
    using native_storage = detail::native_storage;

    // Pass a 1024-bit input by reference to avoid copying it before a variable shift.
    using left_int_lhs = typename std::conditional<limbs <= 8, integer, const integer &>::type;
    using right_int_lhs = typename std::conditional<limbs <= (GINT_GCC_TUNED_PATHS ? 8 : 4), integer, const integer &>::type;
    using right_unsigned_lhs = typename std::conditional<limbs <= 4 && !(limbs == 2 && is_signed), integer, const integer &>::type;

    // The x86-64 wide scalar remainder path reads the existing limbs directly.
    using scalar_mod_dividend = typename std::conditional<GINT_ARCH_X86_64 && (limbs > 2), const integer &, integer>::type;

    using uninitialized_tag = detail::uninitialized_storage;
    template <size_t B = Bits, typename std::enable_if<B != 128, int>::type = 0>
    explicit integer(uninitialized_tag tag) noexcept
        : storage_(tag)
    {
    }
    constexpr explicit integer(const storage_type & storage) noexcept
        : storage_(storage)
    {
    }

    template <bool Subtract, size_t B>
    GINT_FORCE_INLINE
    integer(std::integral_constant<bool, Subtract>, const detail::integer_storage<B> & lhs, limb_type rhs, limb_type extend) noexcept
        : storage_(uninitialized_tag{})
    {
        detail::scalar_add_sub_runtime<B / 64, Subtract>(storage_.words, lhs.words, rhs, extend);
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    scalar_add_sub(const detail::integer_storage<B> & lhs, limb_type rhs, limb_type extend = 0) noexcept
    {
        if (B == 64)
            return integer(Subtract ? lhs.words[0] - rhs : lhs.words[0] + rhs);
        if (!detail::use_constexpr_limb_path(lhs.words[0]))
            return integer(std::integral_constant<bool, Subtract>{}, lhs, rhs, extend);
        integer<B, Signed> result;
        if (extend)
            detail::scalar_add_sub_loop<B / 64, !Subtract>(result.storage_.words, lhs.words, -rhs);
        else
            detail::scalar_add_sub_loop<B / 64, Subtract>(result.storage_.words, lhs.words, rhs);
        return result;
    }

    template <bool Subtract>
    static constexpr integer scalar_add_sub(const native_storage & lhs, limb_type rhs, limb_type = 0) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs : lhs.value_ + rhs);
    }

    template <bool Subtract>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & assign_limb(limb_type rhs) noexcept
    {
        auto & words = storage_.words;
        // Delay the branch until carry or borrow escapes the low 128 bits.
        const u128 low = (u128(words[1]) << 64) | words[0];
        const u128 updated = Subtract ? low - rhs : low + rhs;
        detail::store_u128(words, updated);
        if (GINT_UNLIKELY(Subtract ? low < rhs : updated < rhs))
        {
            for (size_t i = 2; i < limbs; ++i)
            {
                if (Subtract ? words[i]-- != 0 : ++words[i] != 0)
                    break;
            }
        }
        return *this;
    }

    template <typename T>
    struct is_limb_scalar
        : std::integral_constant<bool, detail::is_integral<T>::value && !std::is_same<T, bool>::value && sizeof(T) <= sizeof(limb_type)>
    {
    };

    template <size_t I, size_t OtherBits, typename OtherSigned>
    static constexpr limb_type limb_from_integer(const integer<OtherBits, OtherSigned> & other) noexcept
    {
        return I < other.limbs                                                ? other.storage_.limb(I)
            : other.is_signed && (other.storage_.limb(other.limbs - 1) >> 63) ? ~limb_type(0)
                                                                              : limb_type(0);
    }

public:
    // Constructors
    constexpr integer() noexcept = default;
    constexpr integer(const integer &) noexcept = default;
    constexpr integer(integer &&) noexcept = default;

    template <typename OtherSigned>
    constexpr explicit integer(const integer<Bits, OtherSigned> & other) noexcept
        : storage_(other.storage_)
    {
    }

    template <size_t OtherBits, typename OtherSigned, typename std::enable_if<OtherBits != Bits, int>::type = 0>
    constexpr explicit integer(const integer<OtherBits, OtherSigned> & other) noexcept
        : integer(other, typename detail::make_index_sequence<limbs>::type())
    {
    }

    // Assignment operators
    GINT_CONSTEXPR14 integer & operator=(const integer &) noexcept = default;
    GINT_CONSTEXPR14 integer & operator=(integer &&) noexcept = default;

    template <
        size_t OtherBits,
        typename OtherSigned,
        typename std::enable_if<!(OtherBits == Bits && std::is_same<OtherSigned, Signed>::value), int>::type = 0>
    GINT_CONSTEXPR14 integer & operator=(const integer<OtherBits, OtherSigned> & other) noexcept
    {
        return *this = integer(other);
    }

    template <typename T, detail::enable_integral<T> = 0>
    constexpr integer(T value) noexcept
        : storage_(value)
    {
    }

    template <typename T, detail::enable_float<T> = 0>
    integer(T v) noexcept
    {
        assign_float(v);
    }

    explicit integer(const std::string & text)
        : integer(from_string<Bits, Signed>(text))
    {
    }

    explicit integer(const char * text)
        : integer(from_string<Bits, Signed>(text))
    {
    }

private:
    template <size_t OtherBits, typename OtherSigned, size_t... I>
    constexpr integer(const integer<OtherBits, OtherSigned> & other, detail::index_sequence<I...>) noexcept
        : storage_(detail::limb_pack{}, limb_from_integer<I>(other)...)
    {
    }

    template <bool Min, size_t... I>
    static constexpr integer numeric_limit(detail::index_sequence<I...>) noexcept
    {
        return integer(storage_type(
            detail::limb_pack{},
            ((Min ? limb_type(0) : ~limb_type(0)) ^ (is_signed && I + 1 == limbs ? limb_type(1) << 63 : limb_type(0)))...));
    }

    static constexpr integer numeric_min() noexcept { return numeric_limit<true>(typename detail::make_index_sequence<limbs>::type()); }

    static constexpr integer numeric_max() noexcept { return numeric_limit<false>(typename detail::make_index_sequence<limbs>::type()); }

    template <typename T>
    static constexpr T integral_cast(const native_storage & storage) noexcept
    {
        return static_cast<T>(storage.value_);
    }

    template <typename T, size_t B>
    static GINT_CONSTEXPR14 T integral_cast(const detail::integer_storage<B> & storage) noexcept
    {
        const limb_type low = storage.limb(0);
        if (sizeof(T) <= sizeof(low))
            return static_cast<T>(low);
        // Only native 128-bit targets need more than the low limb.
        if (B == 64)
            return is_signed ? static_cast<T>(signed_limb_type(low)) : static_cast<T>(low);
        return static_cast<T>((u128(storage.limb(1)) << 64) | low);
    }

public:
    // Assignment operators
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 integer & operator=(T v) noexcept
    {
        return *this = integer(v);
    }

    template <typename T, detail::enable_float<T> = 0>
    integer & operator=(T v) noexcept
    {
        assign_float(v);
        return *this;
    }

    integer & operator=(const std::string & text) { return *this = from_string<Bits, Signed>(text); }

    integer & operator=(const char * text) { return *this = from_string<Bits, Signed>(text); }

    // Conversion operators
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 explicit operator T() const noexcept
    {
        return integral_cast<T>(storage_);
    }

    explicit operator long double() const noexcept { return to_binary_float<long double>(); }

    GINT_FORCE_INLINE explicit operator double() const noexcept { return to_binary_float<double>(); }

    explicit operator float() const noexcept { return to_binary_float<float>(); }

    GINT_CONSTEXPR14 explicit operator bool() const noexcept { return !is_zero(); }

    // Arithmetic assignment operators
    // Keep the scalar overloads as hidden friends so that taking the
    // address of the member operator remains unambiguous.
    template <typename T, typename std::enable_if<(Bits >= 256) && is_limb_scalar<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator+=(integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && Bits == 1024)
            return lhs.assign_limb<false>(rhs);
        return lhs = lhs + rhs;
    }

    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator+=(const integer & rhs) noexcept
    {
        if (Bits >= 512 && __builtin_constant_p(&rhs == this) && &rhs == this)
            return *this <<= 1;
        add_sub_assign<false>(storage_, rhs.storage_);
        return *this;
    }

    template <typename T, typename std::enable_if<(Bits >= 256) && is_limb_scalar<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator-=(integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && Bits == 1024)
            return lhs.assign_limb<true>(rhs);
        return lhs = lhs - rhs;
    }

    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator-=(const integer & rhs) noexcept
    {
        if (Bits >= 512 && __builtin_constant_p(&rhs == this) && &rhs == this)
            return *this = integer();
        add_sub_assign<true>(storage_, rhs.storage_);
        return *this;
    }

    GINT_FORCE_INLINE integer & operator*=(const integer & rhs) noexcept { return *this = *this * rhs; }

    template <typename T, typename std::enable_if<is_limb_scalar<T>::value, int>::type = 0>
    GINT_FORCE_INLINE integer & operator*=(T rhs) noexcept
    {
        multiply_limb_scalar(storage_, rhs);
        return *this;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(const integer & rhs) { return *this = *this / rhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(T rhs)
    {
        return *this = *this / rhs;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(const integer & rhs) { return *this = *this % rhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(T rhs)
    {
        return *this = *this % rhs;
    }

    // Bitwise assignment operators
    GINT_CONSTEXPR14 integer & operator&=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_and>(rhs); }

    GINT_CONSTEXPR14 integer & operator|=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_or>(rhs); }

    GINT_CONSTEXPR14 integer & operator^=(const integer & rhs) noexcept { return bitwise_assign<detail::bitwise_op::bit_xor>(rhs); }

    // Shift operators
    // Notes:
    // - Non-positive shift amounts are a no-op by design (avoids UB).
    // - Right shift is arithmetic for signed integers (sign-propagating),
    //   and logical (zero-fill) for unsigned.
    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator<<=(T n) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ < 9
        // GCC 8 can reload adjacent scalar stores as a single vector.
        // Keep the source intact until all shifted words are ready.
        if (Bits >= 512)
            return *this = shift_integral_value<false>(*this, n);
#endif
        shift_to<false>(storage_, storage_, n);
        return *this;
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator>>=(T n) noexcept
    {
        shift_to<true>(storage_, storage_, n);
        return *this;
    }

private:
    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_to(native_storage & dst, const native_storage & src, T n) noexcept
    {
        dst.value_ = shift_native<Right>(src.value_, n);
    }

    template <size_t B>
    static constexpr limb_type shift_source(const detail::integer_storage<B> & src, size_t i, limb_type fill) noexcept
    {
        return i < limbs ? src.words[i] : fill;
    }

    template <bool Right, size_t B, size_t... I>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE detail::integer_storage<B>
    shift_expanded(const detail::integer_storage<B> & src, unsigned n, limb_type fill, detail::index_sequence<I...>) noexcept
    {
        const size_t offset = n / 64;
        const unsigned bits = n % 64;
        // Unsigned subtraction maps words below the low end outside the array.
        return {
            detail::limb_pack{},
            (Right ? shift_right_pair_wide(shift_source(src, I + offset, fill), shift_source(src, I + offset + 1, fill), bits)
                   : shift_left_pair(shift_source(src, I - offset, 0), shift_source(src, I - offset - 1, 0), bits))...};
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_to(detail::integer_storage<B> & dst, const detail::integer_storage<B> & src, T n) noexcept
    {
        const limb_type fill = Right ? right_shift_fill(src) : 0;
        if (GINT_UNLIKELY(shift_amount_reaches_width(n)))
        {
            if (detail::is_signed<T>::value && s128(n) < 0)
                dst = src;
            else
                fill_storage(dst, fill);
            return;
        }
        // GCC 4.8 otherwise keeps a range check in each iteration of a wide variable shift.
        constexpr bool expand_variable = GINT_DETAIL_X86_64_GCC && !GINT_DETAIL_CLANG_FRONTEND && __GNUC__ < 5;
        if (B >= 512 && (expand_variable || (__builtin_constant_p(n) && n % 64 == 0)))
        {
            dst = shift_expanded<Right>(src, static_cast<unsigned>(n), fill, typename detail::make_index_sequence<limbs>::type{});
            return;
        }
        shift_array<Right>(dst, src, static_cast<unsigned>(n), fill);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 void
    shift_array(detail::integer_storage<64> & storage, const detail::integer_storage<64> & src, unsigned n, limb_type) noexcept
    {
        if (!Right)
            storage.words[0] = src.words[0] << n;
        else if (is_signed)
            storage.words[0] = limb_type(signed_limb_type(src.words[0]) >> n);
        else
            storage.words[0] = src.words[0] >> n;
    }

    template <bool Right, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_array(detail::integer_storage<B> & storage, const detail::integer_storage<B> & src, unsigned n, limb_type fill) noexcept
    {
        const size_t offset = n / 64;
        const unsigned s = n % 64;
        const size_t count = limbs - offset;
        // Reuse the next source word on long right shifts. For other
        // 1024-bit shifts, bound the Clang loop to avoid 16 range tests.
        constexpr bool carry_word = GINT_DETAIL_AARCH64_CLANG && Right && limbs > 8;
        const size_t end = GINT_DETAIL_CLANG_TUNED_POLICY && limbs > 8 && !carry_word ? count : limbs;
        limb_type previous = carry_word ? src.words[offset] : 0;
        for (size_t i = 0; i < end; ++i)
        {
            const size_t j = Right ? i : limbs - 1 - i;
            if (i < count)
            {
                const size_t pos = Right ? offset + i : count - 1 - i;
                const limb_type cur = carry_word ? previous : src.words[pos];
                const limb_type next = i + 1 < count ? src.words[Right ? pos + 1 : pos - 1] : fill;
                if (GINT_DETAIL_X86_64_CLANG)
                {
                    const u128 pair = Right ? (u128(next) << 64) | cur : (u128(cur) << 64) | next;
                    storage.words[j] = Right ? limb_type(pair >> s) : limb_type((pair << s) >> 64);
                }
                else
                    storage.words[j] = Right ? shift_right_pair_wide(cur, next, s) : shift_left_pair(cur, next, s);
                previous = next;
            }
            else
                storage.words[j] = fill;
        }
        for (size_t i = end; i < limbs; ++i)
            storage.words[Right ? i : limbs - 1 - i] = fill;
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_array(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_256_right(storage, src, n, fill);
        else
            shift_256_left(storage, src, n);
    }

    static constexpr limb_type shift_right_pair_wide(limb_type lo, limb_type hi, unsigned n) noexcept
    {
        return (lo >> n) | ((hi << 1) << (63 - n));
    }

    static constexpr limb_type shift_left_pair(limb_type hi, limb_type lo, unsigned n) noexcept
    {
        // Split the carry shift so n == 0 never shifts a 64-bit word by 64.
        return (hi << n) | ((lo >> 1) >> (63 - n));
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_left(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n) noexcept
    {
        const limb_type a = src.words[0], b = src.words[1], c = src.words[2], d = src.words[3];
        const unsigned s = n % 64;
        const limb_type lo = a << s;
        switch (n / 64)
        {
            case 0:
                storage = {detail::limb_pack{}, lo, shift_left_pair(b, a, s), shift_left_pair(c, b, s), shift_left_pair(d, c, s)};
                break;
            case 1:
                storage = {detail::limb_pack{}, 0u, lo, shift_left_pair(b, a, s), shift_left_pair(c, b, s)};
                break;
            case 2:
                storage = {detail::limb_pack{}, 0u, 0u, lo, shift_left_pair(b, a, s)};
                break;
            default:
                storage = {detail::limb_pack{}, 0u, 0u, 0u, lo};
                break;
        }
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_right(detail::integer_storage<256> & storage, const detail::integer_storage<256> & src, unsigned n, limb_type fill) noexcept
    {
        const limb_type a = src.words[0], b = src.words[1], c = src.words[2], d = src.words[3];
        const unsigned s = n % 64;
        const limb_type top = shift_right_pair_wide(d, fill, s);
        switch (n / 64)
        {
            case 0:
                storage
                    = {detail::limb_pack{},
                       shift_right_pair_wide(a, b, s),
                       shift_right_pair_wide(b, c, s),
                       shift_right_pair_wide(c, d, s),
                       top};
                break;
            case 1:
                storage = {detail::limb_pack{}, shift_right_pair_wide(b, c, s), shift_right_pair_wide(c, d, s), top, fill};
                break;
            case 2:
                storage = {detail::limb_pack{}, shift_right_pair_wide(c, d, s), top, fill, fill};
                break;
            default:
                storage = {detail::limb_pack{}, top, fill, fill, fill};
                break;
        }
    }

    template <typename T>
    static constexpr bool shift_amount_reaches_width(T n) noexcept
    {
        using distance_type = typename std::conditional<(sizeof(T) > sizeof(size_t)), unsigned __int128, size_t>::type;
        return static_cast<distance_type>(n) >= Bits;
    }

    template <detail::bitwise_op Op, typename Word>
    static constexpr Word bitwise(Word lhs, Word rhs) noexcept
    {
        return Op == detail::bitwise_op::bit_not ? ~lhs
            : Op == detail::bitwise_op::bit_and  ? lhs & rhs
            : Op == detail::bitwise_op::bit_or   ? lhs | rhs
                                                 : lhs ^ rhs;
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 bitwise_native(u128 lhs, u128 rhs) noexcept
    {
#if (!GINT_ARCH_AARCH64 || defined(__ARM_NEON)) && (!GINT_ARCH_X86_64 || defined(__SSE2__))
        if (!detail::use_constexpr_limb_path(static_cast<uint64_t>(lhs)))
        {
            using lanes = limb_type __attribute__((vector_size(16)));
            // Give GCC the two source words separately. A vector cast of a
            // sign-extended scalar can cause a store followed by a partial reload.
            return u128(bitwise<Op>(lanes(lhs), lanes{uint64_t(rhs), uint64_t(rhs >> 64)}));
        }
#endif
        return bitwise<Op>(lhs, rhs);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    bitwise_to(native_storage & dst, const native_storage & lhs, const native_storage & rhs) noexcept
    {
        dst.value_ = bitwise_native<Op>(lhs.value_, rhs.value_);
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    bitwise_to(detail::integer_storage<B> & dst, const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
            dst.words[i] = bitwise<Op>(lhs.words[i], rhs.words[i]);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer bitwise_value(const storage_type & lhs, const storage_type & rhs) noexcept
    {
        integer result;
        bitwise_to<Op>(result.storage_, lhs, rhs);
        return result;
    }

    template <detail::bitwise_op Op>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & bitwise_assign(const integer & rhs) noexcept
    {
        // A separate result helps GCC vectorize long OR and XOR chains.
        if (limbs > 4 && Op != detail::bitwise_op::bit_and)
            return *this = bitwise_value<Op>(storage_, rhs.storage_);
        bitwise_to<Op>(storage_, storage_, rhs.storage_);
        return *this;
    }

    template <size_t B>
    static constexpr limb_type right_shift_fill(const detail::integer_storage<B> & storage) noexcept
    {
        return is_signed && (storage.limb(B / 64 - 1) >> 63) ? ~limb_type(0) : limb_type(0);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 void fill_storage(detail::integer_storage<B> & storage, limb_type fill) noexcept
    {
        for (auto & word : storage.words)
            word = fill;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 shift_native(u128 value, T n) noexcept
    {
        const T count = detail::is_signed<T>::value && s128(n) < 0 ? T(0) : n;
        if (GINT_UNLIKELY(shift_amount_reaches_width(count)))
            return Right && is_signed ? u128(s128(value) >> 127) : 0;
        return !Right ? value << count : is_signed ? u128(s128(value) >> count) : value >> count;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_integral_value(const integer & lhs, T n) noexcept
    {
        // Let Clang construct 1024-bit results in place. A separate
        // storage object avoids an extra copy on GCC variable shifts.
        if (GINT_DETAIL_CLANG_TUNED_POLICY && limbs > 8)
        {
            integer value;
            shift_to<Right>(value.storage_, lhs.storage_, n);
            return value;
        }
        // For constant counts on AArch64 GCC, starting from the input
        // helps it fold batched whole-word shifts into limb selections.
        storage_type result = GINT_DETAIL_AARCH64_GCC && __builtin_constant_p(n) ? lhs.storage_ : storage_type();
        shift_to<Right>(result, lhs.storage_, n);
        return integer(result);
    }

public:
    // Increment and decrement
    GINT_CONSTEXPR14 integer & operator++() noexcept
    {
        if (GINT_ARCH_AARCH64 && Bits == 1024)
            return *this += limb_type(1);
        return *this = *this + limb_type(1);
    }

    GINT_CONSTEXPR14 integer operator++(int) noexcept
    {
        integer old = *this;
        ++*this;
        return old;
    }

    GINT_CONSTEXPR14 integer & operator--() noexcept
    {
        if (GINT_ARCH_AARCH64 && Bits == 1024)
            return *this -= limb_type(1);
        return *this = *this - limb_type(1);
    }

    GINT_CONSTEXPR14 integer operator--(int) noexcept
    {
        integer old = *this;
        --*this;
        return old;
    }

    // Friend operators
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<false>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<false>(lhs.storage_, rhs);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(limb_type lhs, const integer & rhs) noexcept { return rhs + lhs; }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator+(const integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return lhs + limb_type(rhs);
        if (is_limb_scalar<T>::value && Bits >= 256 && GINT_DETAIL_GCC_TUNED_POLICY)
            return scalar_add_sub<false>(lhs.storage_, limb_type(rhs), -limb_type(signed_limb_type(rhs) < 0));
        return lhs + integer(rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator+(T lhs, const integer & rhs) noexcept
    {
        return rhs + lhs;
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<true>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<true>(lhs.storage_, rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator-(const integer & lhs, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return lhs - limb_type(rhs);
        if (is_limb_scalar<T>::value && Bits >= 256 && GINT_DETAIL_GCC_TUNED_POLICY)
            return scalar_add_sub<true>(lhs.storage_, limb_type(rhs), -limb_type(signed_limb_type(rhs) < 0));
        return lhs - integer(rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 integer operator-(T lhs, const integer & rhs) noexcept
    {
        return subtract_from(lhs, rhs, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_and>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, T rhs) noexcept
    {
        return and_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator&(T lhs, const integer & rhs) noexcept
    {
        return rhs & lhs;
    }

    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_or>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, T rhs) noexcept
    {
        return lhs | integer(rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator|(T lhs, const integer & rhs) noexcept
    {
        return rhs | lhs;
    }

    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_xor>(lhs.storage_, rhs.storage_);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, T rhs) noexcept
    {
        return lhs ^ integer(rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend integer operator^(T lhs, const integer & rhs) noexcept
    {
        return rhs ^ lhs;
    }


    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(left_int_lhs lhs, int n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(right_int_lhs lhs, int n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(right_unsigned_lhs lhs, unsigned n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 4 && !std::is_same<size_t, unsigned>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(const integer & lhs, size_t n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator<<(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<false>(lhs, n);
    }

    template <typename T, detail::enable_integral<T> = 0>
    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator>>(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<true>(lhs, n);
    }

    // Multiplication is left non-constexpr due to helper internals
    friend GINT_FORCE_INLINE integer operator*(const integer & lhs, const integer & rhs) noexcept
    {
        return multiply_value(lhs.storage_, rhs.storage_);
    }

    friend integer operator*(integer lhs, limb_type rhs) noexcept
    {
        lhs *= rhs;
        return lhs;
    }

    friend integer operator*(limb_type lhs, integer rhs) noexcept { return rhs * lhs; }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_FORCE_INLINE integer operator*(integer lhs, T rhs) noexcept
    {
        if (!is_limb_scalar<T>::value)
            return lhs * integer(rhs);
        lhs *= rhs;
        return lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend integer operator*(integer lhs, T rhs) noexcept
    {
        lhs *= integer(rhs);
        return lhs;
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, const integer & rhs)
    {
        return Division::template div_or_mod<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, limb_type rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, signed_limb_type rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(integer lhs, const integer & rhs)
    {
        return Division::template div_or_mod<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(limb_type lhs, integer rhs) { return scalar_lhs<false>(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, limb_type rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, signed_limb_type rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(limb_type lhs, integer rhs) { return scalar_lhs<true>(lhs, rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(integer lhs, T rhs)
    {
        return Division::template scalar_rhs<false>(lhs, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(T lhs, integer rhs)
    {
        return scalar_lhs<false>(lhs, rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<false>(rhs))
            return integer(); // finite / ±inf -> 0
        integer div(rhs);
        GINT_DIVZERO_CHECK(div.is_zero());
        return lhs / div;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<false>(lhs))
            GINT_THROW(std::domain_error("infinite dividend"));
        GINT_DIVZERO_CHECK(rhs.is_zero());
        return integer(lhs) / rhs;
    } // LCOV_EXCL_LINE

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(scalar_mod_dividend lhs, T rhs)
    {
        return Division::template scalar_rhs<true>(lhs, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(T lhs, integer rhs)
    {
        return scalar_lhs<true>(lhs, rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<true>(rhs))
            return lhs; // finite % ±inf -> lhs
        integer div(rhs);
        GINT_MODZERO_CHECK(div.is_zero());
        return lhs % div;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<true>(lhs))
            GINT_THROW(std::domain_error("infinite dividend in modulo"));
        return integer(lhs) % rhs;
    } // LCOV_EXCL_LINE

    // Keep GCC from emitting a call for each wide comparison.
#if !GINT_DETAIL_CLANG_FRONTEND
    GINT_FORCE_INLINE
#endif
    friend constexpr bool operator==(const integer & lhs, const integer & rhs) noexcept
    {
        return equal_storage(lhs.storage_, rhs.storage_);
    }

    friend constexpr bool operator!=(const integer & lhs, const integer & rhs) noexcept { return !(lhs == rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend constexpr bool operator==(const integer & lhs, T rhs) noexcept
    {
        return equal_scalar(lhs.storage_, rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend constexpr bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator==(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::equal;
    }

    GINT_CONSTEXPR14 friend bool operator<(const integer & lhs, const integer & rhs) noexcept
    {
        return less_storage(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend bool operator>(const integer & lhs, const integer & rhs) noexcept { return rhs < lhs; }

    GINT_CONSTEXPR14 friend bool operator<=(const integer & lhs, const integer & rhs) noexcept { return !(rhs < lhs); }

    GINT_CONSTEXPR14 friend bool operator>=(const integer & lhs, const integer & rhs) noexcept { return !(lhs < rhs); }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<(const integer & lhs, T rhs) noexcept
    {
        return less_scalar<false>(lhs, lhs.storage_, rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<(T lhs, const integer & rhs) noexcept
    {
        return less_scalar<true>(rhs, rhs.storage_, lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>(const integer & lhs, T rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, detail::enable_scalar<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<=(const integer & lhs, T rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, detail::enable_integral<T> = 0>
    friend GINT_CONSTEXPR14 bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, detail::enable_float<T> = 0>
    friend GINT_FORCE_INLINE bool operator<(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::less;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<(T lhs, const integer & rhs) noexcept
    {
        return rhs > lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::greater;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::less || order == float_order::equal;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return rhs >= lhs;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::greater || order == float_order::equal;
    }

    template <typename T, detail::enable_float<T> = 0>
    friend bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return rhs <= lhs;
    }

    GINT_CONSTEXPR14 friend integer operator~(integer v) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_not>(v.storage_, v.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & v) noexcept { return negate(v.storage_); }

    GINT_CONSTEXPR14 friend integer operator+(const integer & v) noexcept { return v; }

    template <size_t OtherBits, typename OtherSigned>
    friend divmod_result<integer<OtherBits, OtherSigned>>
    divmod(const integer<OtherBits, OtherSigned> &, const integer<OtherBits, OtherSigned> &);

    friend char * detail::write_base<>(char * end, const integer & v, unsigned base, bool uppercase) noexcept;
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> from_string(const std::string & text, unsigned base);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_string_range(const char * begin, const char * end, unsigned base);
    template <unsigned BitsPerDigit, size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_power_of_two_range(const char * begin, const char * end, bool negative);

private:
    template <typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(native_storage & storage, T rhs) noexcept
    {
        storage.value_ *= static_cast<u128>(rhs);
    }

    template <size_t B, typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, T rhs) noexcept
    {
        if (limbs == 1)
        {
            storage.words[0] *= limb_type(rhs);
            return;
        }
        const bool negative = std::is_signed<T>::value && int64_t(rhs) < 0;
        const limb_type mask = negative ? ~limb_type(0) : 0;
        const limb_type magnitude = negative ? -limb_type(rhs) : limb_type(rhs);
        // For a negative factor, (-x)*m == (~x)*m + m modulo 2^Bits.
        const limb_type carry = mask & magnitude;
        if (std::is_signed<T>::value && limbs > 4)
        {
            const u128 product = u128(storage.words[0] ^ mask) * magnitude + carry;
            const limb_type next = limb_type(product >> 64);
            // Check both ends of the extension first. This leaves an even
            // number of words for the reduction, starting at word two.
            if (storage.words[1] == 0 && storage.words[limbs - 1] == 0 && detail::fits_u128<limbs - 1>(storage.words))
            {
                // The product fits in a signed double word. For -m the
                // complement above contributed one extra 2^64 * m.
                const limb_type high = next - carry;
                storage.words[0] = limb_type(product);
                storage.words[1] = high;
                if (high >> 63)
                    for (size_t i = 2; i < limbs; ++i)
                        storage.words[i] = ~limb_type(0);
                return;
            }
            if (limbs > 8)
            {
                storage.words[0] = limb_type(product);
                return detail::mul_limbs_by_limb_result<limbs - 1>(storage.words + 1, storage.words + 1, magnitude, mask, next);
            }
        }
        // On AArch64 Clang, keep the sign mask out of the carry chain
        // for long in-place products with a nonnegative multiplier.
        if (GINT_DETAIL_AARCH64_CLANG && limbs > 4 && !negative)
            return detail::mul_limbs_by_limb_result<limbs>(storage.words, storage.words, limb_type(rhs));
        detail::mul_limbs_by_limb_result<limbs>(storage.words, storage.words, magnitude, mask, carry);
    }

    static GINT_FORCE_INLINE void mul_add_limb(native_storage & storage, limb_type multiplier, limb_type addend, size_t &) noexcept
    {
        storage.value_ = storage.value_ * multiplier + addend;
    }

    template <size_t B>
    static GINT_FORCE_INLINE void
    mul_add_limb(detail::integer_storage<B> & storage, limb_type multiplier, limb_type addend, size_t & used) noexcept
    {
        // Limbs at and above used are zero. At full width, discard carry.
        u128 carry = addend;
        for (size_t i = 0; i < used; ++i)
        {
            const u128 product = u128(storage.words[i]) * multiplier + carry;
            storage.words[i] = static_cast<limb_type>(product);
            carry = product >> 64;
        }
        if (carry && used < limbs)
            storage.words[used++] = static_cast<limb_type>(carry);
    }

    static integer parse_decimal_range(const char * begin, const char * end, bool negative);
    static integer parse_multiply_add_range(const char * begin, const char * end, unsigned base, bool negative);

    template <typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return integer(lhs.value_ & static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer & lhs, const detail::integer_storage<B> &, T rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
            return integer(lhs.storage_.words[0] & limb_type(rhs));
        return lhs & integer(rhs);
    }

    template <typename T>
    static GINT_CONSTEXPR14 integer subtract_from(T lhs, const integer &, const native_storage & rhs) noexcept
    {
        if (detail::is_unsigned<T>::value && sizeof(T) <= sizeof(limb_type))
        {
            const limb_type low = static_cast<limb_type>(lhs);
            return integer(native_storage(detail::limb_pack{}, low - rhs.limb(0), limb_type(0) - rhs.limb(1) - (low < rhs.limb(0))));
        }
        return integer(integer(lhs).storage_.value_ - rhs.value_);
    }

    template <typename T, size_t B>
    static GINT_CONSTEXPR14 integer subtract_from(T lhs, const integer & rhs, const detail::integer_storage<B> &) noexcept
    {
        return integer(lhs) - rhs;
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    add_sub_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        detail::add_sub_limbs<limbs, Subtract>(lhs.words, lhs.words, rhs.words);
    }

    template <bool Subtract>
    static GINT_CONSTEXPR14 void add_sub_assign(native_storage & lhs, const native_storage & rhs) noexcept
    {
        lhs.value_ = Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_;
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    add_sub_copy(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result;
        detail::add_sub_limbs<limbs, Subtract>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Subtract>
    static constexpr integer add_sub_copy(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_);
    }

    static GINT_FORCE_INLINE integer multiply_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(lhs.value_ * rhs.value_);
    }

    template <size_t B>
    static GINT_FORCE_INLINE integer multiply_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result(uninitialized_tag{});
        detail::mul_limbs_result<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 integer negate(const detail::integer_storage<B> & storage) noexcept
    {
        integer<B, Signed> result(storage);
        negate_in_place(result.storage_);
        return result;
    }

    static constexpr integer negate(const native_storage & storage) noexcept { return integer(-storage.value_); }

#if GINT_DETAIL_AARCH64_GCC && GINT_ENABLE_AARCH64_LIMB_ASM && !GINT_DETAIL_CLANG_FRONTEND
    static GINT_FORCE_INLINE bool equal_native(native_storage lhs, native_storage rhs) noexcept
    {
        // A register pair lets GCC load both words of each operand together.
        __asm__("" : "+r"(lhs.value_), "+r"(rhs.value_));
        return unsigned(lhs.limb(0) == rhs.limb(0)) & unsigned(lhs.limb(1) == rhs.limb(1));
    }
#endif

    static constexpr GINT_FORCE_INLINE bool equal_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if defined(__clang__) && GINT_CLANG_TUNED_PATHS && GINT_DETAIL_HAS_BUILTIN(__builtin_bit_cast) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        // Expose two scalar loads to Clang while keeping the native 128-bit layout.
        using Words = limb_type[2];
        return ((lhs.limb(0) ^ __builtin_bit_cast(Words, rhs.value_)[0]) | (lhs.limb(1) ^ __builtin_bit_cast(Words, rhs.value_)[1])) == 0;
#elif GINT_DETAIL_AARCH64_GCC && GINT_ENABLE_AARCH64_LIMB_ASM && !GINT_DETAIL_CLANG_FRONTEND
        return (__builtin_constant_p(lhs.value_) | __builtin_constant_p(rhs.value_)) ? lhs.value_ == rhs.value_ : equal_native(lhs, rhs);
#else
        // Let AArch64 use CCMP without branching on the low word.
        return GINT_ARCH_AARCH64 ? unsigned(lhs.limb(0) == rhs.limb(0)) & unsigned(lhs.limb(1) == rhs.limb(1)) : lhs.value_ == rhs.value_;
#endif
    }

#if (GINT_ARCH_X86_64 && defined(__SSE2__)) || (GINT_ARCH_AARCH64 && defined(__ARM_NEON))
    template <size_t B>
    static GINT_FORCE_INLINE bool equal_groups(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        constexpr size_t n = B / 64;
        if (B >= 512 && lhs.words[n - 1] != rhs.words[n - 1])
            return false;
#    if GINT_ARCH_X86_64
        // Include both ends to keep all vector loads aligned.
        constexpr size_t pairs = (n + 1) / 2;
        __m128i a[pairs], b[pairs];
        __builtin_memcpy(a, __builtin_assume_aligned(lhs.words, 16), sizeof(lhs.words));
        __builtin_memcpy(b, __builtin_assume_aligned(rhs.words, 16), sizeof(rhs.words));
        __m128i matches = _mm_cmpeq_epi32(a[0], b[0]);
        for (size_t i = 1; i < pairs; ++i)
            matches = _mm_and_si128(matches, _mm_cmpeq_epi32(a[i], b[i]));
        return _mm_movemask_epi8(matches) == 0xffff;
#    else
        using lanes = limb_type __attribute__((vector_size(16)));
        lanes diff = {};
        for (size_t i = B >= 512 ? 1 : 0; i + 1 < n; i += 2)
        {
            lanes a, b;
            __builtin_memcpy(&a, lhs.words + i, sizeof(a));
            __builtin_memcpy(&b, rhs.words + i, sizeof(b));
            diff |= a ^ b;
        }
        return (diff[0] | diff[1]) == 0;
#    endif
    }
#endif

    template <size_t B>
    static constexpr GINT_FORCE_INLINE bool
    equal_words(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        using Interior = detail::limb_difference<B / 64 - 1, (B >= 512 ? 1 : 0)>;
        return lhs.words[B / 64 - 1] == rhs.words[B / 64 - 1] && Interior::eval(lhs, rhs) == 0;
    }

    template <size_t B, bool Scalar = false>
    static constexpr GINT_FORCE_INLINE bool
    equal_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        // Leave the low word first so a mismatch can skip the high load.
        return (B < 512 || lhs.words[0] == rhs.words[0])
#if (GINT_ARCH_X86_64 && defined(__SSE2__)) || (GINT_ARCH_AARCH64 && defined(__ARM_NEON))
            // AArch64 Clang already vectorizes the interior. Keep known extension words scalar.
            && (!Scalar && (B == 256 || (B >= 512 && !GINT_DETAIL_AARCH64_CLANG))
                        && !(__builtin_constant_p(lhs.words[B / 64 - 1]) | __builtin_constant_p(rhs.words[B / 64 - 1]))
                    ? equal_groups(lhs, rhs)
                    : equal_words(lhs, rhs));
#else
            && equal_words(lhs, rhs);
#endif
    }

    template <typename T>
    static constexpr bool equal_scalar(const native_storage & lhs, T rhs) noexcept
    {
        return lhs.value_ == static_cast<u128>(rhs) && (!is_signed || !std::is_same<T, u128>::value || static_cast<s128>(lhs.value_) >= 0);
    }

    template <size_t B, typename T>
    static constexpr bool equal_scalar(const detail::integer_storage<B> & storage, T rhs) noexcept
    {
        return B == 64 && is_signed ? (!detail::is_unsigned<T>::value || s128(rhs) >= 0) && signed_limb_type(storage.words[0]) == s128(rhs)
            : B == 64 && sizeof(T) > sizeof(limb_type) ? u128(storage.words[0]) == u128(rhs)
                                                       : equal_storage<B, true>(storage, integer(rhs).storage_);
    }

    static GINT_CONSTEXPR14 bool less_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC && __GNUC__ < 9
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        const High x = High(lhs.value_ >> 64), y = High(rhs.value_ >> 64);
        return x == y ? limb_type(lhs.value_) < limb_type(rhs.value_) : GINT_UNLIKELY(x < y);
#elif GINT_DETAIL_AARCH64_GCC
        // Bias signed values into unsigned order, then read the borrow.
        // GCC lowers a plain 128-bit comparison to branches.
        constexpr u128 bias = is_signed ? u128(1) << 127 : 0;
        u128 difference = 0;
        return __builtin_sub_overflow(lhs.value_ ^ bias, rhs.value_ ^ bias, &difference);
#elif GINT_DETAIL_AARCH64_CLANG
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        const High x = High(lhs.value_ >> 64), y = High(rhs.value_ >> 64);
        const bool low = limb_type(lhs.value_) < limb_type(rhs.value_);
#    if defined(__APPLE__)
        return x < y || (unsigned(x == y) & unsigned(low));
#    else
        return (x < y) != (x == y && low);
#    endif
#else
        return static_cast<native128>(lhs.value_) < static_cast<native128>(rhs.value_);
#endif
    }

    template <size_t B>
    static GINT_CONSTEXPR14 bool less_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        using High = typename std::conditional<is_signed, signed_limb_type, limb_type>::type;
        if (limbs == 1 || GINT_LIKELY(lhs.words[limbs - 1] != rhs.words[limbs - 1]))
            return static_cast<High>(lhs.words[limbs - 1]) < static_cast<High>(rhs.words[limbs - 1]);
        for (size_t i = limbs - 1; i > 1; --i)
            if (lhs.words[i - 1] != rhs.words[i - 1])
                return lhs.words[i - 1] < rhs.words[i - 1];
        return lhs.words[0] < rhs.words[0];
    }

    template <bool Reverse, typename T>
    static GINT_CONSTEXPR14 bool less_scalar(const integer &, const native_storage & value, T scalar) noexcept
    {
        if (!is_signed && sizeof(T) <= sizeof(limb_type) && !detail::is_signed<T>::value)
        {
            const auto narrow = static_cast<limb_type>(scalar);
            return Reverse ? (value.limb(1) | limb_type(narrow < value.limb(0))) != 0
                           : (value.limb(1) | limb_type(value.limb(0) >= narrow)) == 0;
        }
        const u128 raw = value.value_;
        if (is_signed && std::is_same<T, u128>::value)
            return Reverse ? s128(raw) >= 0 && u128(scalar) < raw : s128(raw) < 0 || raw < u128(scalar);
        return Reverse ? native128(scalar) < native128(raw) : native128(raw) < native128(scalar);
    }

    template <bool Reverse, size_t B, typename T>
    static GINT_CONSTEXPR14 bool less_scalar(const integer & value, const detail::integer_storage<B> & storage, T scalar) noexcept
    {
        if (B == 64 && (is_signed || sizeof(T) > sizeof(limb_type)))
        {
            if (detail::is_unsigned<T>::value && s128(scalar) < 0)
                return !Reverse;
            const s128 x = is_signed ? s128(signed_limb_type(storage.words[0])) : s128(storage.words[0]);
            return Reverse ? s128(scalar) < x : x < s128(scalar);
        }
        if (!Reverse && __builtin_constant_p(scalar) && scalar == 0)
            return is_signed && (storage.words[limbs - 1] >> 63);
        if (B > 64 && sizeof(T) <= sizeof(limb_type))
        {
            const bool neg = detail::is_signed<T>::value && s128(scalar) < 0;
            const bool less = Reverse ? limb_type(scalar) < storage.words[0] : storage.words[0] < limb_type(scalar);
            const limb_type fill = -limb_type(neg);
            if (GINT_UNLIKELY(high_is(storage, fill)))
                return less;
            return Reverse != (is_signed ? bool(storage.words[limbs - 1] >> 63) : neg);
        }
        return Reverse ? integer(scalar) < value : value < integer(scalar);
    }

    // Once the exponents match, compare the leading digits, then the integer tail.
    template <typename Float, typename Word>
    static int compare_significand(const integer & magnitude, int shift, Word significand) noexcept
    {
        // The magnitude of the signed minimum still has its sign bit set.
        // Read the bits without sign-extending a 64-bit value into a wider significand.
        const Word leading = shift > 0 ? Word(binary_float_significand<Float>(magnitude, shift))
                                       : Word(binary_float_significand<Float>(magnitude, 0)) << -shift;
        if (leading != significand)
            return leading < significand ? -1 : 1;
        return has_any_bit_below(magnitude, shift) ? 1 : 0;
    }

    template <typename Float>
    static int compare_with_float_abs(const integer & lhs_abs, Float rhs_abs) noexcept
    {
        if (lhs_abs.is_zero())
            return rhs_abs == Float(0) ? 0 : -1;
        if (rhs_abs == Float(0))
            return 1;
        int exponent = 0;
        const Float fraction = std::frexp(rhs_abs, &exponent);
        const int high = lhs_abs.highest_bit();
        if (high != exponent - 1)
            return high < exponent - 1 ? -1 : 1;
        const int digits = std::numeric_limits<Float>::digits;
        return compare_significand<Float>(lhs_abs, exponent - digits, u128(std::ldexp(fraction, digits)));
    }

    enum class float_order
    {
        less = -1,
        equal,
        greater,
        unordered
    };

    template <typename Float>
    using use_ieee_binary = std::integral_constant<bool, detail::ieee_binary<Float>::enabled>;

    template <typename Float>
    static GINT_FORCE_INLINE float_order compare_with_float(const integer & lhs, Float rhs) noexcept
    {
        return compare_with_float(lhs, rhs, use_ieee_binary<Float>{});
    }

    template <typename Float>
    static GINT_FORCE_INLINE float_order compare_with_float(const integer & lhs, Float rhs, std::true_type) noexcept
    {
        using format = detail::ieee_binary<Float>;
        const format fields(rhs);
        if (fields.biased_exponent() == format::special_exponent)
            return fields.fraction() ? float_order::unordered : fields.negative() ? float_order::greater : float_order::less;

        const bool lhs_negative = is_signed && (lhs.storage_.limb(limbs - 1) >> 63);
        const bool rhs_negative = fields.bits > (typename format::word_type(1) << (sizeof(Float) * 8 - 1));
        if (lhs_negative != rhs_negative)
            return lhs_negative ? float_order::less : float_order::greater;

        const int shift = fields.significand_shift();
        int order = -1;
        if (Bits > 128)
        {
            const integer magnitude = lhs_negative ? -lhs : lhs;
            const int high = magnitude.highest_bit();
            const int exponent = fields.biased_exponent() - format::exponent_bias;
            if (high < 0)
                order = fields.is_zero() ? 0 : -1;
            else if (high != exponent)
                order = high < exponent ? -1 : 1;
            else
                order = compare_significand<Float>(magnitude, shift, fields.significand());
        }
        else if (shift < int(Bits) - format::fraction_bits)
        {
            const u128 raw = static_cast<u128>(lhs);
            const u128 magnitude = lhs_negative ? -raw : raw;
            const u128 truncated = fields.truncated_magnitude(shift);
            if (magnitude == truncated)
                order = -int(shift < 0 && !fields.is_zero() && (-shift > __builtin_ctzll(fields.significand())));
            else
                order = magnitude < truncated ? -1 : 1;
        }
        return static_cast<float_order>(lhs_negative ? -order : order);
    }

    template <typename T>
    static float_order compare_with_float(const integer & lhs, T rhs, std::false_type) noexcept
    {
        if (std::isnan(rhs))
            return float_order::unordered;
        if (std::isinf(rhs))
            return rhs > T(0) ? float_order::less : float_order::greater;

        const bool lhs_neg = std::is_same<Signed, signed>::value && (lhs.storage_.limb(limbs - 1) >> 63);
        if (rhs == T(0))
            return lhs_neg ? float_order::less : lhs.is_zero() ? float_order::equal : float_order::greater;

        const bool rhs_neg = std::signbit(rhs);
        if (lhs_neg != rhs_neg)
            return lhs_neg ? float_order::less : float_order::greater;

        const integer lhs_abs = lhs_neg ? -lhs : lhs;
        const T rhs_abs = rhs_neg ? -rhs : rhs;
        const int cmp = compare_with_float_abs(lhs_abs, rhs_abs);
        // The magnitude comparison returns -1, 0 or 1. Two negatives reverse the order.
        return static_cast<float_order>(lhs_neg ? -cmp : cmp);
    }

    template <typename Float>
    void assign_float(Float value) noexcept
    {
        assign_float(value, use_ieee_binary<Float>{});
    }

    template <typename Float>
    void assign_float(Float value, std::true_type) noexcept
    {
        using format = detail::ieee_binary<Float>;
        const format fields(value);
        if (fields.biased_exponent() == format::special_exponent)
        {
            *this = fields.fraction() ? integer() : fields.negative() ? numeric_min() : numeric_max();
            return;
        }
        const int shift = fields.significand_shift();
        if (Bits == 128)
        {
            const u128 magnitude = fields.truncated_magnitude(shift);
            *this = fields.negative() ? -magnitude : magnitude;
        }
        else if (fields.biased_exponent() < format::exponent_bias + 63)
            *this = static_cast<int64_t>(value);
        else
        {
            storage_ = storage_type{};
            const size_t index = static_cast<unsigned>(shift) / 64;
            const u128 pair = u128(fields.significand()) << (shift % 64);
            if (index < limbs)
                storage_.set_limb(index, limb_type(pair));
            if (index + 1 < limbs)
                storage_.set_limb(index + 1, limb_type(pair >> 64));
            if (fields.negative())
                *this = -*this;
        }
    }

    template <typename T>
    void assign_float(T v, std::false_type) noexcept
    {
        if (std::isinf(v))
        {
            *this = v > 0 ? numeric_max() : numeric_min();
            return;
        }
        storage_ = storage_type{};
        if (v == 0 || std::isnan(v))
            return;
        bool neg = v < 0;
        if (neg)
            v = -v;
        long double val = static_cast<long double>(v);
        long double intpart;
        std::modf(val, &intpart);
        val = intpart;
        long double base = std::ldexp(1.0L, 64);
        for (size_t i = 0; i < limbs && val > 0; ++i)
        {
            long double rem = std::fmod(val, base);
            storage_.set_limb(i, static_cast<limb_type>(rem));
            val = std::floor(val / base);
        }
        if (neg)
            *this = -*this;
    }

    GINT_CONSTEXPR14 bool is_zero() const noexcept
    {
        if (Bits == 128)
            return *this == integer();
        if (GINT_LIKELY(storage_.limb(0) != 0))
            return false;
        limb_type rest = 0;
        for (size_t i = 1; i < limbs; ++i)
            rest |= storage_.limb(i);
        return !rest;
    }

    int highest_bit() const noexcept
    {
        for (int i = static_cast<int>(limbs) - 1; i >= 0; --i)
        {
            const limb_type word = storage_.limb(i);
            if (word)
                return i * 64 + 63 - __builtin_clzll(word);
        }
        return -1;
    }

    static bool test_bit(const integer & value, int bit) noexcept
    {
        return bit >= 0 && bit < static_cast<int>(Bits) && ((value.storage_.limb(static_cast<size_t>(bit) / 64) >> (bit % 64)) & 1);
    }

    static GINT_FORCE_INLINE bool has_any_bit_below(const integer & value, int bit) noexcept
    {
        if (bit <= 0)
            return false;
        const size_t full = static_cast<unsigned>(bit) / 64;
        const unsigned rem = static_cast<unsigned>(bit) % 64;
        const limb_type mask = (limb_type(1) << rem) - 1;
        limb_type any = full < limbs ? value.storage_.limb(full) & mask : 0;
        for (size_t i = 0; i < limbs; ++i)
            any |= i < full ? value.storage_.limb(i) : 0;
        return any != 0;
    }

    static limb_type low_limb_after_logical_right_shift(const integer & value, int shift) noexcept
    {
        const size_t limb_shift = static_cast<size_t>(shift) / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (limb_shift >= limbs)
            return 0;

        limb_type result = value.storage_.limb(limb_shift) >> bit_shift;
        if (bit_shift != 0 && limb_shift + 1 < limbs)
            result |= value.storage_.limb(limb_shift + 1) << (64 - bit_shift);
        return result;
    }

    static unsigned __int128 low_u128_after_logical_right_shift(const integer & value, int shift) noexcept
    {
        using u128 = unsigned __int128;
        const size_t limb_shift = static_cast<size_t>(shift) / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (limb_shift >= limbs)
            return 0;

        u128 result = static_cast<u128>(value.storage_.limb(limb_shift)) >> bit_shift;
        if (limb_shift + 1 < limbs)
            result |= static_cast<u128>(value.storage_.limb(limb_shift + 1)) << (64 - bit_shift);
        if (bit_shift != 0 && limb_shift + 2 < limbs)
            result |= static_cast<u128>(value.storage_.limb(limb_shift + 2)) << (128 - bit_shift);
        return result;
    }

    template <typename Float>
    static typename std::enable_if<(std::numeric_limits<Float>::digits < 64), limb_type>::type
    binary_float_significand(const integer & value, int shift) noexcept
    {
        return low_limb_after_logical_right_shift(value, shift);
    }

    template <typename Float>
    static typename std::enable_if<(std::numeric_limits<Float>::digits >= 64), unsigned __int128>::type
    binary_float_significand(const integer & value, int shift) noexcept
    {
        return low_u128_after_logical_right_shift(value, shift);
    }

    template <typename Float>
    GINT_FORCE_INLINE Float to_binary_float() const noexcept
    {
#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
        return to_binary_float<Float>(use_ieee_binary<Float>{});
#else
        return to_binary_float<Float>(std::false_type{});
#endif
    }

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
    template <typename Float>
    static GINT_FORCE_INLINE Float round_unsigned(limb_type raw) noexcept
    {
#    if GINT_ARCH_AARCH64
        Float result;
        if (detail::ieee_binary<Float>::binary32)
            __asm__ __volatile__("ucvtf %s0, %x1" : "=w"(result) : "r"(raw) : "memory");
        else
            __asm__ __volatile__("ucvtf %d0, %x1" : "=w"(result) : "r"(raw) : "memory");
        return result;
#    else
        if (int64_t(raw) >= 0)
            return detail::round_i64_to_binary<Float>(int64_t(raw));
        const auto packed = static_cast<int64_t>((raw >> 1) | (raw & 1));
        const Float rounded = detail::round_i64_to_binary<Float>(packed);
        return rounded + rounded;
#    endif
    }

    // Keep enough precision for a single hardware conversion. For either
    // sign, jamming discarded bits into the low bit preserves the direction
    // of rounding. A clamped scale still overflows for out-of-range values.
    template <typename Float>
    static GINT_FORCE_INLINE Float round_scaled(limb_type head, limb_type sticky, int scale) noexcept
    {
        const int64_t packed = int64_t(head | (sticky != 0));
        if (scale >= std::numeric_limits<Float>::max_exponent)
            scale = std::numeric_limits<Float>::max_exponent - 1;
        return detail::scale_binary(detail::round_i64_to_binary<Float>(packed), detail::ieee_binary<Float>::power_of_two(scale));
    }

    template <typename Float>
    GINT_FORCE_INLINE Float to_binary_float(std::true_type) const noexcept
    {
        const limb_type low = storage_.limb(0);
        const limb_type fill = is_signed ? limb_type(signed_limb_type(low) >> 63) : 0;
        if (Bits == 64 || (Bits == 128 && high_is(storage_, fill)))
            return is_signed ? detail::round_i64_to_binary<Float>(int64_t(low)) : round_unsigned<Float>(low);

        const limb_type top = storage_.limb(limbs - 1);
        const limb_type flip = is_signed ? limb_type(signed_limb_type(top) >> 63) : 0;
        if (GINT_LIKELY((top ^ flip) >> (std::numeric_limits<Float>::digits + 2)))
        {
            limb_type sticky = top & 1;
            for (size_t i = 0; i + 1 < limbs; ++i)
                sticky |= storage_.limb(i);
            return round_scaled<Float>((top >> 1) | (flip << 63), sticky, Bits - 63);
        }

        // Skip redundant sign extension. At most two words contribute
        // to the signed head. Lower words contribute only a sticky bit.
        size_t i = limbs - 1;
        while (i > 1 && storage_.limb(i) == flip)
            --i;
        const limb_type hi = storage_.limb(i);
        const limb_type next = storage_.limb(i - 1);
        // Both the retained high word and the skipped words must be
        // the sign extension of low. They can differ at +/- 2^128.
        if (i == 1 && hi == fill && flip == fill)
            return is_signed ? detail::round_i64_to_binary<Float>(int64_t(low)) : round_unsigned<Float>(low);
        const limb_type high = hi ^ flip;
        int scale = int(64 * i) + 1;
        limb_type head, sticky;
        if (high >> (std::numeric_limits<Float>::digits + 2))
        {
            head = (hi >> 1) | (flip << 63);
            sticky = next | (hi & 1);
        }
        else
        {
            // Retain a sign bit and fold all discarded bits into the low
            // bit before the single rounding step. The dense path above has
            // already excluded high words that would require a 64-bit shift.
            const unsigned left = __builtin_clzll((high << 1) | 1);
            head = (hi << left) | (next >> (64 - left));
            sticky = next << left;
            scale -= int(left) + 1;
        }
        for (size_t j = 0; j + 1 < i; ++j)
            sticky |= storage_.limb(j);
        return round_scaled<Float>(head, sticky, scale);
    }
#endif

    template <typename Float>
    Float to_binary_float(std::false_type) const noexcept
    {
        static_assert(std::numeric_limits<Float>::radix == 2, "floating-point conversion requires a binary radix");
        static_assert(std::numeric_limits<Float>::digits < 128, "floating-point conversion supports at most 127 significand bits");
        if (is_zero())
            return Float(0);

        const bool neg = std::is_same<Signed, signed>::value && (storage_.limb(limbs - 1) >> 63);
        integer mag = neg ? -*this : *this;
        const int hb = mag.highest_bit();
        const int digits = std::numeric_limits<Float>::digits;
        if (hb < digits)
        {
            if (hb < 64)
            {
                const Float res = static_cast<Float>(mag.storage_.limb(0));
                return neg ? -res : res;
            }

            const Float res = static_cast<Float>(static_cast<u128>(mag));
            return neg ? -res : res;
        }

        int scale = hb - (digits - 1);
        typedef typename std::conditional<(std::numeric_limits<Float>::digits < 64), limb_type, unsigned __int128>::type significand_type;
        significand_type significand = binary_float_significand<Float>(mag, scale);
        const bool guard = test_bit(mag, scale - 1);
        const bool sticky = has_any_bit_below(mag, scale - 1);
        const bool discarded = guard || sticky;
        bool increment = false;
        switch (std::fegetround())
        {
            case FE_TONEAREST:
                increment = guard && (sticky || (significand & 1));
                break;
            case FE_UPWARD:
                increment = !neg && discarded;
                break;
            case FE_DOWNWARD:
                increment = neg && discarded;
                break;
            case FE_TOWARDZERO:
                increment = false;
                break;
            default:
                increment = guard && (sticky || (significand & 1));
                break;
        }
        if (increment)
        {
            ++significand;
            if (significand == (significand_type(1) << digits))
            {
                significand >>= 1;
                ++scale;
            }
        }

        // Apply the sign before ldexp so directed overflow is rounded in the
        // direction of the signed result and still raises the usual fenv flags.
        const Float signed_significand = neg ? -static_cast<Float>(significand) : static_cast<Float>(significand);
        return std::ldexp(signed_significand, scale);
    }

    static size_t used_limbs(const integer & v) noexcept
    {
        size_t n = limbs;
        while (n > 0 && v.storage_.limb(n - 1) == 0)
            --n;
        return n;
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE bool infinite_divmod_operand(T value)
    {
        if (std::isnan(value))
            GINT_THROW(std::domain_error(Remainder ? "modulo by NaN" : "division by NaN"));
        return std::isinf(value);
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE integer scalar_lhs(T lhs, const integer & rhs)
    {
        const bool negative = detail::is_signed<T>::value && s128(lhs) < 0;
        if (Bits > 64 && (sizeof(T) > 8 || (!is_signed && negative)))
            return Division::template reverse_scalar<Remainder>(lhs, rhs);
        const limb_type low = rhs.storage_.limb(0);
        const bool rhs_neg = is_signed && (rhs.storage_.limb(limbs - 1) >> 63);
        const limb_type fill = -limb_type(rhs_neg);
        if ((limbs > 1 && rhs.storage_.limb(1) != fill) || !high_is(rhs.storage_, fill, 2) || (rhs_neg && !low))
            return Remainder ? integer(lhs) : integer();
        if (GINT_UNLIKELY(!low))
        {
            if (Remainder)
                GINT_MODZERO_CHECK(true);
            else
                GINT_DIVZERO_CHECK(true);
            return Remainder ? integer(lhs) : integer();
        }
        using Word = typename std::conditional<(sizeof(T) > 8), u128, limb_type>::type;
        const bool lhs_neg = (is_signed || sizeof(T) > 8) && negative;
        const Word n = lhs_neg ? -Word(lhs) : Word(lhs);
        const limb_type d = rhs_neg ? -low : low;
        const limb_type out = limb_type(Remainder ? n % d : n / d);
        return integer((Remainder ? lhs_neg : lhs_neg != rhs_neg) ? -s128(out) : s128(out));
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE bool high_is(const storage_type & storage, limb_type fill, size_t first = 1) noexcept
    {
        if (limbs > first && storage.limb(limbs - 1) != fill)
            return false;
        limb_type diff = 0;
        for (size_t i = first; i < limbs - 1; ++i)
            diff |= storage.limb(i) ^ fill;
        return !diff;
    }

    static GINT_FORCE_INLINE void negate_in_place(integer & v) noexcept { negate_in_place(v.storage_); }

    static GINT_CONSTEXPR14 void negate_in_place(native_storage & storage) noexcept { storage.value_ = -storage.value_; }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void negate_in_place(detail::integer_storage<B> & storage) noexcept
    {
        limb_type carry = 1;
        for (size_t i = 0; i < limbs; ++i)
        {
            const limb_type x = storage.words[i];
            const limb_type y = ~x + carry;
            carry = y < carry;
            storage.words[i] = y;
        }
    }

    storage_type storage_;
};

namespace detail
{
// Extend just the narrower operand, leaving the wider one in place.
template <size_t Bits, size_t OtherBits, typename S>
using promoted_operand = typename std::conditional<(Bits < OtherBits), integer<OtherBits, S>, const integer<Bits, S> &>::type;

// One limb above the dividend width suffices to prove |rhs| >= 2^L.
// Zero and signed all-ones are inconclusive, so fall back to normal division.
template <size_t L, size_t R, typename S>
GINT_FORCE_INLINE bool oversized_divisor(const integer<R, S> & rhs) noexcept
{
    const uint64_t high = static_cast<uint64_t>(rhs >> L);
    return high != 0 && (std::is_unsigned<S>::value || high != UINT64_MAX);
}
} // namespace detail

// Only different widths with the same signedness participate. Narrow the result
// on assignment, never the divisor (its low bits may all be zero).
#define GINT_DETAIL_CROSS_OP(Op, Assign, Attributes, Nothrow, Expr) \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    Attributes integer<(L > R ? L : R), S> operator Op(const integer<L, S> & lhs, const integer<R, S> & rhs) noexcept(Nothrow) \
    { \
        using Wide = integer<(L > R ? L : R), S>; \
        const Wide & x = detail::promoted_operand<L, R, S>(lhs); \
        const Wide & y = detail::promoted_operand<R, L, S>(rhs); \
        return Expr; \
    } \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    Attributes integer<L, S> & operator Assign(integer<L, S> & lhs, const integer<R, S> & rhs) noexcept(Nothrow) \
    { \
        return lhs = lhs Op rhs; \
    }

GINT_DETAIL_CROSS_OP(+, +=, GINT_CONSTEXPR14 GINT_FORCE_INLINE, true, x + y)
GINT_DETAIL_CROSS_OP(-, -=, GINT_CONSTEXPR14 GINT_FORCE_INLINE, true, x - y)
GINT_DETAIL_CROSS_OP(*, *=, GINT_FORCE_INLINE, true, x * y)
GINT_DETAIL_CROSS_OP(/, /=, GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE, false, L < R && detail::oversized_divisor<L>(rhs) ? Wide() : x / y)
GINT_DETAIL_CROSS_OP(%, %=, GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE, false, L < R && detail::oversized_divisor<L>(rhs) ? x : x % y)
GINT_DETAIL_CROSS_OP(&, &=, GINT_CONSTEXPR14, true, x & y)
GINT_DETAIL_CROSS_OP(|, |=, GINT_CONSTEXPR14, true, x | y)
GINT_DETAIL_CROSS_OP(^, ^=, GINT_CONSTEXPR14, true, x ^ y)
#undef GINT_DETAIL_CROSS_OP

#define GINT_DETAIL_CROSS_COMPARE(Op) \
    template <size_t L, size_t R, typename S, typename std::enable_if<L != R, int>::type = 0> \
    GINT_CONSTEXPR14 GINT_FORCE_INLINE bool operator Op(const integer<L, S> & lhs, const integer<R, S> & rhs) noexcept \
    { \
        return detail::promoted_operand<L, R, S>(lhs) Op detail::promoted_operand<R, L, S>(rhs); \
    }

GINT_DETAIL_CROSS_COMPARE(==)
GINT_DETAIL_CROSS_COMPARE(!=)
GINT_DETAIL_CROSS_COMPARE(<)
GINT_DETAIL_CROSS_COMPARE(>)
GINT_DETAIL_CROSS_COMPARE(<=)
GINT_DETAIL_CROSS_COMPARE(>=)
#undef GINT_DETAIL_CROSS_COMPARE

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
