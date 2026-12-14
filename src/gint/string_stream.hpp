#pragma once

#include "integer.hpp"

#if GINT_DETAIL_EXCEPTIONS_ENABLED && defined(__GLIBCXX__)
#    include <cxxabi.h>
#endif

// Decimal/base conversion, string parsing, and stream output for integers.

namespace gint
{
inline namespace GINT_DETAIL_CONFIG_NAMESPACE
{

//=== String and stream definitions =========================================
namespace detail
{
inline void write_decimal_pair(char * pos, unsigned pair) noexcept
{
    static constexpr char pairs[] = "00010203040506070809101112131415161718192021222324"
                                    "25262728293031323334353637383940414243444546474849"
                                    "50515253545556575859606162636465666768697071727374"
                                    "75767778798081828384858687888990919293949596979899";
    pos[0] = pairs[2 * pair];
    pos[1] = pairs[2 * pair + 1];
}

template <unsigned Width>
GINT_FORCE_INLINE char * write_decimal_chunk(char * end, uint64_t value) noexcept
{
    char * pos = end;
    while (Width ? end - pos + 3 < Width : value >= 1000)
    {
        const unsigned block = static_cast<unsigned>(value % 10000);
        value /= 10000;
        pos -= 4;
        write_decimal_pair(pos, block / 100);
        write_decimal_pair(pos + 2, block % 100);
    }
    if (Width || value >= 10)
    {
        pos -= 2;
        write_decimal_pair(pos, static_cast<unsigned>(value % 100));
        value /= 100;
    }
    if (Width || value || pos == end)
        *--pos = static_cast<char>('0' + value);
    return pos;
}

template <size_t Bits, typename Signed>
inline char * write_decimal(char * end, const integer<Bits, Signed> & v) noexcept
{
    using Int = integer<Bits, unsigned>;
    using Division = detail::division_ops<Bits, unsigned>;
    const bool neg = std::is_same<Signed, signed>::value && v < 0;
    Int tmp(v);
    if (neg)
        tmp = -tmp;
    constexpr uint64_t base = UINT64_C(10000000000000000000);
    char * pos = end;
    while (tmp > UINT64_MAX)
    {
        const uint64_t rem = Division::template div_mod_small_constant<base>(tmp, tmp);
        pos = detail::write_decimal_chunk<19>(pos, rem);
    }
    pos = detail::write_decimal_chunk<0>(pos, static_cast<uint64_t>(tmp));
    if (neg)
        *--pos = '-';
    return pos;
}
} // namespace detail

template <size_t Bits, typename Signed>
inline std::string to_string(const integer<Bits, Signed> & v)
{
    char buffer[Bits / 3 + 2];
    char * const end = buffer + sizeof(buffer);
    return std::string(detail::write_decimal(end, v), end);
}

namespace detail
{
inline unsigned string_digit_value(char c) noexcept
{
    // Zero marks invalid input. Valid ASCII entries store digit + 1,
    // so subtracting 1u maps every other byte outside the range 0..35.
    static constexpr unsigned char digits[256]
        = {0, 0, 0, 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 0,
           0, 0, 0, 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 0,  0,  0, 0,
           0, 0, 0, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 0, 0,
           0, 0, 0, 0,  11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};
    return digits[static_cast<unsigned char>(c)] - 1u;
}

inline void detect_parse_base(const char * end, const char *& pos, unsigned & base)
{
    if (base != 0 && (base < 2 || base > 36))
        GINT_THROW(std::invalid_argument("gint::from_string invalid base"));

    const bool leading_zero = end - pos >= 2 && pos[0] == '0';
    const char prefix = leading_zero ? pos[1] : 0;
    if ((prefix == 'x' || prefix == 'X') && (base == 0 || base == 16))
    {
        base = 16;
        pos += 2;
    }
    else if ((prefix == 'b' || prefix == 'B') && (base == 0 || base == 2))
    {
        base = 2;
        pos += 2;
    }
    else if (base == 0)
        base = leading_zero ? 8 : 10;
}

inline std::streamsize stream_padding_offset(const char * text, std::streamsize size, std::ios_base::fmtflags align) noexcept
{
    if (align == std::ios_base::left)
        return size;
    if (align != std::ios_base::internal || !size)
        return 0;
    if (text[0] == '-' || text[0] == '+')
        return 1;
    if (size >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        return 2;
    return 0;
}

inline bool write_stream_padding(std::streambuf & buffer, std::streamsize count, char fill)
{
    char block[1024];
    const std::streamsize capacity = sizeof(block);
    std::memset(block, fill, static_cast<size_t>(count < capacity ? count : capacity));
    while (count > 0)
    {
        const std::streamsize n = count < capacity ? count : capacity;
        if (buffer.sputn(block, n) != n)
            return false;
        count -= n;
    }
    return true;
}

#if GINT_DETAIL_EXCEPTIONS_ENABLED
inline void set_stream_badbit(std::ostream & out) noexcept
{
    if (out.bad())
        return;
    // Preserve the original exception, including with the old ABI failure
    // type thrown by libstdc++ on GCC 5/6 with the new ABI (PR66145).
    try
    {
        out.setstate(std::ios_base::badbit);
    }
    catch (...)
    {
    }
}

#    if defined(__GLIBCXX__)
// A pthread cancellation is a foreign exception. GCC's null reference check
// misdiagnoses its ABI catch binding even though the reference is never used.
#        if !defined(__clang__) && __GNUC__ >= 8
__attribute__((no_sanitize("null")))
#        elif !defined(__clang__) && __GNUC__ >= 5
__attribute__((no_sanitize_undefined))
#        endif
inline void
rethrow_stream_cancellation()
{
    try
    {
        throw;
    }
    catch (__cxxabiv1::__forced_unwind &)
    {
        throw;
    }
    catch (...)
    {
    }
}
#    endif
#endif

inline std::ostream & write_formatted_string(std::ostream & out, const char * text, std::streamsize size)
{
    const std::streamsize width = out.width(0);

#if GINT_DETAIL_EXCEPTIONS_ENABLED
    if (!out.good())
    {
        // Preserve the standard library's sentry behavior on entry to a failed stream.
        const std::ostream::sentry sentry(out);
        return out;
    }

    try
    {
#endif
        std::ostream::sentry sentry(out);
        if (!sentry)
            return out;

        const std::streamsize padding = width > size ? width - size : 0;
        const std::streamsize before = padding ? stream_padding_offset(text, size, out.flags() & std::ios_base::adjustfield) : 0;
        std::streambuf & buffer = *out.rdbuf();
        if ((before && buffer.sputn(text, before) != before) || (padding && !write_stream_padding(buffer, padding, out.fill()))
            || (before != size && buffer.sputn(text + before, size - before) != size - before))
            out.setstate(std::ios_base::badbit);
#if GINT_DETAIL_EXCEPTIONS_ENABLED
    }
    catch (...)
    {
        set_stream_badbit(out);
        if (out.exceptions() & std::ios_base::badbit)
            throw;
#    if defined(__GLIBCXX__)
        rethrow_stream_cancellation();
#    endif
    }
#endif
    return out;
}

template <unsigned D>
GINT_FORCE_INLINE uint64_t format_digit_group(uint32_t word, bool uppercase) noexcept
{
    constexpr uint64_t ones = UINT64_C(0x0101010101010101);
    if (D == 1)
        return '0' * ones + (((word & 255) * UINT64_C(0x8040201008040201) >> 7) & ones);
    constexpr uint64_t mask4 = ((UINT64_C(1) << (4 * D)) - 1) * UINT64_C(0x0000000100000001);
    constexpr uint64_t mask2 = ((UINT64_C(1) << (2 * D)) - 1) * UINT64_C(0x0001000100010001);
    constexpr uint64_t mask = ((1u << D) - 1) * ones;
    uint64_t lanes = word & ((UINT64_C(1) << (8 * D)) - 1);
    lanes = (lanes | (lanes << (4 * (8 - D)))) & mask4;
    lanes = (lanes | (lanes << (2 * (8 - D)))) & mask2;
    lanes = (lanes | (lanes << (8 - D))) & mask;
    if (D == 4)
        lanes += (((lanes + 6 * ones) >> 4) & ones) * ((uppercase ? 'A' : 'a') - '0' - 10);
    return __builtin_bswap64(lanes + '0' * ones);
}

template <size_t Bits, unsigned D, typename Storage>
inline char * write_bit_groups(char * end, const Storage & value, size_t high, bool uppercase) noexcept
{
    // The caller provides at least Bits bytes. Write complete groups of
    // eight and return the first significant digit, skipping any padding.
    const size_t count = high / D + 1;
    if (count <= 8)
    {
        const uint64_t digits = format_digit_group<D>(static_cast<uint32_t>(value.limb(0)), uppercase);
        std::memcpy(end - 8, &digits, 8);
        return end - count;
    }
    unsigned char bytes[Bits / 8 + 3];
    std::memcpy(bytes, &value, Bits / 8);
    std::memset(bytes + Bits / 8, 0, 3);
    for (size_t i = 0; i < count; i += 8)
    {
        uint32_t word;
        std::memcpy(&word, bytes + i / 8 * D, sizeof(word));
        const uint64_t digits = format_digit_group<D>(word, uppercase);
        std::memcpy(end - i - 8, &digits, 8);
    }
    return end - count;
}

template <size_t Bits, typename Signed>
inline char * write_base(char * end, const integer<Bits, Signed> & value, unsigned base, bool uppercase) noexcept
{
    if (base == 10)
        return write_decimal(end, value);

    const int high_bit = value.highest_bit();
    if (high_bit < 0)
    {
        *--end = '0';
        return end;
    }

    if (base == 16)
        return write_bit_groups<Bits, 4>(end, value.storage_, high_bit, uppercase);
    if (base == 8)
        return write_bit_groups<Bits, 3>(end, value.storage_, high_bit, false);
    return write_bit_groups<Bits, 1>(end, value.storage_, high_bit, false);
}

template <size_t Bits, typename Signed>
inline std::string to_base_string(const integer<Bits, Signed> & value, unsigned base, bool uppercase)
{
    char buffer[Bits];
    char * const end = buffer + sizeof(buffer);
    return std::string(write_base(end, value, base, uppercase), end);
}

template <unsigned D>
GINT_FORCE_INLINE uint32_t parse_digit_group(const char * p)
{
    constexpr uint64_t ones = UINT64_C(0x0101010101010101);
    constexpr uint64_t high = 128 * ones;
    constexpr uint64_t mask = ((1u << D) - 1) * ones;
    uint64_t bytes;
    std::memcpy(&bytes, p, 8);
    if (D == 4)
    {
        const uint64_t folded = bytes | 32 * ones;
        const uint64_t numeric = (bytes + (128 - '0') * ones) & ~(bytes + (127 - '9') * ones);
        const uint64_t letters = (folded + (128 - 'a') * ones) & ~(folded + (127 - 'f') * ones);
        if ((bytes | ~(numeric | letters)) & high)
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        bytes = (bytes & mask) + ((bytes >> 6) & ones) * 9;
    }
    else if ((bytes & ~mask) != '0' * ones)
        GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));

    if (D == 1)
        return static_cast<uint32_t>(((bytes & ones) * UINT64_C(0x8040201008040201)) >> 56);

    // Pack pairs of digits, then groups of four. The first input byte
    // supplies the most significant digit in the result.
    constexpr uint64_t mask2 = ((1u << (2 * D)) - 1) * UINT64_C(0x0001000100010001);
    constexpr uint64_t mask4 = ((1u << (4 * D)) - 1) * UINT64_C(0x0000000100000001);
    if (D != 4)
        bytes &= mask;
    const uint64_t pairs = ((bytes << D) | (bytes >> 8)) & mask2;
    const uint64_t groups = ((pairs << (2 * D)) | (pairs >> 16)) & mask4;
    return (static_cast<uint32_t>(groups) << (4 * D)) | static_cast<uint32_t>(groups >> 32);
}

template <unsigned D, size_t Bits, typename Signed>
GINT_FORCE_INLINE integer<Bits, Signed> parse_power_of_two_range(const char * begin, const char * end, bool negative)
{
    using Int = integer<Bits, Signed>;
    if (end - begin < 8)
    {
        // Every digit must fit in D bits. Accumulate out-of-range bits
        // so short strings only need one validation branch.
        uint32_t tail = 0, invalid = 0;
        while (begin != end)
        {
            const char c = *begin++;
            const unsigned digit = D == 4 ? string_digit_value(c) : unsigned(c) - '0';
            invalid |= digit;
            tail = (tail << D) | digit;
        }
        if (invalid >= (1u << D))
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        return Int(negative ? -int64_t(tail) : int64_t(tail));
    }
    if (end - begin <= 16)
    {
        const uint64_t lo = parse_digit_group<D>(end - 8);
        const size_t extra = end - begin - 8;
        const uint64_t word = extra ? (uint64_t(parse_digit_group<D>(begin)) << (D * extra)) | lo : lo;
        return Int(negative ? -__int128(word) : __int128(word));
    }
    unsigned char bytes[Bits / 8 + 7] = {};
    size_t offset = 0;
    while (end - begin > 16)
    {
        end -= 16;
        const uint64_t group = (uint64_t(parse_digit_group<D>(end)) << (8 * D)) | parse_digit_group<D>(end + 8);
        if (offset < Bits / 8)
            std::memcpy(bytes + offset, &group, sizeof(group));
        offset += 2 * D;
    }
    const uint64_t tail = end - begin <= 8
        ? parse_digit_group<D>(begin) >> (D * (8 - (end - begin)))
        : (uint64_t(parse_digit_group<D>(begin)) << (D * (end - begin - 8))) | parse_digit_group<D>(end - 8);
    if (offset < Bits / 8)
        std::memcpy(bytes + offset, &tail, sizeof(tail));
    Int result;
    std::memcpy(static_cast<void *>(&result.storage_), bytes, Bits / 8);
    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> parse_string_range(const char * begin, const char * end, unsigned base)
{
    if (begin == end)
        GINT_THROW(std::invalid_argument("gint::from_string empty string"));

    const char * pos = begin;
    bool negative = false;
    if (*pos == '+' || *pos == '-')
    {
        negative = *pos == '-';
        ++pos;
        if (pos == end)
            GINT_THROW(std::invalid_argument("gint::from_string sign without digits"));
    }

    detect_parse_base(end, pos, base);
    if (pos == end)
        GINT_THROW(std::invalid_argument("gint::from_string prefix without digits"));

    using Int = integer<Bits, Signed>;

    // Validate every digit even when the upper groups wrap out of the result.
    if (base == 2)
        return parse_power_of_two_range<1, Bits, Signed>(pos, end, negative);
    if (base == 8)
        return parse_power_of_two_range<3, Bits, Signed>(pos, end, negative);
    if (base == 16)
        return parse_power_of_two_range<4, Bits, Signed>(pos, end, negative);

    // Keep digit packing and chunked multiplication in separate code-generation units.
    if (base == 10)
        return Int::parse_decimal_range(pos, end, negative);
    return Int::parse_multiply_add_range(pos, end, base, negative);
}

GINT_FORCE_INLINE uint64_t parse_decimal_chunk(const char *& cursor, size_t count)
{
    uint64_t chunk = 0;
    // Each lane holds two, then four digits. The first non-digit sets a high bit.
    while (count >= 8)
    {
        uint64_t word;
        std::memcpy(&word, cursor, 8);
        cursor += 8;
        count -= 8;
        const uint64_t digits = word - UINT64_C(0x3030303030303030);
        if (GINT_UNLIKELY(((word + UINT64_C(0x4646464646464646)) | digits) & UINT64_C(0x8080808080808080)))
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        const uint64_t pairs = digits * 10 + (digits >> 8);
        constexpr uint64_t mask = UINT64_C(0x000000ff000000ff);
        const uint64_t even = (pairs & mask) * ((UINT64_C(1000000) << 32) + 100);
        const uint64_t odd = ((pairs >> 16) & mask) * ((UINT64_C(10000) << 32) + 1);
        chunk = chunk * 100000000 + ((even + odd) >> 32);
    }
    for (size_t i = 0; i < count; ++i)
    {
        const unsigned digit = static_cast<unsigned>(static_cast<unsigned char>(*cursor++)) - static_cast<unsigned>('0');
        if (digit >= 10u)
            GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
        chunk = chunk * 10u + digit;
    }
    return chunk;
}
} // namespace detail

template <size_t Bits, typename Signed>
GINT_X86_GCC_OUTLINE integer<Bits, Signed> integer<Bits, Signed>::parse_decimal_range(const char * cursor, const char * end, bool negative)
{
    constexpr limb_type decimal_chunk_base = UINT64_C(10000000000000000000);
    constexpr size_t decimal_chunk_digits = 19u;

    const size_t digits_left = static_cast<size_t>(end - cursor);
    if (digits_left <= decimal_chunk_digits)
    {
        const integer value(detail::parse_decimal_chunk(cursor, digits_left));
        return negative ? -value : value;
    }
    const size_t first_digits = 1u + (digits_left - 1u) % decimal_chunk_digits;
    const limb_type first = detail::parse_decimal_chunk(cursor, first_digits);

    integer result;
    result.storage_.set_limb(0, first);
    size_t used = first != 0 ? 1u : 0u;
    while (cursor != end)
    {
        const limb_type chunk = detail::parse_decimal_chunk(cursor, decimal_chunk_digits);
        mul_add_limb(result.storage_, decimal_chunk_base, chunk, used);
    }
    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
GINT_NOINLINE integer<Bits, Signed>
integer<Bits, Signed>::parse_multiply_add_range(const char * pos, const char * end, unsigned base, bool negative)
{
    const limb_type max_limb = std::numeric_limits<limb_type>::max();
    limb_type chunk_base = 1;
    size_t chunk_digits = 0;
    while (chunk_base <= max_limb / base)
    {
        chunk_base *= base;
        ++chunk_digits;
    }

    integer result;
    bool first_chunk = true;
    size_t used = limbs;
    size_t digits_left = static_cast<size_t>(end - pos);
    size_t current_chunk_digits = digits_left % chunk_digits;
    if (current_chunk_digits == 0)
        current_chunk_digits = chunk_digits;

    while (digits_left != 0)
    {
        limb_type chunk = 0;
        for (size_t i = 0; i < current_chunk_digits; ++i, ++pos)
        {
            const unsigned digit = detail::string_digit_value(*pos);
            if (digit >= base)
                GINT_THROW(std::invalid_argument("gint::from_string invalid digit"));
            chunk = chunk * base + digit;
        }
        if (first_chunk)
        {
            result = chunk;
            first_chunk = false;
        }
        else
        {
            mul_add_limb(result.storage_, chunk_base, chunk, used);
        }
        digits_left -= current_chunk_digits;
        current_chunk_digits = chunk_digits;
    }

    return negative ? -result : result;
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> from_string(const std::string & text, unsigned base)
{
    return detail::parse_string_range<Bits, Signed>(text.data(), text.data() + text.size(), base);
}

template <size_t Bits, typename Signed>
inline integer<Bits, Signed> from_string(const char * text, unsigned base)
{
    if (!text)
        GINT_THROW(std::invalid_argument("gint::from_string null string"));
    return detail::parse_string_range<Bits, Signed>(text, text + std::strlen(text), base);
}

template <typename Int>
inline Int from_string(const std::string & text, unsigned base)
{
    return from_string<Int::bits, typename Int::signed_tag>(text, base);
}

template <typename Int>
inline Int from_string(const char * text, unsigned base)
{
    return from_string<Int::bits, typename Int::signed_tag>(text, base);
}

template <size_t Bits, typename Signed>
inline std::ostream & operator<<(std::ostream & out, const integer<Bits, Signed> & value)
{
    const auto flags = out.flags();
    const auto field = flags & std::ios_base::basefield;
    const bool upper = (flags & std::ios_base::uppercase) != 0;
    const unsigned base = field == std::ios_base::hex ? 16u : field == std::ios_base::oct ? 8u : 10u;
    char buffer[Bits / 3 + 10];
    char * const end = buffer + sizeof(buffer);
    char * pos = detail::write_base(end, value, base, upper);
    if (base == 10)
    {
        if ((flags & std::ios_base::showpos) && *pos != '-')
            *--pos = '+';
    }
    else if ((flags & std::ios_base::showbase) && *pos != '0')
    {
        if (base == 16)
            *--pos = upper ? 'X' : 'x';
        *--pos = '0';
    }
    return detail::write_formatted_string(out, pos, end - pos);
} // LCOV_EXCL_LINE

} // namespace GINT_DETAIL_CONFIG_NAMESPACE
} // namespace gint
