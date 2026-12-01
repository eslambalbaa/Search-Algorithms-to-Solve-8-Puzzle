#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define ALL_VECTOR_NOINLINE __attribute__((noinline))
#define ALL_VECTOR_COLD __attribute__((cold))
#define ALL_VECTOR_ALWAYS_INLINE [[gnu::always_inline]] inline
#elif defined(_MSC_VER)
#define ALL_VECTOR_NOINLINE __declspec(noinline)
#define ALL_VECTOR_COLD
#define ALL_VECTOR_ALWAYS_INLINE __forceinline
#else
#define ALL_VECTOR_NOINLINE
#define ALL_VECTOR_COLD
#define ALL_VECTOR_ALWAYS_INLINE inline
#endif

namespace all
{

struct uninitialized_t
{
    explicit uninitialized_t() = default;
};

inline constexpr uninitialized_t uninitialized{};

// -----------------------------------------------------------------------------
// Trivial Relocation Trait
// -----------------------------------------------------------------------------
template <typename T>
concept has_trivially_relocatable_tag = requires { typename T::is_trivially_relocatable; } &&
                                        std::same_as<typename T::is_trivially_relocatable, std::true_type>;

template <typename T>
struct is_trivially_relocatable
    : std::bool_constant<std::is_trivially_copyable_v<T> || has_trivially_relocatable_tag<T>>
{
};

template <typename T>
inline constexpr bool is_trivially_relocatable_v = is_trivially_relocatable<std::remove_cv_t<T>>::value;

template <typename T, typename Deleter>
struct is_trivially_relocatable<std::unique_ptr<T, Deleter>>
    : std::bool_constant<std::is_empty_v<Deleter> || is_trivially_relocatable_v<Deleter>>
{
};

template <typename T, typename Deleter>
struct is_trivially_relocatable<std::unique_ptr<T[], Deleter>>
    : std::bool_constant<std::is_empty_v<Deleter> || is_trivially_relocatable_v<Deleter>>
{
};

template <typename T> struct is_trivially_relocatable<std::shared_ptr<T>> : std::true_type
{
};

template <typename T> struct is_trivially_relocatable<std::weak_ptr<T>> : std::true_type
{
};

template <typename A, typename B>
struct is_trivially_relocatable<std::pair<A, B>>
    : std::bool_constant<is_trivially_relocatable_v<A> && is_trivially_relocatable_v<B>>
{
};

template <typename... Args>
struct is_trivially_relocatable<std::tuple<Args...>> : std::bool_constant<(is_trivially_relocatable_v<Args> && ...)>
{
};

template <typename T>
struct is_trivially_relocatable<std::optional<T>> : std::bool_constant<is_trivially_relocatable_v<T>>
{
};

template <typename... Args>
struct is_trivially_relocatable<std::variant<Args...>> : std::bool_constant<(is_trivially_relocatable_v<Args> && ...)>
{
};

template <typename T, std::size_t N>
struct is_trivially_relocatable<std::array<T, N>> : std::bool_constant<is_trivially_relocatable_v<T>>
{
};

template <typename T, typename Alloc>
struct is_trivially_relocatable<std::vector<T, Alloc>> : std::bool_constant<std::is_same_v<Alloc, std::allocator<T>>>
{
};

template <typename T, typename Allocator> class vector;

template <typename T, typename Alloc>
struct is_trivially_relocatable<all::vector<T, Alloc>>
    : std::bool_constant<std::is_empty_v<Alloc> || is_trivially_relocatable_v<Alloc>>
{
};

namespace detail
{

template <typename T> consteval bool is_zero_default_init_impl() noexcept
{
    if constexpr (!std::is_trivially_default_constructible_v<T> || !std::is_trivially_copyable_v<T> ||
                  std::is_member_pointer_v<T> || std::is_empty_v<T>)
    {
        return false;
    }
    else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T> ||
                       (std::is_pointer_v<T> && !std::is_member_pointer_v<T>) || std::is_null_pointer_v<T>)
    {
        return true;
    }
    else if constexpr (std::has_unique_object_representations_v<T>)
    {
        const auto bytes = std::bit_cast<std::array<unsigned char, sizeof(T)>>(T{});
        for (unsigned char b : bytes)
        {
            if (b != 0)
            {
                return false;
            }
        }
        return true;
    }
    else
    {
        return false;
    }
}

template <typename T> inline constexpr bool is_zero_default_init_v = is_zero_default_init_impl<T>();

template <typename T> inline bool is_all_zero_bytes(const T &val) noexcept
{
    if constexpr (sizeof(T) == 1)
    {
        std::uint8_t bits = 0;
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memcpy(&bits, std::addressof(val), 1);
#else
        std::memcpy(&bits, std::addressof(val), 1);
#endif
        return bits == 0;
    }
    else if constexpr (sizeof(T) == 2)
    {
        std::uint16_t bits = 0;
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memcpy(&bits, std::addressof(val), 2);
#else
        std::memcpy(&bits, std::addressof(val), 2);
#endif
        return bits == 0;
    }
    else if constexpr (sizeof(T) == 4)
    {
        std::uint32_t bits = 0;
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memcpy(&bits, std::addressof(val), 4);
#else
        std::memcpy(&bits, std::addressof(val), 4);
#endif
        return bits == 0;
    }
    else if constexpr (sizeof(T) == 8)
    {
        std::uint64_t bits = 0;
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memcpy(&bits, std::addressof(val), 8);
#else
        std::memcpy(&bits, std::addressof(val), 8);
#endif
        return bits == 0;
    }
    else
    {
        const unsigned char *p = reinterpret_cast<const unsigned char *>(std::addressof(val));
        for (std::size_t i = 0; i < sizeof(T); ++i)
        {
            if (p[i] != 0)
            {
                return false;
            }
        }
        return true;
    }
}

inline void fast_memcpy(void *dst, const void *src, std::size_t bytes) noexcept
{
    if (bytes > 0)
    {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memcpy(dst, src, bytes);
#else
        std::memcpy(dst, src, bytes);
#endif
    }
}

inline void fast_memmove(void *dst, const void *src, std::size_t bytes) noexcept
{
    if (bytes > 0)
    {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memmove(dst, src, bytes);
#else
        std::memmove(dst, src, bytes);
#endif
    }
}

inline void fast_memset(void *dst, int byte_val, std::size_t bytes) noexcept
{
    if (bytes > 0)
    {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_memset(dst, byte_val, bytes);
#else
        std::memset(dst, byte_val, bytes);
#endif
    }
}

inline int fast_memcmp(const void *lhs, const void *rhs, std::size_t bytes) noexcept
{
    if (bytes == 0)
    {
        return 0;
    }
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_memcmp(lhs, rhs, bytes);
#else
    return std::memcmp(lhs, rhs, bytes);
#endif
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
template <typename T> constexpr void destroy_range(T *first, T *last) noexcept
{
    if constexpr (!std::is_trivially_destructible_v<T>)
    {
        for (; first != last; ++first)
        {
            std::destroy_at(first);
        }
    }
    (void)first;
    (void)last;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

struct synth_three_way_t
{
    template <typename T, typename U>
    constexpr auto operator()(const T &lhs, const U &rhs) const
        requires(std::three_way_comparable_with<T, U> || requires {
            { lhs < rhs } -> std::convertible_to<bool>;
            { rhs < lhs } -> std::convertible_to<bool>;
        })
    {
        if constexpr (std::three_way_comparable_with<T, U>)
        {
            return lhs <=> rhs;
        }
        else
        {
            if (lhs < rhs)
            {
                return std::weak_ordering::less;
            }
            if (rhs < lhs)
            {
                return std::weak_ordering::greater;
            }
            return std::weak_ordering::equivalent;
        }
    }
};

inline constexpr synth_three_way_t synth_three_way{};

template <typename Iter> using iter_cat_t = typename std::iterator_traits<Iter>::iterator_category;

template <typename Iter>
inline constexpr bool is_forward_iter_v = std::derived_from<iter_cat_t<Iter>, std::forward_iterator_tag>;

template <typename Iter, typename T>
inline constexpr bool is_memcpy_compatible_iter_v =
    std::contiguous_iterator<Iter> && std::is_trivially_copyable_v<T> &&
    std::is_same_v<std::remove_cv_t<typename std::iterator_traits<Iter>::value_type>, std::remove_cv_t<T>>;

} // namespace detail

template <typename T, typename Allocator = std::allocator<T>> class vector
{
  private:
    using AllocTraits = std::allocator_traits<Allocator>;

    static constexpr bool use_c_heap = std::is_same_v<Allocator, std::allocator<T>> &&
                                       std::is_trivially_copyable_v<T> && alignof(T) <= alignof(std::max_align_t);

    static constexpr bool pass_by_value_on_realloc = std::is_trivially_copyable_v<T> && sizeof(T) <= 16;

    [[no_unique_address]] Allocator alloc_{};
    T *data_ = nullptr;
    T *end_ = nullptr;
    T *capacity_ = nullptr;

    struct AllocationGuard
    {
        vector *owner;
        T *ptr;
        std::size_t cap;
        std::size_t constructed = 0;
        bool active = true;

        constexpr ~AllocationGuard()
        {
            if (active && ptr != nullptr)
            {
                detail::destroy_range(ptr, ptr + constructed);
                owner->deallocate_buffer(ptr, cap);
            }
        }
    };

    static constexpr std::size_t min_initial_capacity() noexcept
    {
        if constexpr (sizeof(T) <= 8)
        {
            return 64;
        }
        else if constexpr (sizeof(T) <= 64)
        {
            return 16;
        }
        else
        {
            return 4;
        }
    }

    template <typename Arg> ALL_VECTOR_ALWAYS_INLINE static constexpr void assign_or_construct(T *dst, Arg &&arg)
    {
        if constexpr (std::is_trivially_assignable_v<T &, Arg &&>)
        {
            if (!std::is_constant_evaluated())
            {
                *dst = std::forward<Arg>(arg);
                return;
            }
        }
        std::construct_at(dst, std::forward<Arg>(arg));
    }

    [[nodiscard]] constexpr T *allocate_buffer(std::size_t n)
    {
        if (n == 0)
        {
            return nullptr;
        }
        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated())
            {
                if (n > max_size())
                {
                    throw std::length_error("all::vector allocation exceeds max_size");
                }
                void *raw = std::malloc(n * sizeof(T));
                if (raw == nullptr) [[unlikely]]
                {
                    throw std::bad_alloc();
                }
                return static_cast<T *>(raw);
            }
        }
        return AllocTraits::allocate(alloc_, n);
    }

    [[nodiscard]] T *allocate_zeroed_buffer(std::size_t n)
    {
        if (n == 0)
        {
            return nullptr;
        }
        if (n > max_size())
        {
            throw std::length_error("all::vector allocation exceeds max_size");
        }
        void *raw = std::calloc(n, sizeof(T));
        if (raw == nullptr) [[unlikely]]
        {
            throw std::bad_alloc();
        }
        return static_cast<T *>(raw);
    }

    constexpr void deallocate_buffer(T *ptr, std::size_t n) noexcept
    {
        if (ptr == nullptr)
        {
            return;
        }
        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated())
            {
                std::free(ptr);
                return;
            }
        }
        AllocTraits::deallocate(alloc_, ptr, n);
    }

    [[nodiscard]] constexpr std::size_t calculate_growth(std::size_t min_required) const
    {
        const std::size_t max_cap = max_size();
        if (min_required > max_cap) [[unlikely]]
        {
            throw std::length_error("all::vector capacity exceeds max_size");
        }
        const std::size_t old_cap = capacity();
        if (old_cap >= max_cap / 2)
        {
            return max_cap;
        }
        const std::size_t doubled = old_cap == 0 ? min_initial_capacity() : old_cap * 2;
        const std::size_t clamped = doubled > max_cap ? max_cap : doubled;
        return clamped < min_required ? min_required : clamped;
    }

    constexpr void relocate_range(T *dst, T *src, std::size_t count)
    {
        if (count == 0)
        {
            return;
        }
        if constexpr (is_trivially_relocatable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::fast_memcpy(dst, src, count * sizeof(T));
                return;
            }
        }
        if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                std::construct_at(dst + i, std::move(src[i]));
            }
        }
        else
        {
            std::size_t i = 0;
            try
            {
                for (; i < count; ++i)
                {
                    std::construct_at(dst + i, src[i]);
                }
            }
            catch (...)
            {
                detail::destroy_range(dst, dst + i);
                throw;
            }
        }
        detail::destroy_range(src, src + count);
    }

    static constexpr void fill_uninitialized_value(T *dst, std::size_t count, const T &value)
    {
        if (count == 0)
        {
            return;
        }
        if constexpr (std::is_trivially_copyable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                if constexpr (sizeof(T) == 1)
                {
                    unsigned char byte_val = 0;
#if defined(__GNUC__) || defined(__clang__)
                    __builtin_memcpy(&byte_val, std::addressof(value), 1);
#else
                    std::memcpy(&byte_val, std::addressof(value), 1);
#endif
                    detail::fast_memset(dst, byte_val, count);
                    return;
                }
                else if (detail::is_all_zero_bytes(value))
                {
                    detail::fast_memset(dst, 0, count * sizeof(T));
                    return;
                }
            }
        }
        std::size_t i = 0;
        try
        {
            for (; i < count; ++i)
            {
                std::construct_at(dst + i, value);
            }
        }
        catch (...)
        {
            detail::destroy_range(dst, dst + i);
            throw;
        }
    }

    constexpr void fill_uninitialized_default(T *dst, std::size_t count)
    {
        if (count == 0)
        {
            return;
        }
        if constexpr (detail::is_zero_default_init_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::fast_memset(dst, 0, count * sizeof(T));
                return;
            }
        }
        std::size_t i = 0;
        try
        {
            for (; i < count; ++i)
            {
                std::construct_at(dst + i);
            }
        }
        catch (...)
        {
            detail::destroy_range(dst, dst + i);
            throw;
        }
    }

    constexpr void reallocate_to(std::size_t new_cap)
    {
        const std::size_t current_size = size();
        const std::size_t old_cap = capacity();

        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated() && data_ != nullptr)
            {
                if (new_cap > max_size()) [[unlikely]]
                {
                    throw std::length_error("all::vector capacity exceeds max_size");
                }
                void *raw = std::realloc(data_, new_cap * sizeof(T));
                if (raw == nullptr) [[unlikely]]
                {
                    throw std::bad_alloc();
                }
                data_ = static_cast<T *>(raw);
                end_ = data_ + current_size;
                capacity_ = data_ + new_cap;
                return;
            }
        }

        T *new_data = allocate_buffer(new_cap);
        if (current_size > 0)
        {
            try
            {
                relocate_range(new_data, data_, current_size);
            }
            catch (...)
            {
                deallocate_buffer(new_data, new_cap);
                throw;
            }
        }
        deallocate_buffer(data_, old_cap);
        data_ = new_data;
        end_ = new_data + current_size;
        capacity_ = new_data + new_cap;
    }

    ALL_VECTOR_NOINLINE ALL_VECTOR_COLD constexpr T &reallocate_and_push_by_value(T value)
    {
        const std::size_t current_size = size();
        const std::size_t old_cap = capacity();
        const std::size_t new_cap = calculate_growth(current_size + 1);

        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated() && data_ != nullptr)
            {
                void *raw = std::realloc(data_, new_cap * sizeof(T));
                if (raw == nullptr) [[unlikely]]
                {
                    throw std::bad_alloc();
                }
                T *new_data = static_cast<T *>(raw);
                new_data[current_size] = value;
                data_ = new_data;
                end_ = new_data + current_size + 1;
                capacity_ = new_data + new_cap;
                return new_data[current_size];
            }
        }

        T *new_data = allocate_buffer(new_cap);
        if (current_size > 0)
        {
            relocate_range(new_data, data_, current_size);
        }
        std::construct_at(new_data + current_size, value);
        deallocate_buffer(data_, old_cap);

        data_ = new_data;
        end_ = new_data + current_size + 1;
        capacity_ = new_data + new_cap;
        return new_data[current_size];
    }

    template <typename... Args>
    ALL_VECTOR_NOINLINE ALL_VECTOR_COLD constexpr T &reallocate_and_emplace_back(Args &&...args)
    {
        const std::size_t current_size = size();
        const std::size_t old_cap = capacity();
        const std::size_t new_cap = calculate_growth(current_size + 1);

        T *new_data = allocate_buffer(new_cap);
        AllocationGuard guard{this, new_data, new_cap, 0, true};

        std::construct_at(new_data + current_size, std::forward<Args>(args)...);

        if (current_size > 0)
        {
            try
            {
                relocate_range(new_data, data_, current_size);
            }
            catch (...)
            {
                std::destroy_at(new_data + current_size);
                throw;
            }
        }

        guard.active = false;
        deallocate_buffer(data_, old_cap);

        data_ = new_data;
        end_ = new_data + current_size + 1;
        capacity_ = new_data + new_cap;
        return new_data[current_size];
    }

    template <typename Iter> constexpr void init_from_range(Iter first, Iter last)
    {
        if constexpr (detail::is_forward_iter_v<Iter>)
        {
            const auto dist = std::distance(first, last);
            if (dist <= 0)
            {
                return;
            }
            const std::size_t n = static_cast<std::size_t>(dist);
            T *buf = allocate_buffer(n);
            if constexpr (detail::is_memcpy_compatible_iter_v<Iter, T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memcpy(buf, std::to_address(first), n * sizeof(T));
                    data_ = buf;
                    end_ = buf + n;
                    capacity_ = buf + n;
                    return;
                }
            }
            AllocationGuard guard{this, buf, n, 0, true};
            for (; first != last; ++first, ++guard.constructed)
            {
                std::construct_at(buf + guard.constructed, *first);
            }
            guard.active = false;
            data_ = buf;
            end_ = buf + n;
            capacity_ = buf + n;
        }
        else
        {
            try
            {
                for (; first != last; ++first)
                {
                    emplace_back(*first);
                }
            }
            catch (...)
            {
                clear();
                deallocate_buffer(data_, capacity());
                data_ = nullptr;
                end_ = nullptr;
                capacity_ = nullptr;
                throw;
            }
        }
    }

    constexpr void copy_assign_elements(const T *src, std::size_t count)
    {
        const std::size_t cur_size = size();
        if (count > capacity())
        {
            vector tmp(src, src + count, alloc_);
            swap_data(tmp);
            return;
        }
        if constexpr (std::is_trivially_copyable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::fast_memcpy(data_, src, count * sizeof(T));
                end_ = data_ + count;
                return;
            }
        }
        if (count <= cur_size)
        {
            std::copy_n(src, count, data_);
            detail::destroy_range(data_ + count, end_);
        }
        else
        {
            std::copy_n(src, cur_size, data_);
            std::size_t i = cur_size;
            try
            {
                for (; i < count; ++i)
                {
                    std::construct_at(data_ + i, src[i]);
                }
            }
            catch (...)
            {
                detail::destroy_range(data_ + cur_size, data_ + i);
                end_ = data_ + cur_size;
                throw;
            }
        }
        end_ = data_ + count;
    }

    constexpr void swap_data(vector &other) noexcept
    {
        std::swap(data_, other.data_);
        std::swap(end_, other.end_);
        std::swap(capacity_, other.capacity_);
    }

  public:
    using value_type = T;
    using allocator_type = Allocator;
    using size_type = typename AllocTraits::size_type;
    using difference_type = typename AllocTraits::difference_type;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = typename AllocTraits::pointer;
    using const_pointer = typename AllocTraits::const_pointer;
    using iterator = T *;
    using const_iterator = const T *;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    // -------------------------------------------------------------------------
    // Constructors & Destructor
    // -------------------------------------------------------------------------
    constexpr vector() noexcept(noexcept(Allocator())) = default;

    constexpr explicit vector(const Allocator &alloc) noexcept : alloc_(alloc)
    {
    }

    constexpr explicit vector(size_type count, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        if (count > 0)
        {
            if constexpr (use_c_heap && detail::is_zero_default_init_v<T>)
            {
                if (!std::is_constant_evaluated())
                {
                    data_ = allocate_zeroed_buffer(count);
                    end_ = data_ + count;
                    capacity_ = data_ + count;
                    return;
                }
            }
            T *buf = allocate_buffer(count);
            AllocationGuard guard{this, buf, count, 0, true};
            fill_uninitialized_default(buf, count);
            guard.active = false;
            data_ = buf;
            end_ = buf + count;
            capacity_ = buf + count;
        }
    }

    constexpr vector(size_type count, const T &value, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        if (count > 0)
        {
            if constexpr (use_c_heap && std::is_trivially_copyable_v<T>)
            {
                if (!std::is_constant_evaluated() && detail::is_all_zero_bytes(value))
                {
                    data_ = allocate_zeroed_buffer(count);
                    end_ = data_ + count;
                    capacity_ = data_ + count;
                    return;
                }
            }
            T *buf = allocate_buffer(count);
            AllocationGuard guard{this, buf, count, 0, true};
            fill_uninitialized_value(buf, count, value);
            guard.active = false;
            data_ = buf;
            end_ = buf + count;
            capacity_ = buf + count;
        }
    }

    // High-performance constructor: skips zero/default initialization
    constexpr vector(size_type count, uninitialized_t, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        static_assert(std::is_trivially_default_constructible_v<T>,
                      "all::uninitialized_t requires trivially default constructible types.");
        if (count > 0)
        {
            data_ = allocate_buffer(count);
            end_ = data_ + count;
            capacity_ = data_ + count;
        }
    }

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr vector(InputIt first, InputIt last, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        init_from_range(first, last);
    }

    constexpr vector(const vector &other) : alloc_(AllocTraits::select_on_container_copy_construction(other.alloc_))
    {
        const size_type n = other.size();
        if (n > 0)
        {
            T *buf = allocate_buffer(n);
            if constexpr (std::is_trivially_copyable_v<T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memcpy(buf, other.data_, n * sizeof(T));
                    data_ = buf;
                    end_ = buf + n;
                    capacity_ = buf + n;
                    return;
                }
            }
            AllocationGuard guard{this, buf, n, 0, true};
            for (; guard.constructed < n; ++guard.constructed)
            {
                std::construct_at(buf + guard.constructed, other.data_[guard.constructed]);
            }
            guard.active = false;
            data_ = buf;
            end_ = buf + n;
            capacity_ = buf + n;
        }
    }

    constexpr vector(const vector &other, const Allocator &alloc) : alloc_(alloc)
    {
        const size_type n = other.size();
        if (n > 0)
        {
            T *buf = allocate_buffer(n);
            if constexpr (std::is_trivially_copyable_v<T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memcpy(buf, other.data_, n * sizeof(T));
                    data_ = buf;
                    end_ = buf + n;
                    capacity_ = buf + n;
                    return;
                }
            }
            AllocationGuard guard{this, buf, n, 0, true};
            for (; guard.constructed < n; ++guard.constructed)
            {
                std::construct_at(buf + guard.constructed, other.data_[guard.constructed]);
            }
            guard.active = false;
            data_ = buf;
            end_ = buf + n;
            capacity_ = buf + n;
        }
    }

    constexpr vector(vector &&other) noexcept
        : alloc_(std::move(other.alloc_)), data_(std::exchange(other.data_, nullptr)),
          end_(std::exchange(other.end_, nullptr)), capacity_(std::exchange(other.capacity_, nullptr))
    {
    }

    constexpr vector(vector &&other, const Allocator &alloc) : alloc_(alloc)
    {
        if constexpr (AllocTraits::is_always_equal::value)
        {
            data_ = std::exchange(other.data_, nullptr);
            end_ = std::exchange(other.end_, nullptr);
            capacity_ = std::exchange(other.capacity_, nullptr);
        }
        else
        {
            if (alloc_ == other.alloc_)
            {
                data_ = std::exchange(other.data_, nullptr);
                end_ = std::exchange(other.end_, nullptr);
                capacity_ = std::exchange(other.capacity_, nullptr);
            }
            else
            {
                const size_type n = other.size();
                if (n > 0)
                {
                    T *buf = allocate_buffer(n);
                    AllocationGuard guard{this, buf, n, 0, true};
                    for (; guard.constructed < n; ++guard.constructed)
                    {
                        std::construct_at(buf + guard.constructed, std::move(other.data_[guard.constructed]));
                    }
                    guard.active = false;
                    data_ = buf;
                    end_ = buf + n;
                    capacity_ = buf + n;
                }
            }
        }
    }

    constexpr vector(std::initializer_list<T> init, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        init_from_range(init.begin(), init.end());
    }

    constexpr ~vector()
    {
        if (data_ != nullptr)
        {
            detail::destroy_range(data_, end_);
            deallocate_buffer(data_, capacity());
        }
    }

    // -------------------------------------------------------------------------
    // Assignment
    // -------------------------------------------------------------------------
    constexpr vector &operator=(const vector &other)
    {
        if (this == &other) [[unlikely]]
        {
            return *this;
        }
        if constexpr (AllocTraits::propagate_on_container_copy_assignment::value)
        {
            if constexpr (!AllocTraits::is_always_equal::value)
            {
                if (alloc_ != other.alloc_)
                {
                    clear();
                    deallocate_buffer(data_, capacity());
                    data_ = nullptr;
                    end_ = nullptr;
                    capacity_ = nullptr;
                }
            }
            alloc_ = other.alloc_;
        }
        copy_assign_elements(other.data_, other.size());
        return *this;
    }

    constexpr vector &operator=(vector &&other) noexcept(AllocTraits::propagate_on_container_move_assignment::value ||
                                                         AllocTraits::is_always_equal::value)
    {
        if (this == &other) [[unlikely]]
        {
            return *this;
        }
        if constexpr (AllocTraits::propagate_on_container_move_assignment::value || AllocTraits::is_always_equal::value)
        {
            clear();
            deallocate_buffer(data_, capacity());
            if constexpr (AllocTraits::propagate_on_container_move_assignment::value)
            {
                alloc_ = std::move(other.alloc_);
            }
            data_ = std::exchange(other.data_, nullptr);
            end_ = std::exchange(other.end_, nullptr);
            capacity_ = std::exchange(other.capacity_, nullptr);
        }
        else
        {
            if (alloc_ == other.alloc_)
            {
                clear();
                deallocate_buffer(data_, capacity());
                data_ = std::exchange(other.data_, nullptr);
                end_ = std::exchange(other.end_, nullptr);
                capacity_ = std::exchange(other.capacity_, nullptr);
            }
            else
            {
                assign(std::make_move_iterator(other.begin()), std::make_move_iterator(other.end()));
            }
        }
        return *this;
    }

    constexpr vector &operator=(std::initializer_list<T> ilist)
    {
        assign(ilist.begin(), ilist.end());
        return *this;
    }

    constexpr void assign(size_type count, const T &value)
    {
        if (count > capacity())
        {
            vector tmp(count, value, alloc_);
            swap_data(tmp);
            return;
        }
        T value_copy(value);
        if constexpr (std::is_trivially_copyable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                fill_uninitialized_value(data_, count, value_copy);
                end_ = data_ + count;
                return;
            }
        }
        const size_type cur_size = size();
        if (count <= cur_size)
        {
            std::fill_n(data_, count, value_copy);
            detail::destroy_range(data_ + count, end_);
        }
        else
        {
            std::fill_n(data_, cur_size, value_copy);
            fill_uninitialized_value(data_ + cur_size, count - cur_size, value_copy);
        }
        end_ = data_ + count;
    }

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr void assign(InputIt first, InputIt last)
    {
        if constexpr (detail::is_forward_iter_v<InputIt>)
        {
            const auto dist = std::distance(first, last);
            const size_type count = dist > 0 ? static_cast<size_type>(dist) : 0;
            if (count > capacity())
            {
                vector tmp(first, last, alloc_);
                swap_data(tmp);
                return;
            }
            if constexpr (detail::is_memcpy_compatible_iter_v<InputIt, T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memcpy(data_, std::to_address(first), count * sizeof(T));
                    end_ = data_ + count;
                    return;
                }
            }
            const size_type cur_size = size();
            if (count <= cur_size)
            {
                T *out = std::copy(first, last, data_);
                detail::destroy_range(out, end_);
                end_ = out;
            }
            else
            {
                InputIt mid = first;
                std::advance(mid, static_cast<difference_type>(cur_size));
                std::copy(first, mid, data_);
                size_type i = cur_size;
                try
                {
                    for (; mid != last; ++mid, ++i)
                    {
                        std::construct_at(data_ + i, *mid);
                    }
                }
                catch (...)
                {
                    detail::destroy_range(data_ + cur_size, data_ + i);
                    end_ = data_ + cur_size;
                    throw;
                }
                end_ = data_ + i;
            }
        }
        else
        {
            T *cur = data_;
            for (; first != last && cur != end_; ++first, ++cur)
            {
                *cur = *first;
            }
            if (first == last)
            {
                detail::destroy_range(cur, end_);
                end_ = cur;
            }
            else
            {
                for (; first != last; ++first)
                {
                    emplace_back(*first);
                }
            }
        }
    }

    constexpr void assign(std::initializer_list<T> ilist)
    {
        assign(ilist.begin(), ilist.end());
    }

    [[nodiscard]] constexpr allocator_type get_allocator() const noexcept
    {
        return alloc_;
    }

    // -------------------------------------------------------------------------
    // Element Access
    // -------------------------------------------------------------------------
    [[nodiscard]] constexpr reference at(size_type pos)
    {
        if (pos >= size()) [[unlikely]]
        {
            throw std::out_of_range("all::vector::at index out of range");
        }
        return data_[pos];
    }

    [[nodiscard]] constexpr const_reference at(size_type pos) const
    {
        if (pos >= size()) [[unlikely]]
        {
            throw std::out_of_range("all::vector::at index out of range");
        }
        return data_[pos];
    }

    [[nodiscard]] constexpr reference operator[](size_type pos) noexcept
    {
        return data_[pos];
    }

    [[nodiscard]] constexpr const_reference operator[](size_type pos) const noexcept
    {
        return data_[pos];
    }

    [[nodiscard]] constexpr reference front() noexcept
    {
        return *data_;
    }

    [[nodiscard]] constexpr const_reference front() const noexcept
    {
        return *data_;
    }

    [[nodiscard]] constexpr reference back() noexcept
    {
        return *(end_ - 1);
    }

    [[nodiscard]] constexpr const_reference back() const noexcept
    {
        return *(end_ - 1);
    }

    [[nodiscard]] constexpr pointer data() noexcept
    {
        return data_;
    }

    [[nodiscard]] constexpr const_pointer data() const noexcept
    {
        return data_;
    }

    // -------------------------------------------------------------------------
    // Iterators
    // -------------------------------------------------------------------------
    [[nodiscard]] constexpr iterator begin() noexcept
    {
        return data_;
    }

    [[nodiscard]] constexpr const_iterator begin() const noexcept
    {
        return data_;
    }

    [[nodiscard]] constexpr const_iterator cbegin() const noexcept
    {
        return data_;
    }

    [[nodiscard]] constexpr iterator end() noexcept
    {
        return end_;
    }

    [[nodiscard]] constexpr const_iterator end() const noexcept
    {
        return end_;
    }

    [[nodiscard]] constexpr const_iterator cend() const noexcept
    {
        return end_;
    }

    [[nodiscard]] constexpr reverse_iterator rbegin() noexcept
    {
        return reverse_iterator(end_);
    }

    [[nodiscard]] constexpr const_reverse_iterator rbegin() const noexcept
    {
        return const_reverse_iterator(end_);
    }

    [[nodiscard]] constexpr const_reverse_iterator crbegin() const noexcept
    {
        return const_reverse_iterator(end_);
    }

    [[nodiscard]] constexpr reverse_iterator rend() noexcept
    {
        return reverse_iterator(data_);
    }

    [[nodiscard]] constexpr const_reverse_iterator rend() const noexcept
    {
        return const_reverse_iterator(data_);
    }

    [[nodiscard]] constexpr const_reverse_iterator crend() const noexcept
    {
        return const_reverse_iterator(data_);
    }

    // -------------------------------------------------------------------------
    // Capacity
    // -------------------------------------------------------------------------
    [[nodiscard]] constexpr bool empty() const noexcept
    {
        return data_ == end_;
    }

    [[nodiscard]] constexpr size_type size() const noexcept
    {
        return static_cast<size_type>(end_ - data_);
    }

    [[nodiscard]] constexpr size_type max_size() const noexcept
    {
        const size_type diff_max = static_cast<size_type>(std::numeric_limits<difference_type>::max()) / sizeof(T);
        const size_type alloc_max = AllocTraits::max_size(alloc_);
        return diff_max < alloc_max ? diff_max : alloc_max;
    }

    constexpr void reserve(size_type new_cap)
    {
        if (new_cap > max_size()) [[unlikely]]
        {
            throw std::length_error("all::vector::reserve exceeds max_size");
        }
        if (new_cap > capacity())
        {
            reallocate_to(new_cap);
        }
    }

    [[nodiscard]] constexpr size_type capacity() const noexcept
    {
        return static_cast<size_type>(capacity_ - data_);
    }

    constexpr void shrink_to_fit()
    {
        const size_type cur_size = size();
        if (cur_size == capacity())
        {
            return;
        }
        if (cur_size == 0)
        {
            deallocate_buffer(data_, capacity());
            data_ = nullptr;
            end_ = nullptr;
            capacity_ = nullptr;
            return;
        }
        reallocate_to(cur_size);
    }

    // -------------------------------------------------------------------------
    // Modifiers
    // -------------------------------------------------------------------------
    constexpr void clear() noexcept
    {
        detail::destroy_range(data_, end_);
        end_ = data_;
    }

    ALL_VECTOR_ALWAYS_INLINE constexpr void push_back(const T &value)
    {
        if (end_ != capacity_) [[likely]]
        {
            assign_or_construct(end_, value);
            ++end_;
        }
        else if constexpr (pass_by_value_on_realloc)
        {
            reallocate_and_push_by_value(value);
        }
        else
        {
            reallocate_and_emplace_back(value);
        }
    }

    ALL_VECTOR_ALWAYS_INLINE constexpr void push_back(T &&value)
    {
        if (end_ != capacity_) [[likely]]
        {
            assign_or_construct(end_, std::move(value));
            ++end_;
        }
        else if constexpr (pass_by_value_on_realloc)
        {
            reallocate_and_push_by_value(value);
        }
        else
        {
            reallocate_and_emplace_back(std::move(value));
        }
    }

    template <typename... Args> ALL_VECTOR_ALWAYS_INLINE constexpr reference emplace_back(Args &&...args)
    {
        if (end_ != capacity_) [[likely]]
        {
            if constexpr (sizeof...(Args) == 1)
            {
                assign_or_construct(end_, std::forward<Args>(args)...);
            }
            else
            {
                std::construct_at(end_, std::forward<Args>(args)...);
            }
            return *end_++;
        }
        else if constexpr (pass_by_value_on_realloc && std::is_constructible_v<T, Args &&...>)
        {
            return reallocate_and_push_by_value(T(std::forward<Args>(args)...));
        }
        else
        {
            return reallocate_and_emplace_back(std::forward<Args>(args)...);
        }
    }

    constexpr void pop_back() noexcept
    {
        --end_;
        if constexpr (!std::is_trivially_destructible_v<T>)
        {
            std::destroy_at(end_);
        }
    }

    template <typename... Args> constexpr iterator emplace(const_iterator pos, Args &&...args)
    {
        const size_type index = static_cast<size_type>(pos - data_);
        if (end_ == capacity_) [[unlikely]]
        {
            const size_type cur_size = size();
            const size_type old_cap = capacity();
            const size_type new_cap = calculate_growth(cur_size + 1);
            T *new_data = allocate_buffer(new_cap);
            AllocationGuard guard{this, new_data, new_cap, 0, true};

            std::construct_at(new_data + index, std::forward<Args>(args)...);
            try
            {
                relocate_range(new_data, data_, index);
            }
            catch (...)
            {
                std::destroy_at(new_data + index);
                throw;
            }
            try
            {
                relocate_range(new_data + index + 1, data_ + index, cur_size - index);
            }
            catch (...)
            {
                detail::destroy_range(new_data, new_data + index + 1);
                throw;
            }
            guard.active = false;
            deallocate_buffer(data_, old_cap);
            data_ = new_data;
            end_ = new_data + cur_size + 1;
            capacity_ = new_data + new_cap;
            return data_ + index;
        }

        if (index == size())
        {
            emplace_back(std::forward<Args>(args)...);
            return data_ + index;
        }

        T *target = data_ + index;
        if constexpr (is_trivially_relocatable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                alignas(T) std::byte raw[sizeof(T)];
                T *tmp = reinterpret_cast<T *>(raw);
                std::construct_at(tmp, std::forward<Args>(args)...);
                detail::fast_memmove(target + 1, target, static_cast<size_type>(end_ - target) * sizeof(T));
                detail::fast_memcpy(target, tmp, sizeof(T));
                ++end_;
                return target;
            }
        }
        T temp(std::forward<Args>(args)...);
        std::construct_at(end_, std::move(*(end_ - 1)));
        ++end_;
        std::move_backward(target, end_ - 2, end_ - 1);
        *target = std::move(temp);
        return target;
    }

    constexpr iterator insert(const_iterator pos, const T &value)
    {
        return emplace(pos, value);
    }

    constexpr iterator insert(const_iterator pos, T &&value)
    {
        return emplace(pos, std::move(value));
    }

    constexpr iterator insert(const_iterator pos, size_type count, const T &value)
    {
        const size_type index = static_cast<size_type>(pos - data_);
        if (count == 0)
        {
            return data_ + index;
        }

        const size_type cur_size = size();
        if (cur_size + count > capacity())
        {
            const size_type old_cap = capacity();
            const size_type new_cap = calculate_growth(cur_size + count);
            T *new_data = allocate_buffer(new_cap);
            AllocationGuard guard{this, new_data, new_cap, 0, true};

            fill_uninitialized_value(new_data + index, count, value);
            try
            {
                relocate_range(new_data, data_, index);
            }
            catch (...)
            {
                detail::destroy_range(new_data + index, new_data + index + count);
                throw;
            }
            try
            {
                relocate_range(new_data + index + count, data_ + index, cur_size - index);
            }
            catch (...)
            {
                detail::destroy_range(new_data, new_data + index + count);
                throw;
            }
            guard.active = false;
            deallocate_buffer(data_, old_cap);
            data_ = new_data;
            end_ = new_data + cur_size + count;
            capacity_ = new_data + new_cap;
            return data_ + index;
        }

        T value_copy(value);
        T *target = data_ + index;
        const size_type tail = cur_size - index;

        if constexpr (is_trivially_relocatable_v<T> && std::is_trivially_copyable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::fast_memmove(target + count, target, tail * sizeof(T));
                fill_uninitialized_value(target, count, value_copy);
                end_ += count;
                return target;
            }
        }

        if (tail > count)
        {
            T *old_end = end_;
            for (size_type i = 0; i < count; ++i)
            {
                std::construct_at(end_, std::move(*(old_end - count + i)));
                ++end_;
            }
            std::move_backward(target, old_end - count, old_end);
            std::fill_n(target, count, value_copy);
        }
        else
        {
            fill_uninitialized_value(end_, count - tail, value_copy);
            T *old_end = end_;
            end_ += count - tail;
            for (size_type i = 0; i < tail; ++i)
            {
                std::construct_at(end_, std::move(target[i]));
                ++end_;
            }
            std::fill(target, old_end, value_copy);
        }
        return target;
    }

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr iterator insert(const_iterator pos, InputIt first, InputIt last)
    {
        const size_type index = static_cast<size_type>(pos - data_);
        if constexpr (detail::is_forward_iter_v<InputIt>)
        {
            const auto dist = std::distance(first, last);
            if (dist <= 0)
            {
                return data_ + index;
            }
            const size_type count = static_cast<size_type>(dist);
            const size_type cur_size = size();

            if (cur_size + count > capacity())
            {
                const size_type old_cap = capacity();
                const size_type new_cap = calculate_growth(cur_size + count);
                T *new_data = allocate_buffer(new_cap);
                AllocationGuard guard{this, new_data, new_cap, 0, true};

                size_type constructed = 0;
                if constexpr (detail::is_memcpy_compatible_iter_v<InputIt, T>)
                {
                    if (!std::is_constant_evaluated())
                    {
                        detail::fast_memcpy(new_data + index, std::to_address(first), count * sizeof(T));
                        constructed = count;
                    }
                }
                if (constructed == 0)
                {
                    try
                    {
                        for (InputIt it = first; it != last; ++it, ++constructed)
                        {
                            std::construct_at(new_data + index + constructed, *it);
                        }
                    }
                    catch (...)
                    {
                        detail::destroy_range(new_data + index, new_data + index + constructed);
                        throw;
                    }
                }

                try
                {
                    relocate_range(new_data, data_, index);
                }
                catch (...)
                {
                    detail::destroy_range(new_data + index, new_data + index + count);
                    throw;
                }
                try
                {
                    relocate_range(new_data + index + count, data_ + index, cur_size - index);
                }
                catch (...)
                {
                    detail::destroy_range(new_data, new_data + index + count);
                    throw;
                }

                guard.active = false;
                deallocate_buffer(data_, old_cap);
                data_ = new_data;
                end_ = new_data + cur_size + count;
                capacity_ = new_data + new_cap;
                return data_ + index;
            }

            T *target = data_ + index;
            const size_type tail = cur_size - index;

            if constexpr (detail::is_memcpy_compatible_iter_v<InputIt, T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memmove(target + count, target, tail * sizeof(T));
                    detail::fast_memcpy(target, std::to_address(first), count * sizeof(T));
                    end_ += count;
                    return target;
                }
            }

            if (tail > count)
            {
                T *old_end = end_;
                for (size_type i = 0; i < count; ++i)
                {
                    std::construct_at(end_, std::move(*(old_end - count + i)));
                    ++end_;
                }
                std::move_backward(target, old_end - count, old_end);
                std::copy(first, last, target);
            }
            else
            {
                InputIt mid = first;
                std::advance(mid, static_cast<difference_type>(tail));
                T *old_end = end_;
                size_type extra = 0;
                try
                {
                    for (InputIt it = mid; it != last; ++it, ++extra)
                    {
                        std::construct_at(old_end + extra, *it);
                    }
                }
                catch (...)
                {
                    detail::destroy_range(old_end, old_end + extra);
                    throw;
                }
                end_ += extra;
                for (size_type i = 0; i < tail; ++i)
                {
                    std::construct_at(end_, std::move(target[i]));
                    ++end_;
                }
                std::copy(first, mid, target);
            }
            return target;
        }
        else
        {
            vector tmp(first, last, alloc_);
            return insert(data_ + index, std::make_move_iterator(tmp.begin()), std::make_move_iterator(tmp.end()));
        }
    }

    constexpr iterator insert(const_iterator pos, std::initializer_list<T> ilist)
    {
        return insert(pos, ilist.begin(), ilist.end());
    }

    constexpr iterator erase(const_iterator pos)
    {
        return erase(pos, pos + 1);
    }

    constexpr iterator erase(const_iterator first, const_iterator last)
    {
        T *mut_first = data_ + (first - data_);
        T *mut_last = data_ + (last - data_);
        if (mut_first == mut_last)
        {
            return mut_first;
        }

        const size_type count = static_cast<size_type>(mut_last - mut_first);
        const size_type tail = static_cast<size_type>(end_ - mut_last);

        if constexpr (is_trivially_relocatable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::destroy_range(mut_first, mut_last);
                detail::fast_memmove(mut_first, mut_last, tail * sizeof(T));
                end_ -= count;
                return mut_first;
            }
        }

        T *new_end = std::move(mut_last, end_, mut_first);
        detail::destroy_range(new_end, end_);
        end_ = new_end;
        return mut_first;
    }

    constexpr void resize(size_type count)
    {
        const size_type cur_size = size();
        if (count < cur_size)
        {
            detail::destroy_range(data_ + count, end_);
            end_ = data_ + count;
        }
        else if (count > cur_size)
        {
            if (count > capacity())
            {
                if constexpr (use_c_heap && detail::is_zero_default_init_v<T>)
                {
                    if (!std::is_constant_evaluated() && cur_size == 0)
                    {
                        T *zero_buf = allocate_zeroed_buffer(count);
                        deallocate_buffer(data_, capacity());
                        data_ = zero_buf;
                        end_ = zero_buf + count;
                        capacity_ = zero_buf + count;
                        return;
                    }
                }
                reallocate_to(calculate_growth(count));
            }
            fill_uninitialized_default(end_, count - cur_size);
            end_ = data_ + count;
        }
    }

    constexpr void resize(size_type count, const T &value)
    {
        const size_type cur_size = size();
        if (count < cur_size)
        {
            detail::destroy_range(data_ + count, end_);
            end_ = data_ + count;
        }
        else if (count > cur_size)
        {
            if (count > capacity())
            {
                if constexpr (use_c_heap && std::is_trivially_copyable_v<T>)
                {
                    if (!std::is_constant_evaluated() && cur_size == 0 && detail::is_all_zero_bytes(value))
                    {
                        T *zero_buf = allocate_zeroed_buffer(count);
                        deallocate_buffer(data_, capacity());
                        data_ = zero_buf;
                        end_ = zero_buf + count;
                        capacity_ = zero_buf + count;
                        return;
                    }
                }
                T value_copy(value);
                reallocate_to(calculate_growth(count));
                fill_uninitialized_value(end_, count - cur_size, value_copy);
                end_ = data_ + count;
                return;
            }
            fill_uninitialized_value(end_, count - cur_size, value);
            end_ = data_ + count;
        }
    }

    constexpr void resize(size_type count, uninitialized_t)
    {
        static_assert(std::is_trivially_default_constructible_v<T>,
                      "all::uninitialized_t requires trivially default constructible types.");
        const size_type cur_size = size();
        if (count < cur_size)
        {
            detail::destroy_range(data_ + count, end_);
            end_ = data_ + count;
            return;
        }
        if (count > capacity())
        {
            reallocate_to(calculate_growth(count));
        }
        end_ = data_ + count;
    }

    constexpr void swap(vector &other) noexcept(AllocTraits::propagate_on_container_swap::value ||
                                                AllocTraits::is_always_equal::value)
    {
        if (this == &other) [[unlikely]]
        {
            return;
        }
        if constexpr (AllocTraits::propagate_on_container_swap::value)
        {
            std::swap(alloc_, other.alloc_);
        }
        swap_data(other);
    }
};

// -----------------------------------------------------------------------------
// Deduction Guides
// -----------------------------------------------------------------------------
template <typename InputIt, typename Alloc = std::allocator<typename std::iterator_traits<InputIt>::value_type>>
vector(InputIt, InputIt, Alloc = Alloc()) -> vector<typename std::iterator_traits<InputIt>::value_type, Alloc>;

// -----------------------------------------------------------------------------
// Non-Member Functions
// -----------------------------------------------------------------------------
template <typename T, typename Allocator>
[[nodiscard]] constexpr bool operator==(const vector<T, Allocator> &lhs, const vector<T, Allocator> &rhs)
{
    const std::size_t n = lhs.size();
    if (n != rhs.size())
    {
        return false;
    }
    if constexpr (std::has_unique_object_representations_v<T>)
    {
        if (!std::is_constant_evaluated())
        {
            return detail::fast_memcmp(lhs.data(), rhs.data(), n * sizeof(T)) == 0;
        }
    }
    return std::equal(lhs.begin(), lhs.end(), rhs.begin());
}

template <typename T, typename Allocator>
[[nodiscard]] constexpr auto operator<=>(const vector<T, Allocator> &lhs, const vector<T, Allocator> &rhs)
    requires requires(const T &a, const T &b) { detail::synth_three_way(a, b); }
{
    if constexpr (sizeof(T) == 1 && (std::is_same_v<T, unsigned char> || std::is_same_v<T, char8_t>))
    {
        if (!std::is_constant_evaluated())
        {
            const std::size_t min_len = std::min(lhs.size(), rhs.size());
            const int cmp = detail::fast_memcmp(lhs.data(), rhs.data(), min_len);
            if (cmp != 0)
            {
                return cmp <=> 0;
            }
            return lhs.size() <=> rhs.size();
        }
    }
    return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(),
                                                  detail::synth_three_way);
}

template <typename T, typename Allocator>
constexpr void swap(vector<T, Allocator> &lhs, vector<T, Allocator> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

template <typename T, typename Allocator, typename U>
constexpr typename vector<T, Allocator>::size_type erase(vector<T, Allocator> &c, const U &value)
{
    auto it = std::remove(c.begin(), c.end(), value);
    auto removed = static_cast<typename vector<T, Allocator>::size_type>(c.end() - it);
    c.erase(it, c.end());
    return removed;
}

template <typename T, typename Allocator, typename Pred>
constexpr typename vector<T, Allocator>::size_type erase_if(vector<T, Allocator> &c, Pred pred)
{
    auto it = std::remove_if(c.begin(), c.end(), pred);
    auto removed = static_cast<typename vector<T, Allocator>::size_type>(c.end() - it);
    c.erase(it, c.end());
    return removed;
}

} // namespace all
