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
std::string to_base_string(const integer<Bits, Signed> & value, unsigned base, bool uppercase);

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
        // Build the 128-bit two's complement representation of v (sign-extended
        // to 128 bits if T is signed), then perform a logical right shift. This
        // avoids implementation-defined behavior of shifting negative signed values.
        // Bound the shift even for sign-fill limbs where the branch is discarded.
        typedef __int128 wide_signed;
        typedef unsigned __int128 wide_unsigned;
        return I < (sizeof(T) * 8 + 63) / 64
            ? static_cast<limb_type>(
                  (detail::is_signed<T>::value ? static_cast<wide_unsigned>(static_cast<wide_signed>(v)) : static_cast<wide_unsigned>(v))
                  >> ((I % 2) * 64))
            : (detail::is_signed<T>::value && static_cast<wide_signed>(v) < 0 ? ~0ULL : 0ULL);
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

    bool has_fractional_bits(int shift) const noexcept
    {
        if (shift >= 0)
            return false;
        return shift < -fraction_bits ? !is_zero() : (significand() & ((word_type(1) << -shift) - 1)) != 0;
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
        __asm__ __volatile__("cvtsi2ss{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
    else
        __asm__ __volatile__("cvtsi2sd{q %1,%0| %0,%1}" : "=x"(result) : "r"(value) : "memory");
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

    // Select the inline unsigned 256-bit entry without changing its operand types.
    struct inactive_dividend;
    static constexpr bool inline_unsigned_division = GINT_DETAIL_AARCH64_GCC && limbs == 4 && std::is_same<Signed, unsigned>::value;
    using inline_dividend = typename std::conditional<inline_unsigned_division, integer, inactive_dividend &>::type;
    using inline_dividend_128 = typename std::conditional<Bits == 128, integer, inactive_dividend &&>::type;
    using regular_dividend = typename std::conditional<inline_unsigned_division || Bits == 128, const inactive_dividend &, integer>::type;
    using regular_mod_dividend = typename std::conditional<Bits == 128, inactive_dividend &, integer>::type;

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
    GINT_FORCE_INLINE integer(std::integral_constant<bool, Subtract>, const detail::integer_storage<B> & lhs, limb_type rhs) noexcept
        : storage_(uninitialized_tag{})
    {
        detail::scalar_add_sub_runtime<B / 64, Subtract>(storage_.words, lhs.words, rhs);
    }

    template <bool Subtract, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer scalar_add_sub(const detail::integer_storage<B> & lhs, limb_type rhs) noexcept
    {
        if (B == 64)
            return integer(Subtract ? lhs.words[0] - rhs : lhs.words[0] + rhs);
        if (!detail::use_constexpr_limb_path())
            return integer(std::integral_constant<bool, Subtract>{}, lhs, rhs);
        integer<B, Signed> result;
        detail::scalar_add_sub_loop<B / 64, Subtract>(result.storage_.words, lhs.words, rhs);
        return result;
    }

    template <bool Subtract>
    static constexpr integer scalar_add_sub(const native_storage & lhs, limb_type rhs) noexcept
    {
        return Subtract ? integer(native_storage(detail::limb_pack{}, lhs.limb(0) - rhs, lhs.limb(1) - (lhs.limb(0) < rhs)))
                        : integer(lhs.value_ + rhs);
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

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    constexpr integer(T value) noexcept
        : storage_(value)
    {
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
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
        // Assemble up to the lower 128 bits from limbs
        u128 value = 0;
        const size_t t_limbs = (sizeof(T) + sizeof(limb_type) - 1) / sizeof(limb_type);
        for (size_t i = 0; i < limbs && i < t_limbs; ++i)
            value |= u128(storage.limb(i)) << (i * 64);

        const unsigned wbits = static_cast<unsigned>(sizeof(T) * 8);
        // Bound shift counts even in branches that older GCC versions diagnose before discarding.
        if (std::is_same<Signed, signed>::value && Bits < 128 && wbits > Bits && (storage.limb(limbs - 1) >> 63))
            value |= ~u128(0) << (Bits % 128);
        if (wbits < 128)
        {
            const u128 modulus = u128(1) << (wbits % 128);
            value &= modulus - 1;
            if (!detail::is_unsigned<T>::value && ((value >> (wbits - 1)) & 1))
                return static_cast<T>(static_cast<s128>(value) - static_cast<s128>(modulus));
            return static_cast<T>(value);
        }
        // GCC/Clang interpret a signed 128-bit target as two's complement.
        return detail::is_unsigned<T>::value ? static_cast<T>(value) : static_cast<T>(static_cast<s128>(value));
    }

public:
    // Assignment operators
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 integer & operator=(T v) noexcept
    {
        return *this = integer(v);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    integer & operator=(T v) noexcept
    {
        assign_float(v);
        return *this;
    }

    integer & operator=(const std::string & text)
    {
        *this = from_string<Bits, Signed>(text);
        return *this;
    }

    integer & operator=(const char * text)
    {
        *this = from_string<Bits, Signed>(text);
        return *this;
    }

    // Conversion operators
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 explicit operator T() const noexcept
    {
        return integral_cast<T>(storage_);
    }

    explicit operator long double() const noexcept { return to_binary_float<long double>(); }

    explicit operator double() const noexcept { return to_binary_float<double>(); }

    explicit operator float() const noexcept { return to_binary_float<float>(); }

    GINT_CONSTEXPR14 explicit operator bool() const noexcept { return !is_zero(); }

    // Arithmetic assignment operators
    GINT_CONSTEXPR14 integer & operator+=(const integer & rhs) noexcept
    {
        add_sub_assign<false>(storage_, rhs.storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer & operator-=(const integer & rhs) noexcept
    {
        add_sub_assign<true>(storage_, rhs.storage_);
        return *this;
    }

    integer & operator*=(const integer & rhs) noexcept
    {
        multiply_assign(storage_, rhs.storage_);
        return *this;
    }

    template <typename T, typename std::enable_if<is_limb_scalar<T>::value, int>::type = 0>
    integer & operator*=(T rhs) noexcept
    {
        multiply_limb_scalar(storage_, rhs, std::is_signed<T>{});
        return *this;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(const integer & rhs) { return *this = *this / rhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator/=(T rhs)
    {
        return *this = *this / rhs;
    }

    GINT_FORCE_INLINE GINT_HIDDEN_VISIBILITY integer & operator%=(const integer & rhs) { return *this = *this % rhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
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
    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator<<=(T n) noexcept
    {
        shift_assign<false>(storage_, n);
        return *this;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & operator>>=(T n) noexcept
    {
        shift_assign<true>(storage_, n);
        return *this;
    }

private:
    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_assign(native_storage & storage, T n) noexcept
    {
        storage.value_ = shift_native<Right>(storage.value_, n);
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_assign(detail::integer_storage<B> & storage, T n) noexcept
    {
        if (shift_amount_non_positive(n) || (B != 256 && n == 0))
            return;
        const limb_type fill = Right ? right_shift_fill(storage) : 0;
        if (shift_amount_reaches_width(n))
            fill_storage(storage, fill);
        else
            shift_array<Right>(storage, static_cast<unsigned>(n), fill);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 void shift_array(detail::integer_storage<64> & storage, unsigned n, limb_type) noexcept
    {
        if (!Right)
            storage.words[0] <<= n;
        else if (is_signed)
            storage.words[0] = limb_type(signed_limb_type(storage.words[0]) >> n);
        else
            storage.words[0] >>= n;
    }

    template <bool Right, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_array(detail::integer_storage<B> & storage, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_right_assign_wide(storage, n / 64, n % 64, fill);
        else
            shift_left_assign_wide(storage, n / 64, n % 64);
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_array(detail::integer_storage<256> & storage, unsigned n, limb_type fill) noexcept
    {
        if (Right)
            shift_256_right(storage, n, fill);
        else
            shift_256_left(storage, n);
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void shift_256_left(detail::integer_storage<256> & storage, unsigned n) noexcept
    {
        const unsigned limb_shift = n / 64;
        const unsigned bit_shift = n % 64;
        const uint64_t src0 = static_cast<uint64_t>(storage.words[0]);
        const uint64_t src1 = static_cast<uint64_t>(storage.words[1]);
        const uint64_t src2 = static_cast<uint64_t>(storage.words[2]);
        const uint64_t src3 = static_cast<uint64_t>(storage.words[3]);
        uint64_t out0 = 0;
        uint64_t out1 = 0;
        uint64_t out2 = 0;
        uint64_t out3 = 0;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - static_cast<unsigned>(bit_shift);
            switch (limb_shift)
            {
                case 0:
                    out0 = src0 << bit_shift;
                    out1 = (src1 << bit_shift) | (src0 >> inv_shift);
                    out2 = (src2 << bit_shift) | (src1 >> inv_shift);
                    out3 = (src3 << bit_shift) | (src2 >> inv_shift);
                    break;
                case 1:
                    out1 = src0 << bit_shift;
                    out2 = (src1 << bit_shift) | (src0 >> inv_shift);
                    out3 = (src2 << bit_shift) | (src1 >> inv_shift);
                    break;
                case 2:
                    out2 = src0 << bit_shift;
                    out3 = (src1 << bit_shift) | (src0 >> inv_shift);
                    break;
                default:
                    out3 = src0 << bit_shift;
                    break;
            }
        }
        else
        {
            switch (limb_shift)
            {
                case 0:
                    return;
                case 1:
                    out1 = src0;
                    out2 = src1;
                    out3 = src2;
                    break;
                case 2:
                    out2 = src0;
                    out3 = src1;
                    break;
                default:
                    out3 = src0;
                    break;
            }
        }
        storage.words[0] = static_cast<limb_type>(out0);
        storage.words[1] = static_cast<limb_type>(out1);
        storage.words[2] = static_cast<limb_type>(out2);
        storage.words[3] = static_cast<limb_type>(out3);
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_256_right(detail::integer_storage<256> & storage, unsigned n, limb_type fill) noexcept
    {
        const unsigned limb_shift = n / 64;
        const unsigned bit_shift = n % 64;
        const uint64_t src0 = static_cast<uint64_t>(storage.words[0]);
        const uint64_t src1 = static_cast<uint64_t>(storage.words[1]);
        const uint64_t src2 = static_cast<uint64_t>(storage.words[2]);
        const uint64_t src3 = static_cast<uint64_t>(storage.words[3]);
        const uint64_t fill_word = static_cast<uint64_t>(fill);
        uint64_t out0 = 0;
        uint64_t out1 = 0;
        uint64_t out2 = 0;
        uint64_t out3 = 0;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            switch (limb_shift)
            {
                case 0:
                    out0 = (src0 >> bit_shift) | (src1 << inv_shift);
                    out1 = (src1 >> bit_shift) | (src2 << inv_shift);
                    out2 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out3 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    break;
                case 1:
                    out0 = (src1 >> bit_shift) | (src2 << inv_shift);
                    out1 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out2 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out3 = fill_word;
                    break;
                case 2:
                    out0 = (src2 >> bit_shift) | (src3 << inv_shift);
                    out1 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
                default:
                    out0 = (src3 >> bit_shift) | (fill_word << inv_shift);
                    out1 = fill_word;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
            }
        }
        else
        {
            switch (limb_shift)
            {
                case 0:
                    return;
                case 1:
                    out0 = src1;
                    out1 = src2;
                    out2 = src3;
                    out3 = fill_word;
                    break;
                case 2:
                    out0 = src2;
                    out1 = src3;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
                default:
                    out0 = src3;
                    out1 = fill_word;
                    out2 = fill_word;
                    out3 = fill_word;
                    break;
            }
        }
        storage.words[0] = static_cast<limb_type>(out0);
        storage.words[1] = static_cast<limb_type>(out1);
        storage.words[2] = static_cast<limb_type>(out2);
        storage.words[3] = static_cast<limb_type>(out3);
    }

    template <typename T>
    static constexpr bool shift_amount_non_positive(T n) noexcept
    {
        return detail::is_signed<T>::value && n <= 0;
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
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 bitwise_native(u128 lhs, u128 rhs = 0) noexcept
    {
#if (!GINT_ARCH_AARCH64 || defined(__ARM_NEON)) && (!GINT_ARCH_X86_64 || defined(__SSE2__))
        if (!detail::use_constexpr_limb_path())
        {
            using lanes = limb_type __attribute__((vector_size(16)));
            return u128(bitwise<Op>(lanes(lhs), lanes(rhs)));
        }
#endif
        return bitwise<Op>(lhs, rhs);
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer bitwise_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(bitwise_native<Op>(lhs.value_, rhs.value_));
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer
    bitwise_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
#if __cplusplus >= 201402L
        integer<B, Signed> result;
#else
        integer<B, Signed> result(uninitialized_tag{});
#endif
        detail::bitwise_limbs<Op, limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <detail::bitwise_op Op>
    GINT_CONSTEXPR14 GINT_FORCE_INLINE integer & bitwise_assign(const integer & rhs) noexcept
    {
        bitwise_assign<Op>(storage_, rhs.storage_);
        return *this;
    }

    template <detail::bitwise_op Op>
    static GINT_CONSTEXPR14 void bitwise_assign(native_storage & lhs, const native_storage & rhs) noexcept
    {
        lhs.value_ = bitwise_native<Op>(lhs.value_, rhs.value_);
    }

    template <detail::bitwise_op Op, size_t B>
    static GINT_CONSTEXPR14 void bitwise_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
            lhs.words[i] = bitwise<Op>(lhs.words[i], rhs.words[i]);
    }

    static GINT_CONSTEXPR14 void invert(native_storage & storage) noexcept
    {
        storage.value_ = bitwise_native<detail::bitwise_op::bit_not>(storage.value_);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 void invert(detail::integer_storage<B> & storage) noexcept
    {
        for (auto & word : storage.words)
            word = ~word;
    }

    template <size_t B>
    static constexpr limb_type right_shift_fill(const detail::integer_storage<B> & storage) noexcept
    {
        return is_signed && (storage.limb(B / 64 - 1) >> 63) ? ~limb_type(0) : limb_type(0);
    }

    static GINT_CONSTEXPR14 void fill_storage(native_storage & storage, limb_type fill) noexcept { storage.value_ = fill ? ~u128(0) : 0; }

    template <size_t B>
    static GINT_CONSTEXPR14 void fill_storage(detail::integer_storage<B> & storage, limb_type fill) noexcept
    {
        for (auto & word : storage.words)
            word = fill;
    }

    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shifted_out_value(const integer & value) noexcept
    {
        integer result;
        fill_storage(result.storage_, right_shift_fill(value.storage_));
        return result;
    }

    template <bool Right>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_copy(integer value, int n) noexcept
    {
        if (Right)
            value >>= n;
        else
            value <<= n;
        return value;
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE u128 shift_native(u128 value, T n) noexcept
    {
        const T nonnegative = shift_amount_non_positive(n) ? T(0) : n;
        const bool overshift = shift_amount_reaches_width(nonnegative);
        const unsigned count = static_cast<unsigned>(nonnegative);
        if (Right && is_signed)
            return u128(s128(value) >> (overshift ? 127 : count));
        return overshift ? 0 : Right ? value >> count : value << count;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_unsigned_value(const integer<B, Signed> & lhs, unsigned n) noexcept
    {
#if !GINT_GCC_TUNED_PATHS || GINT_DETAIL_AARCH64_GCC
        if (limbs > 8)
            return shift_left_value_by_size(lhs, n);
#endif
        return shift_copy<false>(lhs, static_cast<int>(n));
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_unsigned_value(const integer<B, Signed> & lhs, unsigned n) noexcept
    {
        if (GINT_UNLIKELY(n >= Bits))
            return shifted_out_value(lhs);
        return shift_right_in_range(lhs, n);
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_in_range(const integer<B, Signed> & lhs, size_t n) noexcept
    {
#if !GINT_GCC_TUNED_PATHS
        return shift_right_value(lhs, static_cast<int>(n));
#else
        return shift_copy<true>(lhs, static_cast<int>(n));
#endif
    }

    template <bool Right, typename T>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_integral_value(const integer &, const native_storage & storage, T n) noexcept
    {
        return integer(shift_native<Right>(storage.value_, n));
    }

    template <bool Right, size_t B, typename T>
    static GINT_CONSTEXPR14 integer shift_integral_value(const integer & lhs, const detail::integer_storage<B> &, T n) noexcept
    {
        if (shift_amount_non_positive(n))
            return lhs;
        if (shift_amount_reaches_width(n))
            return Right ? shifted_out_value(lhs) : integer();
        return Right ? shift_right_in_range(lhs, static_cast<size_t>(n)) : shift_left_unsigned_value(lhs, static_cast<unsigned>(n));
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_WIDE_SHIFT_INLINE void
    shift_left_assign_wide(detail::integer_storage<B> & storage, size_t limb_shift, unsigned bit_shift) noexcept
    {
        if (bit_shift)
        {
            const unsigned shift_bits = static_cast<unsigned>(bit_shift);
            const unsigned inv_shift = 64U - shift_bits;
            for (size_t i = limbs; i-- > 0;)
            {
                if (i < limb_shift)
                {
                    storage.words[i] = 0;
                    continue;
                }

                const size_t src = i - limb_shift;
                limb_type part = storage.words[src] << shift_bits;
                if (src)
                    part |= storage.words[src - 1] >> inv_shift;
                storage.words[i] = part;
            }
        }
        else if (limb_shift)
        {
            for (size_t i = limbs; i-- > limb_shift;)
                storage.words[i] = storage.words[i - limb_shift];
            for (size_t i = 0; i < limb_shift; ++i)
                storage.words[i] = 0;
        }
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_WIDE_SHIFT_INLINE void
    shift_right_assign_wide(detail::integer_storage<B> & storage, size_t limb_shift, unsigned bit_shift, limb_type fill) noexcept
    {
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            const size_t count = limbs - limb_shift;
            for (size_t i = 0; i < count; ++i)
            {
                const size_t src = i + limb_shift;
                limb_type part = storage.words[src] >> bit_shift;
                if (src + 1 < limbs)
                    part |= storage.words[src + 1] << inv_shift;
                else
                    part |= fill << inv_shift;
                storage.words[i] = part;
            }
            for (size_t i = count; i < limbs; ++i)
                storage.words[i] = fill;
        }
        else if (limb_shift)
        {
            const size_t count = limbs - limb_shift;
            for (size_t i = 0; i < count; ++i)
                storage.words[i] = storage.words[i + limb_shift];
            for (size_t i = count; i < limbs; ++i)
                storage.words[i] = fill;
        }
    }

#if !GINT_GCC_TUNED_PATHS || GINT_DETAIL_AARCH64_GCC
    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_value_by_size(const integer<B, Signed> & value, size_t shift) noexcept
    {
        if (shift >= Bits)
            return integer();
#    if __cplusplus >= 201402L
        integer<B, Signed> result;
#    else
        integer<B, Signed> result(uninitialized_tag{});
#    endif
        const size_t limb_shift = shift / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            for (size_t i = 0; i < limb_shift; ++i)
                result.storage_.words[i] = 0;

            const size_t count = limbs - limb_shift;
            limb_type carry = 0;
            for (size_t i = 0; i < count; ++i)
            {
                const limb_type cur = value.storage_.words[i];
                result.storage_.words[i + limb_shift] = (cur << bit_shift) | carry;
                carry = cur >> inv_shift;
            }
        }
        else
        {
            for (size_t i = 0; i < limb_shift; ++i)
                result.storage_.words[i] = 0;
            for (size_t i = limb_shift; i < limbs; ++i)
                result.storage_.words[i] = value.storage_.words[i - limb_shift];
        }
        return result;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_left_value(const integer<B, Signed> & value, int n) noexcept
    {
        if (n <= 0)
            return value;

        return shift_left_value_by_size(value, static_cast<size_t>(n));
    }

#endif

#if !GINT_GCC_TUNED_PATHS
    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void
    shift_right_value_into(integer<B, Signed> & result, const integer<B, Signed> & value, size_t shift, limb_type fill) noexcept
    {
        if (shift >= Bits)
        {
            fill_storage(result.storage_, fill);
            return;
        }

        const size_t limb_shift = shift / 64;
        const unsigned bit_shift = static_cast<unsigned>(shift % 64);
        const size_t count = limbs - limb_shift;
        if (bit_shift)
        {
            const unsigned inv_shift = 64U - bit_shift;
            result.storage_.words[0] = value.storage_.words[limb_shift] >> bit_shift;
            for (size_t i = 1; i < count; ++i)
            {
                const limb_type cur = value.storage_.words[limb_shift + i];
                result.storage_.words[i - 1] |= cur << inv_shift;
                result.storage_.words[i] = cur >> bit_shift;
            }
            result.storage_.words[count - 1] |= fill << inv_shift;
        }
        else
        {
            for (size_t i = 0; i < count; ++i)
                result.storage_.words[i] = value.storage_.words[i + limb_shift];
        }
        for (size_t i = count; i < limbs; ++i)
            result.storage_.words[i] = fill;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE integer shift_right_value(const integer<B, Signed> & value, int n) noexcept
    {
        if (limbs == 4)
        {
            return shift_copy<true>(value, n);
        }
        if (n <= 0)
            return value;

        const limb_type fill = right_shift_fill(value.storage_);
        const size_t shift = static_cast<size_t>(n);
#    if GINT_HAS_IS_CONSTANT_EVALUATED && __cplusplus >= 201402L
        if (!__builtin_is_constant_evaluated())
        {
            integer result(uninitialized_tag{});
            shift_right_value_into(result, value, shift, fill);
            return result;
        }
        integer result;
#    elif __cplusplus >= 201402L
        integer result;
#    else
        integer result(uninitialized_tag{});
#    endif
        shift_right_value_into(result, value, shift, fill);
        return result;
    }
#endif

public:
    // Increment and decrement
    GINT_CONSTEXPR14 integer & operator++() noexcept
    {
        step<false>(storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer operator++(int) noexcept
    {
        integer old = *this;
        ++*this;
        return old;
    }

    GINT_CONSTEXPR14 integer & operator--() noexcept
    {
        step<true>(storage_);
        return *this;
    }

    GINT_CONSTEXPR14 integer operator--(int) noexcept
    {
        integer old = *this;
        --*this;
        return old;
    }

    // Friend operators
    GINT_CONSTEXPR14 friend integer operator+(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<false>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<false>(lhs.storage_, rhs);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator+(limb_type lhs, const integer & rhs) noexcept { return rhs + lhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator+(const integer & lhs, T rhs) noexcept
    {
        return lhs + integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator+(T lhs, const integer & rhs) noexcept
    {
        return rhs + lhs;
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & lhs, const integer & rhs) noexcept
    {
        return add_sub_copy<true>(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend GINT_FORCE_INLINE integer operator-(const integer & lhs, limb_type rhs) noexcept
    {
        return scalar_add_sub<true>(lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator-(const integer & lhs, T rhs) noexcept
    {
        return lhs - integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value || std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 integer operator-(T lhs, const integer & rhs) noexcept
    {
        return subtract_from(lhs, rhs, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_and>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator&(const integer & lhs, T rhs) noexcept
    {
        return and_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator&(T lhs, const integer & rhs) noexcept
    {
        return rhs & lhs;
    }

    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_or>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator|(const integer & lhs, T rhs) noexcept
    {
        return lhs | integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator|(T lhs, const integer & rhs) noexcept
    {
        return rhs | lhs;
    }

    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, const integer & rhs) noexcept
    {
        return bitwise_value<detail::bitwise_op::bit_xor>(lhs.storage_, rhs.storage_);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator^(const integer & lhs, T rhs) noexcept
    {
        return lhs ^ integer(rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator^(T lhs, const integer & rhs) noexcept
    {
        return rhs ^ lhs;
    }

#if GINT_GCC_TUNED_PATHS
    GINT_CONSTEXPR14 friend integer operator<<(integer lhs, int n) noexcept
    {
        lhs <<= n;
        return lhs;
    }

    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, int n) noexcept
    {
        lhs >>= n;
        return lhs;
    }
#else
    template <size_t L = limbs, typename std::enable_if<(L <= 8), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(integer lhs, int n) noexcept
    {
        lhs <<= n;
        return lhs;
    }

    template <size_t L = limbs, typename std::enable_if<(L > 8), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, int n) noexcept
    {
        return shift_left_value(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L <= 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, int n) noexcept
    {
        lhs >>= n;
        return lhs;
    }

    template <size_t L = limbs, typename std::enable_if<(L > 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, int n) noexcept
    {
        return shift_right_value(lhs, n);
    }
#endif

    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<false>(lhs, lhs.storage_, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 2 && std::is_same<Signed, signed>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, unsigned n) noexcept
    {
        return shift_integral_value<true>(lhs, lhs.storage_, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L <= 4 && !(L == 2 && std::is_same<Signed, signed>::value)), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(integer lhs, unsigned n) noexcept
    {
        if (limbs == 2)
            return shift_integral_value<true>(lhs, lhs.storage_, n);
        const bool in_range = n < Bits;
        const unsigned clamped_shift = in_range ? n : (GINT_ARCH_X86_64 ? Bits : 0);
        lhs >>= static_cast<int>(clamped_shift);
        return GINT_ARCH_X86_64 || in_range ? lhs : shifted_out_value(lhs);
    }

    template <size_t L = limbs, typename std::enable_if<(L > 4), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, unsigned n) noexcept
    {
        return shift_right_unsigned_value(lhs, n);
    }

    template <size_t L = limbs, typename std::enable_if<(L == 4 && !std::is_same<size_t, unsigned>::value), int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, size_t n) noexcept
    {
        if (GINT_UNLIKELY(n >= Bits))
            return shifted_out_value(lhs);
        return lhs >> static_cast<unsigned>(n);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value && !std::is_same<T, int>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator<<(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<false>(lhs, lhs.storage_, n);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value && !std::is_same<T, int>::value, int>::type = 0>
    GINT_CONSTEXPR14 friend integer operator>>(const integer & lhs, T n) noexcept
    {
        return shift_integral_value<true>(lhs, lhs.storage_, n);
    }

    // Multiplication is left non-constexpr due to helper internals
    friend integer operator*(const integer & lhs, const integer & rhs) noexcept { return multiply_value(lhs.storage_, rhs.storage_); }

    friend integer operator*(integer lhs, limb_type rhs) noexcept
    {
        lhs *= rhs;
        return lhs;
    }

    friend integer operator*(limb_type lhs, integer rhs) noexcept { return rhs * lhs; }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_FORCE_INLINE integer operator*(integer lhs, T rhs) noexcept
    {
        return lhs.multiply_scalar(lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend integer operator*(integer lhs, T rhs) noexcept
    {
        lhs *= integer(rhs);
        return lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend integer operator*(T lhs, integer rhs) noexcept
    {
        return rhs * lhs;
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(inline_dividend lhs, const integer & rhs)
    {
        return Division::div_unsigned_256(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator/(inline_dividend_128 lhs, const integer & rhs)
    {
        return Division::template dispatch_scalar<false, is_signed, is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(regular_dividend lhs, const integer & rhs)
    {
#if !GINT_DETAIL_X86_64_CLANG
        limb_type positive_limb_divisor;
        if (Division::positive_single_limb_value(rhs, positive_limb_divisor))
        {
            GINT_DIVZERO_CHECK(positive_limb_divisor == 0);
            return Division::div_by_positive_limb(lhs, positive_limb_divisor);
        }
#endif

        int positive_pow_bit;
        if (Division::positive_power_of_two_fastpath_divisor(rhs, positive_pow_bit))
            return Division::div_by_positive_power_of_two(lhs, positive_pow_bit);

        bool lhs_neg = false;
        bool rhs_neg = false;
        bool lhs_is_min = false;
        bool rhs_is_min = false;
        integer divisor = rhs;
        if (std::is_same<Signed, signed>::value)
        {
            lhs_neg = lhs.storage_.limb(limbs - 1) >> 63;
            rhs_neg = divisor.storage_.limb(limbs - 1) >> 63;
            const limb_type min_magnitude = static_cast<limb_type>(1ULL << 63);
            // Check the full min pattern only after the high limb matches it.
            if (lhs_neg)
            {
                if (GINT_UNLIKELY(lhs.storage_.limb(limbs - 1) == min_magnitude && is_min_value(lhs)))
                    lhs_is_min = true;
                else
                    negate_in_place(lhs);
            }
            // Apply the same high-limb gate to the divisor.
            if (rhs_neg)
            {
                if (GINT_UNLIKELY(divisor.storage_.limb(limbs - 1) == min_magnitude && is_min_value(divisor)))
                    rhs_is_min = true;
                else
                    negate_in_place(divisor);
            }
            if (GINT_UNLIKELY(lhs_is_min || rhs_is_min))
                return Division::div_unsigned_path(lhs, divisor, lhs_neg != rhs_neg);
        }
        integer result;
        size_t divisor_limbs = limbs;
        while (divisor_limbs > 0 && divisor.storage_.limb(divisor_limbs - 1) == 0)
            --divisor_limbs;
        GINT_DIVZERO_CHECK(divisor_limbs == 0);
        bool small_divisor = divisor_limbs == 1;
        if (small_divisor)
        {
            // single-limb divisor: use fast division/remainder routine
            Division::div_mod_small(lhs, divisor.storage_.limb(0), result);
        }
        else
        {
            int pow_bit;
            if (Division::is_power_of_two(divisor, pow_bit))
            {
                // power-of-two divisor turns into a simple shift
                result = lhs >> pow_bit;
            }
            else if (divisor_limbs == 2)
            {
                // Specialized fast path: two-limb divisor
                result = Division::div_large_2(lhs, divisor);
            }
            else if (divisor_limbs == 3)
            {
                // Specialized fast path: three-limb divisor
                result = Division::div_large_3(lhs, divisor);
            }
            else if (limbs == 4 && divisor_limbs == 4)
            {
                // Specialized fast path: full-width 256-bit divisor produces a single quotient limb.
                result = Division::div_large_4(lhs, divisor);
            }
            else
            {
                // Dispatch general multi-limb division, including equal-length quotient estimation.
                result = Division::div_large(lhs, divisor, divisor_limbs);
            }
        }
        if (std::is_same<Signed, signed>::value && lhs_neg != rhs_neg)
            negate_in_place(result);
        return result;
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, limb_type rhs) { return Division::divide(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, signed_limb_type rhs) { return Division::divide(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY GINT_FORCE_INLINE integer operator%(inline_dividend_128 lhs, const integer & rhs)
    {
        return Division::template dispatch_scalar<true, is_signed, is_signed>(lhs.storage_.value_, rhs.storage_.value_);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator/(limb_type lhs, integer rhs)
    {
        return Division::template reverse_scalar<false>(lhs, rhs);
    }

    friend GINT_HIDDEN_VISIBILITY integer operator%(regular_mod_dividend lhs, const integer & rhs) { return Division::modulo(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, limb_type rhs) { return Division::remainder(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, signed_limb_type rhs) { return Division::remainder(lhs, rhs); }

    friend GINT_HIDDEN_VISIBILITY integer operator%(limb_type lhs, integer rhs)
    {
        return Division::template reverse_scalar<true>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        return Division::divide(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        return Division::template reverse_scalar<false>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<false>(rhs))
            return integer(); // finite / ±inf -> 0
        integer div(rhs);
        GINT_DIVZERO_CHECK(div.is_zero());
        return lhs / div;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator/(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<false>(lhs))
            GINT_THROW(std::domain_error("infinite dividend"));
        GINT_DIVZERO_CHECK(rhs.is_zero());
        return integer(lhs) / rhs;
    } // LCOV_EXCL_LINE

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(scalar_mod_dividend lhs, T rhs)
    {
        return Division::remainder(lhs, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        return Division::template reverse_scalar<true>(lhs, rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(integer lhs, T rhs)
    {
        if (infinite_divmod_operand<true>(rhs))
            return lhs; // finite % ±inf -> lhs
        integer div(rhs);
        GINT_MODZERO_CHECK(div.is_zero());
        return lhs % div;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_HIDDEN_VISIBILITY integer operator%(T lhs, integer rhs)
    {
        if (infinite_divmod_operand<true>(lhs))
            GINT_THROW(std::domain_error("infinite dividend in modulo"));
        return integer(lhs) % rhs;
    } // LCOV_EXCL_LINE

    friend constexpr bool operator==(const integer & lhs, const integer & rhs) noexcept
    {
        return equal_storage(lhs.storage_, rhs.storage_);
    }

    friend constexpr bool operator!=(const integer & lhs, const integer & rhs) noexcept { return !(lhs == rhs); }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator==(const integer & lhs, T rhs) noexcept
    {
        return equal_scalar(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs == rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend constexpr bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs == rhs);
    }

    // Compare a non-negative wide integer against a non-negative floating point
    // value by aligning exponents and comparing significands:
    // 1) Decompose rhs_abs = m * 2^e via frexp, with 0.5 <= m < 1.
    // 2) Let hb be the highest set bit of lhs_abs; compare hb with e-1. If they
    //    differ, the one with larger exponent wins.
    // 3) Use the leading p bits of lhs_abs as its significand (p = digits),
    //    or left-align its low limbs if it has fewer than p bits.
    // 4) Compare the significands. On a tie, a fractional tail makes rhs_abs
    //    larger, or any discarded low bit makes lhs_abs larger.
    template <typename T>
    static int compare_with_float_abs(const integer & lhs_abs, T rhs_abs) noexcept
    {
        // Both are non-negative.
        if (lhs_abs.is_zero())
            return rhs_abs == T(0) ? 0 : -1;
        int e = 0;
        T m = std::frexp(rhs_abs, &e); // rhs_abs = m * 2^e, 0.5<=m<1
        if (m == T(0))
            return 1; // lhs_abs > 0 > rhs_abs
        int hb = lhs_abs.highest_bit();
        int k = e - 1; // index of highest set bit of rhs_abs
        if (hb != k)
            return hb < k ? -1 : 1;
        const int p = std::numeric_limits<T>::digits;
        int shift = hb - (p - 1);
        unsigned __int128 sigA;
        if (shift > 0)
            sigA = binary_float_significand<T>(lhs_abs, shift);
        else
        {
            if (limbs >= 2)
                sigA = (static_cast<unsigned __int128>(lhs_abs.storage_.limb(1)) << 64) | lhs_abs.storage_.limb(0);
            else
                sigA = lhs_abs.storage_.limb(0);
            if (shift < 0)
                sigA <<= -shift;
        }
        if (p < 128)
            sigA &= ((static_cast<unsigned __int128>(1) << p) - 1);
        T scaled_rhs = std::ldexp(m, p);
        unsigned __int128 sigB = static_cast<unsigned __int128>(scaled_rhs);
        if (sigA < sigB)
            return -1;
        if (sigA > sigB)
            return 1;
        if (shift <= 0)
        {
            // If rhs has any fractional beyond p bits, then rhs > lhs.
            T frac = scaled_rhs - std::floor(scaled_rhs);
            return (frac > T(0)) ? -1 : 0;
        }
        return has_any_bit_below(lhs_abs, shift) ? 1 : 0;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator==(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator==(T lhs, const integer & rhs) noexcept
    {
        return rhs == lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator!=(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) != float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator!=(T lhs, const integer & rhs) noexcept
    {
        return rhs != lhs;
    }

    GINT_CONSTEXPR14 friend bool operator<(const integer & lhs, const integer & rhs) noexcept
    {
        return less_storage(lhs.storage_, rhs.storage_);
    }

    GINT_CONSTEXPR14 friend bool operator>(const integer & lhs, const integer & rhs) noexcept { return rhs < lhs; }

    GINT_CONSTEXPR14 friend bool operator<=(const integer & lhs, const integer & rhs) noexcept { return !(rhs < lhs); }

    GINT_CONSTEXPR14 friend bool operator>=(const integer & lhs, const integer & rhs) noexcept { return !(lhs < rhs); }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<(const integer & lhs, T rhs) noexcept
    {
        return less_scalar<false>(lhs, lhs.storage_, rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<(T lhs, const integer & rhs) noexcept
    {
        return less_scalar<true>(rhs, rhs.storage_, lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>(const integer & lhs, T rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<=(const integer & lhs, T rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return !(rhs < lhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>=(const integer & lhs, T rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, typename std::enable_if<detail::is_integral<T>::value, int>::type = 0>
    friend GINT_CONSTEXPR14 bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return !(lhs < rhs);
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend GINT_FORCE_INLINE bool operator<(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::less;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<(T lhs, const integer & rhs) noexcept
    {
        return rhs > lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>(const integer & lhs, T rhs) noexcept
    {
        return compare_with_float(lhs, rhs) == float_order::greater;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>(T lhs, const integer & rhs) noexcept
    {
        return rhs < lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::less || order == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator<=(T lhs, const integer & rhs) noexcept
    {
        return rhs >= lhs;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>=(const integer & lhs, T rhs) noexcept
    {
        const float_order order = compare_with_float(lhs, rhs);
        return order == float_order::greater || order == float_order::equal;
    }

    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    friend bool operator>=(T lhs, const integer & rhs) noexcept
    {
        return rhs <= lhs;
    }

    GINT_CONSTEXPR14 friend integer operator~(integer v) noexcept
    {
        invert(v.storage_);
        return v;
    }

    GINT_CONSTEXPR14 friend integer operator-(const integer & v) noexcept { return negate(v.storage_); }

    GINT_CONSTEXPR14 friend integer operator+(const integer & v) noexcept { return v; }

    template <size_t OtherBits, typename OtherSigned>
    friend divmod_result<integer<OtherBits, OtherSigned>>
    divmod(const integer<OtherBits, OtherSigned> &, const integer<OtherBits, OtherSigned> &);

    friend std::string to_string<>(const integer & v);
    friend std::string detail::to_base_string<>(const integer & v, unsigned base, bool uppercase);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> from_string(const std::string & text, unsigned base);
    template <size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_string_range(const char * begin, const char * end, unsigned base);
    template <unsigned BitsPerDigit, size_t OtherBits, typename OtherSigned>
    friend integer<OtherBits, OtherSigned> detail::parse_power_of_two_range(const char * begin, const char * end);

private:
    template <typename T>
    static GINT_FORCE_INLINE integer multiply_scalar(native_storage & storage, T rhs) noexcept
    {
        return integer(storage.value_ * static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    GINT_FORCE_INLINE integer multiply_scalar(detail::integer_storage<B> & storage, T rhs) noexcept
    {
        if (!is_limb_scalar<T>::value)
            return *this * integer(rhs);
        multiply_limb_scalar(storage, rhs, std::is_signed<T>{});
        return *this;
    }

    template <typename T, typename IsSigned>
    static GINT_FORCE_INLINE void multiply_limb_scalar(native_storage & storage, T rhs, IsSigned) noexcept
    {
        storage.value_ *= static_cast<u128>(rhs);
    }

    template <size_t B, typename T>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, T rhs, std::false_type) noexcept
    {
#if GINT_DETAIL_AARCH64_CLANG_CARRY_BUILTINS
        if (limbs == 4 && sizeof(T) == sizeof(limb_type))
        {
            detail::mul_limbs4_by_u64_in_place(storage.words, rhs);
            return;
        }
#endif
        detail::mul_limb<limbs>(storage.words, rhs);
    }

    template <size_t B>
    static GINT_FORCE_INLINE void multiply_limb_scalar(detail::integer_storage<B> & storage, int64_t rhs, std::true_type) noexcept
    {
        if (limbs == 1)
            storage.words[0] *= static_cast<limb_type>(rhs);
        else
        {
            if (limbs > 4 && GINT_UNLIKELY(detail::limbs_zero_above<limbs>(storage.words, 1)))
            {
                // An unsigned limb times a signed 64-bit scalar fits in 128 bits.
                const auto product = static_cast<unsigned __int128>(storage.words[0]) * static_cast<unsigned __int128>(rhs);
                detail::store_u128(storage.words, product);
                if (rhs < 0)
                {
                    const limb_type fill = limb_type(0) - static_cast<limb_type>(product >> 127);
                    for (size_t i = 2; i < limbs; ++i)
                        storage.words[i] = fill;
                }
                return;
            }
            const limb_type bits = static_cast<limb_type>(rhs);
            // Taking the magnitude in the unsigned domain also handles INT64_MIN.
            const limb_type magnitude = rhs < 0 ? limb_type(0) - bits : bits;
            multiply_limb_scalar(storage, magnitude, std::false_type{});
            if (rhs < 0)
                negate_in_place(storage);
        }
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

    static inline integer parse_decimal_range(const char * begin, const char * end, bool negative);
    static integer parse_multiply_add_range(const char * begin, const char * end, unsigned base, bool negative);

    template <typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return integer(lhs.value_ & static_cast<u128>(rhs));
    }

    template <size_t B, typename T>
    static GINT_CONSTEXPR14 integer and_scalar(const integer & lhs, const detail::integer_storage<B> &, T rhs) noexcept
    {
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
    static GINT_CONSTEXPR14 void add_sub_assign(detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        if (Subtract)
            detail::sub_limbs<limbs>(lhs.words, rhs.words);
        else
            detail::add_limbs<limbs>(lhs.words, rhs.words);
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
        if (!Subtract)
            detail::add_limbs_copy<limbs>(result.storage_.words, lhs.words, rhs.words);
        else if (
            detail::use_limb_sub_for_small_rhs<limbs>()
            && (rhs.words[limbs >= 4 ? 1 : 0] | rhs.words[limbs >= 4 ? 2 : 0] | rhs.words[limbs >= 4 ? 3 : 0]) == 0)
            detail::sub_limbs4_by_limb(result.storage_.words, lhs.words, rhs.words[0]);
        else
            detail::sub_limbs_copy<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Subtract>
    static constexpr integer add_sub_copy(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(Subtract ? lhs.value_ - rhs.value_ : lhs.value_ + rhs.value_);
    }

    static void multiply_assign(native_storage & lhs, const native_storage & rhs) noexcept { lhs.value_ *= rhs.value_; }

    template <size_t B>
    void multiply_assign(detail::integer_storage<B> &, const detail::integer_storage<B> & rhs) noexcept
    {
        *this = multiply_value(storage_, rhs);
    }

    static integer multiply_value(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return integer(lhs.value_ * rhs.value_);
    }

    template <size_t B>
    static integer multiply_value(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        integer<B, Signed> result(uninitialized_tag{});
#if GINT_DETAIL_X86_64_GCC
        if (limbs > 4 && GINT_UNLIKELY(lhs.words[limbs - 1] == 0 || rhs.words[limbs - 1] == 0)
            && detail::mul_try_single_limb_operand<limbs>(result.storage_.words, lhs.words, rhs.words))
            return result;
#endif
        // Dispatch to the limb-wise multiplication routine which selects the
        // appropriate algorithm based on operand size.
        detail::mul_limbs_result<limbs>(result.storage_.words, lhs.words, rhs.words);
        return result;
    }

    template <bool Decrement, size_t B>
    static GINT_CONSTEXPR14 void step(detail::integer_storage<B> & storage) noexcept
    {
        for (size_t i = 0; i < limbs; ++i)
        {
            if (Decrement ? storage.words[i]-- != 0 : ++storage.words[i] != 0)
                break;
        }
    }

    template <bool Decrement>
    static GINT_CONSTEXPR14 void step(native_storage & storage) noexcept
    {
        storage.value_ = Decrement ? storage.value_ - 1 : storage.value_ + 1;
    }

    template <size_t B>
    static GINT_CONSTEXPR14 integer negate(const detail::integer_storage<B> & storage) noexcept
    {
        integer<B, Signed> result(storage);
        negate_in_place(result.storage_);
        return result;
    }

    static constexpr integer negate(const native_storage & storage) noexcept { return integer(-storage.value_); }

    static constexpr bool equal_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
        return lhs.value_ == rhs.value_;
    }

    template <size_t B>
    static constexpr bool equal_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
#if GINT_HAS_IS_CONSTANT_EVALUATED && __cplusplus >= 201402L && !GINT_GCC_TUNED_PATHS
        if (!__builtin_is_constant_evaluated() && limbs == 16)
            return detail::limbs_equal_runtime_1024(lhs.words, rhs.words);
#endif
        return detail::limbs_equal<limbs - 1>::eval(lhs, rhs);
    }

    template <typename T>
    static constexpr bool equal_scalar(const integer &, const native_storage & lhs, T rhs) noexcept
    {
        return lhs.value_ == static_cast<u128>(rhs) && (!is_signed || !std::is_same<T, u128>::value || static_cast<s128>(lhs.value_) >= 0);
    }

    template <size_t B, typename T>
    static constexpr bool equal_scalar(const integer & lhs, const detail::integer_storage<B> & storage, T rhs) noexcept
    {
        return is_int64_with_int128<T>()
            ? static_cast<signed_limb_type>(storage.words[0]) == static_cast<s128>(rhs)
            : !outside_uint64_operand_range(rhs) && !needs_unsigned_signed_promotion(rhs) && lhs == integer(rhs);
    }

    static GINT_CONSTEXPR14 bool less_storage(const native_storage & lhs, const native_storage & rhs) noexcept
    {
#if GINT_DETAIL_AARCH64_GCC
        // Bias signed values into unsigned order, then read the borrow.
        // GCC lowers a plain 128-bit comparison to branches.
        constexpr u128 bias = is_signed ? u128(1) << 127 : 0;
        u128 difference = 0;
        return __builtin_sub_overflow(lhs.value_ ^ bias, rhs.value_ ^ bias, &difference);
#else
        return static_cast<native128>(lhs.value_) < static_cast<native128>(rhs.value_);
#endif
    }

    template <size_t B>
    static GINT_CONSTEXPR14 bool less_storage(const detail::integer_storage<B> & lhs, const detail::integer_storage<B> & rhs) noexcept
    {
        if (std::is_same<Signed, signed>::value)
        {
            bool lhs_neg = lhs.words[limbs - 1] >> 63;
            bool rhs_neg = rhs.words[limbs - 1] >> 63;
            if (lhs_neg != rhs_neg)
                return lhs_neg;
        }
        for (size_t i = limbs; i-- > 0;)
        {
            if (lhs.words[i] != rhs.words[i])
                return lhs.words[i] < rhs.words[i];
        }
        return false;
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
        if (is_int64_with_int128<T>())
        {
            const s128 extended = static_cast<signed_limb_type>(storage.limb(0));
            return Reverse ? s128(scalar) < extended : extended < s128(scalar);
        }
        if (outside_uint64_operand_range(scalar))
            return Reverse ? detail::is_signed<T>::value && s128(scalar) < 0 : scalar > 0;
        if (needs_unsigned_signed_promotion(scalar))
            return Reverse ? promoted_signed_type(scalar) < promoted_signed_type(value)
                           : promoted_signed_type(value) < promoted_signed_type(scalar);
        return Reverse ? integer(scalar) < value : value < integer(scalar);
    }

    enum class float_order
    {
        less = -1,
        equal,
        greater,
        unordered
    };

    template <typename Float>
    using use_ieee_binary = std::integral_constant<bool, Bits == 128 && detail::ieee_binary<Float>::enabled>;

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

        const u128 raw = lhs.storage_.value_;
        const bool lhs_negative = is_signed && static_cast<s128>(raw) < 0;
        const bool rhs_negative = fields.negative() && !fields.is_zero();
        if (lhs_negative != rhs_negative)
            return lhs_negative ? float_order::less : float_order::greater;

        const int shift = fields.significand_shift();
        const u128 magnitude = lhs_negative ? -raw : raw;
        int order = -1;
        if (shift < 128 - format::fraction_bits)
        {
            const u128 truncated = fields.truncated_magnitude(shift);
            order = magnitude < truncated || (magnitude == truncated && fields.has_fractional_bits(shift)) ? -1 : magnitude != truncated;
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
        const u128 magnitude = fields.truncated_magnitude(fields.significand_shift());
        storage_.value_ = fields.negative() ? -magnitude : magnitude;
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
        for (size_t i = 0; i < limbs; ++i)
            if (storage_.limb(i) != 0)
                return false;
        return true;
    }

    int highest_bit() const noexcept
    {
        for (int i = static_cast<int>(limbs) - 1; i >= 0; --i)
        {
            if (storage_.limb(i))
                return i * 64 + 63 - __builtin_clzll(storage_.limb(i));
        }
        return -1;
    }

    static bool test_bit(const integer & value, int bit) noexcept
    {
        return bit >= 0 && bit < static_cast<int>(Bits) && ((value.storage_.limb(static_cast<size_t>(bit) / 64) >> (bit % 64)) & 1);
    }

    static bool has_any_bit_below(const integer & value, int bit) noexcept
    {
        if (bit <= 0)
            return false;
        size_t full_limbs = static_cast<size_t>(bit) / 64;
        const unsigned rem = static_cast<unsigned>(bit % 64);
        if (full_limbs > limbs)
            full_limbs = limbs;
        for (size_t i = 0; i < full_limbs; ++i)
            if (value.storage_.limb(i))
                return true;
        if (full_limbs < limbs && rem != 0)
        {
            const limb_type mask = (limb_type(1) << rem) - 1;
            return (value.storage_.limb(full_limbs) & mask) != 0;
        }
        return false;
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
    Float to_binary_float() const noexcept
    {
#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
        return to_binary_float<Float>(use_ieee_binary<Float>{});
#else
        return to_binary_float<Float>(std::false_type{});
#endif
    }

#if GINT_ARCH_AARCH64 || (GINT_ARCH_X86_64 && defined(__SSE2__))
    template <typename Float>
    Float to_binary_float(std::true_type) const noexcept
    {
        const u128 raw = storage_.value_;
        // Complementing a negative value gives its magnitude minus one, the
        // bound needed to fit the packed value in the signed hardware input.
        const u128 bound = is_signed ? raw ^ u128(static_cast<s128>(raw) >> 127) : raw;
        const auto low = static_cast<limb_type>(raw);
        const auto high = static_cast<limb_type>(bound >> 64);
        if (bound <= u128(std::numeric_limits<int64_t>::max()))
            return detail::round_i64_to_binary<Float>(static_cast<int64_t>(low));

        const int scale = high ? 65 - __builtin_clzll(high) : 1;
        // Jam inexact results to the odd neighbor. For a negative input,
        // arithmetic shift starts at the lower neighbor, so setting the low
        // bit selects the same odd integer as truncating the magnitude first.
        const u128 shifted = is_signed ? u128(static_cast<s128>(raw) >> scale) : raw >> scale;
        const bool sticky = is_signed ? (low << (64 - scale)) != 0 : (raw & ((u128(1) << scale) - 1)) != 0;
        const auto packed = static_cast<int64_t>(static_cast<limb_type>(shifted) | sticky);
        return detail::scale_binary(detail::round_i64_to_binary<Float>(packed), detail::ieee_binary<Float>::power_of_two(scale));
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

            Float res = 0;
            for (size_t i = limbs; i-- > 0;)
            {
                res = std::ldexp(res, 64);
                res += static_cast<Float>(mag.storage_.limb(i));
            }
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

    template <typename T>
    static constexpr bool fits_signed_limb(T value) noexcept
    {
        return sizeof(T) <= sizeof(limb_type)
            && (!detail::is_unsigned<T>::value || value <= static_cast<T>(std::numeric_limits<signed_limb_type>::max()));
    }

    template <typename T>
    static constexpr bool uses_unsigned_limb_divisor() noexcept
    {
        return GINT_ARCH_X86_64 && limbs > 2 && std::is_same<Signed, unsigned>::value && detail::is_unsigned<T>::value
            && sizeof(T) <= sizeof(limb_type);
    }

    template <bool Remainder, typename T>
    static GINT_FORCE_INLINE bool infinite_divmod_operand(T value)
    {
        if (std::isnan(value))
            GINT_THROW(std::domain_error(Remainder ? "modulo by NaN" : "division by NaN"));
        return std::isinf(value);
    }

    template <typename T>
    static constexpr bool outside_uint64_operand_range(T value) noexcept
    {
        return Bits == 64 && std::is_same<Signed, unsigned>::value && sizeof(T) > sizeof(limb_type)
            && value != static_cast<T>(static_cast<limb_type>(value));
    }

    template <typename T>
    static constexpr bool is_int64_with_int128() noexcept
    {
        return Bits == 64 && std::is_same<Signed, signed>::value && std::is_same<T, __int128>::value;
    }

    static constexpr size_t promoted_signed_bits = Bits < 256 ? 256 : Bits;
    using promoted_signed_type = integer<promoted_signed_bits, signed>;

    template <typename T>
    static constexpr bool needs_unsigned_signed_promotion(T value) noexcept
    {
        return std::is_same<Signed, signed>::value && detail::is_unsigned<T>::value && Bits < 256
            && static_cast<unsigned __int128>(value) >= detail::signed_promotion_limit<Bits>::value();
    }

    static GINT_FORCE_INLINE void negate_in_place(integer & v) noexcept { negate_in_place(v.storage_); }

    static GINT_CONSTEXPR14 void negate_in_place(native_storage & storage) noexcept { storage.value_ = -storage.value_; }

    template <size_t B>
    static GINT_CONSTEXPR14 GINT_FORCE_INLINE void negate_in_place(detail::integer_storage<B> & storage) noexcept
    {
        limb_type carry = 1;
        for (size_t i = 0; i < limbs; ++i)
        {
            const limb_type inv = ~storage.words[i];
            const limb_type sum = inv + carry;
            storage.words[i] = sum;
            carry = carry && (sum == 0);
        }
    }

    static bool is_min_value(const integer & v) noexcept
    {
        if (!std::is_same<Signed, signed>::value)
            return false;
        if (v.storage_.limb(limbs - 1) != static_cast<limb_type>(1ULL << 63))
            return false;
        for (size_t i = 0; i + 1 < limbs; ++i)
        {
            if (v.storage_.limb(i) != 0)
                return false;
        }
        return true;
    }

    storage_type storage_;
};

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
