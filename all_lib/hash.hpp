#pragma once

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

namespace all
{

namespace detail
{

[[nodiscard]] constexpr std::uint64_t avalanche64(std::uint64_t x) noexcept
{
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

[[nodiscard]] inline std::uint64_t wymix(std::uint64_t a, std::uint64_t b) noexcept
{
#if defined(__SIZEOF_INT128__)
    __uint128_t r = static_cast<__uint128_t>(a) * static_cast<__uint128_t>(b);
    return static_cast<std::uint64_t>(r) ^ static_cast<std::uint64_t>(r >> 64);
#else
    std::uint64_t ha = a >> 32;
    std::uint64_t la = static_cast<std::uint32_t>(a);
    std::uint64_t hb = b >> 32;
    std::uint64_t lb = static_cast<std::uint32_t>(b);
    std::uint64_t rh = ha * hb;
    std::uint64_t rm0 = ha * lb;
    std::uint64_t rm1 = hb * la;
    std::uint64_t rl = la * lb;
    std::uint64_t t = rl + (rm0 << 32);
    std::uint64_t c = t < rl ? 1ULL : 0ULL;
    std::uint64_t lo = t + (rm1 << 32);
    c += lo < t ? 1ULL : 0ULL;
    std::uint64_t hi = rh + (rm0 >> 32) + (rm1 >> 32) + c;
    return lo ^ hi;
#endif
}

[[nodiscard]] inline std::uint64_t read_u64(const unsigned char *p) noexcept
{
    std::uint64_t v = 0;
    std::memcpy(&v, p, 8);
    return v;
}

[[nodiscard]] inline std::uint64_t read_u32(const unsigned char *p) noexcept
{
    std::uint32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

[[nodiscard]] inline std::uint64_t hash_bytes(const void *data, std::size_t len) noexcept
{
    static constexpr std::uint64_t kS0 = 0xa0761d6478bd642fULL;
    static constexpr std::uint64_t kS1 = 0xe7037ed1a0b428dbULL;
    static constexpr std::uint64_t kS2 = 0x8ebc6af09c88c6e3ULL;
    static constexpr std::uint64_t kS3 = 0x589965cc75374cc3ULL;

    const auto *p = static_cast<const unsigned char *>(data);
    std::uint64_t seed = kS0 ^ wymix(kS0, kS1);
    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (len <= 16)
    {
        if (len >= 4)
        {
            a = (read_u32(p) << 32) | read_u32(p + ((len >> 3) << 2));
            b = (read_u32(p + len - 4) << 32) | read_u32(p + len - 4 - ((len >> 3) << 2));
        }
        else if (len > 0)
        {
            a = (static_cast<std::uint64_t>(p[0]) << 16) | (static_cast<std::uint64_t>(p[len >> 1]) << 8) |
                static_cast<std::uint64_t>(p[len - 1]);
            b = 0;
        }
        return wymix(kS1 ^ len, wymix(a ^ kS1, b ^ seed));
    }

    std::size_t i = len;
    if (i > 48)
    {
        std::uint64_t see1 = seed;
        std::uint64_t see2 = seed;
        do
        {
            seed = wymix(read_u64(p) ^ kS1, read_u64(p + 8) ^ seed);
            see1 = wymix(read_u64(p + 16) ^ kS2, read_u64(p + 24) ^ see1);
            see2 = wymix(read_u64(p + 32) ^ kS3, read_u64(p + 40) ^ see2);
            p += 48;
            i -= 48;
        } while (i > 48);
        seed ^= see1 ^ see2;
    }
    while (i > 16)
    {
        seed = wymix(read_u64(p) ^ kS1, read_u64(p + 8) ^ seed);
        i -= 16;
        p += 16;
    }
    a = read_u64(p + i - 16);
    b = read_u64(p + i - 8);
    return wymix(kS1 ^ len, wymix(a ^ kS1, b ^ seed));
}

template <typename Hash>
concept has_avalanching_tag = requires { typename Hash::is_avalanching; };

} // namespace detail

template <typename T, typename Enable = void> struct hash
{
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(const T &v) const noexcept(noexcept(std::hash<T>{}(v)))
    {
        return static_cast<std::size_t>(detail::avalanche64(static_cast<std::uint64_t>(std::hash<T>{}(v))));
    }
};

template <typename T> struct hash<T, std::enable_if_t<std::is_integral_v<T> || std::is_enum_v<T>>>
{
    using is_avalanching = void;

    [[nodiscard]] constexpr std::size_t operator()(T v) const noexcept
    {
        if constexpr (std::is_enum_v<T>)
        {
            using U = std::underlying_type_t<T>;
            return static_cast<std::size_t>(detail::avalanche64(
                static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<U>>(static_cast<U>(v)))));
        }
        else if constexpr (sizeof(T) <= sizeof(std::uint64_t))
        {
            return static_cast<std::size_t>(
                detail::avalanche64(static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<T>>(v))));
        }
        else
        {
            const auto lo = static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<T>>(v));
            const auto hi = static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<T>>(v) >> 64);
            return static_cast<std::size_t>(detail::avalanche64(lo ^ detail::avalanche64(hi)));
        }
    }
};

template <> struct hash<bool>
{
    using is_avalanching = void;

    [[nodiscard]] constexpr std::size_t operator()(bool v) const noexcept
    {
        return static_cast<std::size_t>(detail::avalanche64(v ? 1ULL : 0ULL));
    }
};

template <> struct hash<std::nullptr_t>
{
    using is_avalanching = void;

    [[nodiscard]] constexpr std::size_t operator()(std::nullptr_t) const noexcept
    {
        return 0x9e3779b97f4a7c15ULL;
    }
};

template <typename T> struct hash<T *>
{
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(T *p) const noexcept
    {
        const auto addr = reinterpret_cast<std::uintptr_t>(p);
        return static_cast<std::size_t>(detail::avalanche64(static_cast<std::uint64_t>(addr)));
    }
};

template <typename T> struct hash<T, std::enable_if_t<std::is_floating_point_v<T>>>
{
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(T v) const noexcept
    {
        if (v == static_cast<T>(0))
        {
            v = static_cast<T>(0);
        }
        if constexpr (sizeof(T) == sizeof(std::uint32_t))
        {
            return static_cast<std::size_t>(detail::avalanche64(std::bit_cast<std::uint32_t>(v)));
        }
        else if constexpr (sizeof(T) == sizeof(std::uint64_t))
        {
            return static_cast<std::size_t>(detail::avalanche64(std::bit_cast<std::uint64_t>(v)));
        }
        else
        {
            // Avoid reading uninitialized padding bytes in 80-bit extended-precision long double.
            return static_cast<std::size_t>(detail::avalanche64(static_cast<std::uint64_t>(std::hash<T>{}(v))));
        }
    }
};

template <typename CharT, typename Traits> struct hash<std::basic_string_view<CharT, Traits>>
{
    using is_avalanching = void;
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::basic_string_view<CharT, Traits> sv) const noexcept
    {
        return static_cast<std::size_t>(detail::hash_bytes(sv.data(), sv.size() * sizeof(CharT)));
    }
};

template <typename CharT, typename Traits, typename Allocator> struct hash<std::basic_string<CharT, Traits, Allocator>>
{
    using is_avalanching = void;
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(const std::basic_string<CharT, Traits, Allocator> &s) const noexcept
    {
        return static_cast<std::size_t>(detail::hash_bytes(s.data(), s.size() * sizeof(CharT)));
    }

    [[nodiscard]] std::size_t operator()(std::basic_string_view<CharT, Traits> sv) const noexcept
    {
        return static_cast<std::size_t>(detail::hash_bytes(sv.data(), sv.size() * sizeof(CharT)));
    }

    [[nodiscard]] std::size_t operator()(const CharT *s) const noexcept
    {
        const std::basic_string_view<CharT, Traits> sv(s);
        return static_cast<std::size_t>(detail::hash_bytes(sv.data(), sv.size() * sizeof(CharT)));
    }
};

template <typename T, typename Deleter> struct hash<std::unique_ptr<T, Deleter>>
{
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(const std::unique_ptr<T, Deleter> &p) const noexcept
    {
        return hash<typename std::unique_ptr<T, Deleter>::pointer>{}(p.get());
    }
};

template <typename T> struct hash<std::shared_ptr<T>>
{
    using is_avalanching = void;

    [[nodiscard]] std::size_t operator()(const std::shared_ptr<T> &p) const noexcept
    {
        return hash<typename std::shared_ptr<T>::element_type *>{}(p.get());
    }
};

} // namespace all
