#pragma once

#include "vector.hpp"
#include <algorithm>
#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace all
{

template <typename T, typename Allocator = std::allocator<T>> class ring_buffer
{
  private:
    using AllocTraits = std::allocator_traits<Allocator>;

    static constexpr bool use_c_heap = std::is_same_v<Allocator, std::allocator<T>> &&
                                       std::is_trivially_copyable_v<T> && alignof(T) <= alignof(std::max_align_t);

    static constexpr bool pass_by_value_on_realloc = std::is_trivially_copyable_v<T> && sizeof(T) <= 16;

    [[no_unique_address]] Allocator alloc_{};
    T *data_ = nullptr;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
    std::size_t cap_ = 0; // Always 0 or a power of 2

    static constexpr std::size_t initial_cap() noexcept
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
            return 8;
        }
    }

    [[nodiscard]] constexpr T *allocate_buf(std::size_t n)
    {
        if (n == 0)
        {
            return nullptr;
        }
        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated())
            {
                if (n > max_size()) [[unlikely]]
                {
                    throw std::length_error("all::ring_buffer allocation exceeds max_size");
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

    constexpr void deallocate_buf(T *p, std::size_t n) noexcept
    {
        if (p == nullptr)
        {
            return;
        }
        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated())
            {
                std::free(p);
                return;
            }
        }
        AllocTraits::deallocate(alloc_, p, n);
    }

    constexpr void destroy_all() noexcept
    {
        if (size_ == 0)
        {
            return;
        }
        if constexpr (!std::is_trivially_destructible_v<T>)
        {
            const std::size_t first_len = std::min(size_, cap_ - head_);
            detail::destroy_range(data_ + head_, data_ + head_ + first_len);
            if (first_len < size_)
            {
                detail::destroy_range(data_, data_ + (size_ - first_len));
            }
        }
        size_ = 0;
        head_ = 0;
    }

    constexpr void copy_range_to_linear(T *dst, const ring_buffer &src) const
    {
        if (src.size_ == 0)
        {
            return;
        }
        const std::size_t first_len = std::min(src.size_, src.cap_ - src.head_);
        const std::size_t second_len = src.size_ - first_len;
        if constexpr (std::is_trivially_copyable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                detail::fast_memcpy(dst, src.data_ + src.head_, first_len * sizeof(T));
                detail::fast_memcpy(dst + first_len, src.data_, second_len * sizeof(T));
                return;
            }
        }
        std::size_t constructed = 0;
        try
        {
            for (std::size_t i = 0; i < first_len; ++i, ++constructed)
            {
                std::construct_at(dst + constructed, src.data_[src.head_ + i]);
            }
            for (std::size_t i = 0; i < second_len; ++i, ++constructed)
            {
                std::construct_at(dst + constructed, src.data_[i]);
            }
        }
        catch (...)
        {
            detail::destroy_range(dst, dst + constructed);
            throw;
        }
    }

    ALL_VECTOR_NOINLINE ALL_VECTOR_COLD constexpr void grow()
    {
        if (cap_ > max_size() / 2) [[unlikely]]
        {
            throw std::length_error("all::ring_buffer capacity exceeds max_size");
        }
        const std::size_t new_cap = cap_ == 0 ? initial_cap() : cap_ * 2;
        if constexpr (use_c_heap)
        {
            if (!std::is_constant_evaluated() && data_ != nullptr && head_ == 0)
            {
                void *raw = std::realloc(data_, new_cap * sizeof(T));
                if (raw == nullptr) [[unlikely]]
                {
                    throw std::bad_alloc();
                }
                data_ = static_cast<T *>(raw);
                cap_ = new_cap;
                return;
            }
        }
        T *new_data = allocate_buf(new_cap);

        if (size_ > 0)
        {
            const std::size_t first_len = std::min(size_, cap_ - head_);
            const std::size_t second_len = size_ - first_len;
            if constexpr (is_trivially_relocatable_v<T>)
            {
                if (!std::is_constant_evaluated())
                {
                    detail::fast_memcpy(new_data, data_ + head_, first_len * sizeof(T));
                    detail::fast_memcpy(new_data + first_len, data_, second_len * sizeof(T));
                    deallocate_buf(data_, cap_);
                    data_ = new_data;
                    head_ = 0;
                    cap_ = new_cap;
                    return;
                }
            }

            std::size_t constructed = 0;
            try
            {
                for (std::size_t i = 0; i < first_len; ++i, ++constructed)
                {
                    std::construct_at(new_data + constructed, std::move_if_noexcept(data_[head_ + i]));
                }
                for (std::size_t i = 0; i < second_len; ++i, ++constructed)
                {
                    std::construct_at(new_data + constructed, std::move_if_noexcept(data_[i]));
                }
            }
            catch (...)
            {
                detail::destroy_range(new_data, new_data + constructed);
                deallocate_buf(new_data, new_cap);
                throw;
            }
            destroy_all();
            size_ = constructed;
        }

        deallocate_buf(data_, cap_);
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
    }

    ALL_VECTOR_NOINLINE ALL_VECTOR_COLD constexpr T &grow_and_push_by_value(T value)
    {
        grow();
        T *slot = data_ + size_;
        if (!std::is_constant_evaluated())
        {
            *slot = value;
        }
        else
        {
            std::construct_at(slot, value);
        }
        ++size_;
        return *slot;
    }

    template <typename... Args> ALL_VECTOR_NOINLINE ALL_VECTOR_COLD constexpr T &grow_and_emplace_back(Args &&...args)
    {
        T temp(std::forward<Args>(args)...);
        grow();
        T *slot = data_ + size_;
        std::construct_at(slot, std::move(temp));
        ++size_;
        return *slot;
    }

  public:
    using value_type = T;
    using allocator_type = Allocator;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using reference = T &;
    using const_reference = const T &;
    using pointer = typename AllocTraits::pointer;
    using const_pointer = typename AllocTraits::const_pointer;

    constexpr ring_buffer() noexcept(noexcept(Allocator())) = default;

    constexpr explicit ring_buffer(const Allocator &alloc) noexcept : alloc_(alloc)
    {
    }

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr ring_buffer(InputIt first, InputIt last, const Allocator &alloc = Allocator()) : alloc_(alloc)
    {
        for (; first != last; ++first)
        {
            emplace_back(*first);
        }
    }

    constexpr ring_buffer(const ring_buffer &other)
        : alloc_(AllocTraits::select_on_container_copy_construction(other.alloc_))
    {
        if (other.size_ > 0)
        {
            const std::size_t new_cap = std::max(initial_cap(), std::bit_ceil(other.size_));
            data_ = allocate_buf(new_cap);
            try
            {
                copy_range_to_linear(data_, other);
            }
            catch (...)
            {
                deallocate_buf(data_, new_cap);
                data_ = nullptr;
                throw;
            }
            cap_ = new_cap;
            size_ = other.size_;
        }
    }

    constexpr ring_buffer(const ring_buffer &other, const Allocator &alloc) : alloc_(alloc)
    {
        if (other.size_ > 0)
        {
            const std::size_t new_cap = std::max(initial_cap(), std::bit_ceil(other.size_));
            data_ = allocate_buf(new_cap);
            try
            {
                copy_range_to_linear(data_, other);
            }
            catch (...)
            {
                deallocate_buf(data_, new_cap);
                data_ = nullptr;
                throw;
            }
            cap_ = new_cap;
            size_ = other.size_;
        }
    }

    constexpr ring_buffer(ring_buffer &&other) noexcept
        : alloc_(std::move(other.alloc_)), data_(std::exchange(other.data_, nullptr)),
          head_(std::exchange(other.head_, 0)), size_(std::exchange(other.size_, 0)), cap_(std::exchange(other.cap_, 0))
    {
    }

    constexpr ring_buffer(ring_buffer &&other, const Allocator &alloc) : alloc_(alloc)
    {
        if (AllocTraits::is_always_equal::value || alloc_ == other.alloc_)
        {
            data_ = std::exchange(other.data_, nullptr);
            head_ = std::exchange(other.head_, 0);
            size_ = std::exchange(other.size_, 0);
            cap_ = std::exchange(other.cap_, 0);
        }
        else if (other.size_ > 0)
        {
            const std::size_t new_cap = std::max(initial_cap(), std::bit_ceil(other.size_));
            data_ = allocate_buf(new_cap);
            std::size_t constructed = 0;
            try
            {
                for (; constructed < other.size_; ++constructed)
                {
                    std::construct_at(data_ + constructed, std::move(other[constructed]));
                }
            }
            catch (...)
            {
                detail::destroy_range(data_, data_ + constructed);
                deallocate_buf(data_, new_cap);
                data_ = nullptr;
                throw;
            }
            cap_ = new_cap;
            size_ = other.size_;
        }
    }

    constexpr ~ring_buffer()
    {
        destroy_all();
        deallocate_buf(data_, cap_);
    }

    constexpr ring_buffer &operator=(const ring_buffer &other)
    {
        if (this == &other) [[unlikely]]
        {
            return *this;
        }
        if constexpr (AllocTraits::propagate_on_container_copy_assignment::value)
        {
            ring_buffer tmp(other, other.alloc_);
            destroy_all();
            deallocate_buf(data_, cap_);
            alloc_ = other.alloc_;
            data_ = std::exchange(tmp.data_, nullptr);
            head_ = std::exchange(tmp.head_, 0);
            size_ = std::exchange(tmp.size_, 0);
            cap_ = std::exchange(tmp.cap_, 0);
        }
        else
        {
            ring_buffer tmp(other, alloc_);
            std::swap(data_, tmp.data_);
            std::swap(head_, tmp.head_);
            std::swap(size_, tmp.size_);
            std::swap(cap_, tmp.cap_);
        }
        return *this;
    }

    constexpr ring_buffer &operator=(ring_buffer &&other) noexcept(
        AllocTraits::propagate_on_container_move_assignment::value || AllocTraits::is_always_equal::value)
    {
        if (this == &other) [[unlikely]]
        {
            return *this;
        }
        if constexpr (AllocTraits::propagate_on_container_move_assignment::value)
        {
            destroy_all();
            deallocate_buf(data_, cap_);
            alloc_ = std::move(other.alloc_);
            data_ = std::exchange(other.data_, nullptr);
            head_ = std::exchange(other.head_, 0);
            size_ = std::exchange(other.size_, 0);
            cap_ = std::exchange(other.cap_, 0);
        }
        else if (AllocTraits::is_always_equal::value || alloc_ == other.alloc_)
        {
            destroy_all();
            deallocate_buf(data_, cap_);
            data_ = std::exchange(other.data_, nullptr);
            head_ = std::exchange(other.head_, 0);
            size_ = std::exchange(other.size_, 0);
            cap_ = std::exchange(other.cap_, 0);
        }
        else
        {
            ring_buffer tmp(std::move(other), alloc_);
            destroy_all();
            deallocate_buf(data_, cap_);
            data_ = std::exchange(tmp.data_, nullptr);
            head_ = std::exchange(tmp.head_, 0);
            size_ = std::exchange(tmp.size_, 0);
            cap_ = std::exchange(tmp.cap_, 0);
        }
        return *this;
    }

    [[nodiscard]] constexpr allocator_type get_allocator() const noexcept
    {
        return alloc_;
    }

    [[nodiscard]] constexpr bool empty() const noexcept
    {
        return size_ == 0;
    }

    [[nodiscard]] constexpr size_type size() const noexcept
    {
        return size_;
    }

    [[nodiscard]] constexpr size_type max_size() const noexcept
    {
        const size_type diff_max = static_cast<size_type>(std::numeric_limits<difference_type>::max()) / sizeof(T);
        const size_type alloc_max = AllocTraits::max_size(alloc_);
        const size_type lim = diff_max < alloc_max ? diff_max : alloc_max;
        const size_type max_pow2 = size_type{1} << (std::numeric_limits<size_type>::digits - 2);
        return lim < max_pow2 ? lim : max_pow2;
    }

    [[nodiscard]] constexpr reference operator[](size_type pos) noexcept
    {
        return data_[(head_ + pos) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr const_reference operator[](size_type pos) const noexcept
    {
        return data_[(head_ + pos) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr reference front() noexcept
    {
        return data_[head_];
    }

    [[nodiscard]] constexpr const_reference front() const noexcept
    {
        return data_[head_];
    }

    [[nodiscard]] constexpr reference back() noexcept
    {
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr const_reference back() const noexcept
    {
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    ALL_VECTOR_ALWAYS_INLINE constexpr void push_back(const T &value)
    {
        if (size_ == cap_) [[unlikely]]
        {
            if constexpr (pass_by_value_on_realloc)
            {
                grow_and_push_by_value(value);
            }
            else
            {
                grow_and_emplace_back(value);
            }
            return;
        }
        const std::size_t idx = (head_ + size_) & (cap_ - 1);
        if constexpr (std::is_trivially_copy_assignable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                data_[idx] = value;
                ++size_;
                return;
            }
        }
        std::construct_at(data_ + idx, value);
        ++size_;
    }

    ALL_VECTOR_ALWAYS_INLINE constexpr void push_back(T &&value)
    {
        if (size_ == cap_) [[unlikely]]
        {
            if constexpr (pass_by_value_on_realloc)
            {
                grow_and_push_by_value(value);
            }
            else
            {
                grow_and_emplace_back(std::move(value));
            }
            return;
        }
        const std::size_t idx = (head_ + size_) & (cap_ - 1);
        if constexpr (std::is_trivially_move_assignable_v<T>)
        {
            if (!std::is_constant_evaluated())
            {
                data_[idx] = std::move(value);
                ++size_;
                return;
            }
        }
        std::construct_at(data_ + idx, std::move(value));
        ++size_;
    }

    template <typename... Args> ALL_VECTOR_ALWAYS_INLINE constexpr reference emplace_back(Args &&...args)
    {
        if (size_ == cap_) [[unlikely]]
        {
            if constexpr (pass_by_value_on_realloc && std::is_constructible_v<T, Args &&...>)
            {
                return grow_and_push_by_value(T(std::forward<Args>(args)...));
            }
            else
            {
                return grow_and_emplace_back(std::forward<Args>(args)...);
            }
        }
        T *slot = data_ + ((head_ + size_) & (cap_ - 1));
        std::construct_at(slot, std::forward<Args>(args)...);
        ++size_;
        return *slot;
    }

    ALL_VECTOR_ALWAYS_INLINE constexpr void pop_front() noexcept
    {
        if constexpr (!std::is_trivially_destructible_v<T>)
        {
            std::destroy_at(data_ + head_);
        }
        head_ = (head_ + 1) & (cap_ - 1);
        --size_;
    }

    constexpr void pop_back() noexcept
    {
        const std::size_t idx = (head_ + size_ - 1) & (cap_ - 1);
        if constexpr (!std::is_trivially_destructible_v<T>)
        {
            std::destroy_at(data_ + idx);
        }
        --size_;
    }

    constexpr void clear() noexcept
    {
        destroy_all();
    }

    constexpr void swap(ring_buffer &other) noexcept(AllocTraits::propagate_on_container_swap::value ||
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
        std::swap(data_, other.data_);
        std::swap(head_, other.head_);
        std::swap(size_, other.size_);
        std::swap(cap_, other.cap_);
    }

    [[nodiscard]] constexpr bool operator==(const ring_buffer &other) const
    {
        if (size_ != other.size_)
        {
            return false;
        }
        for (std::size_t i = 0; i < size_; ++i)
        {
            if (!((*this)[i] == other[i]))
            {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] constexpr auto operator<=>(const ring_buffer &other) const
        requires requires(const T &a, const T &b) { detail::synth_three_way(a, b); }
    {
        const std::size_t min_len = std::min(size_, other.size_);
        for (std::size_t i = 0; i < min_len; ++i)
        {
            if (auto cmp = detail::synth_three_way((*this)[i], other[i]); cmp != 0)
            {
                return cmp;
            }
        }
        return size_ <=> other.size_;
    }
};

template <typename T, typename Allocator>
struct is_trivially_relocatable<ring_buffer<T, Allocator>>
    : std::bool_constant<std::is_empty_v<Allocator> || is_trivially_relocatable_v<Allocator>>
{
};

template <typename T, typename Allocator>
constexpr void swap(ring_buffer<T, Allocator> &lhs, ring_buffer<T, Allocator> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

// -----------------------------------------------------------------------------
// all::queue
// -----------------------------------------------------------------------------
template <typename T, typename Container = all::ring_buffer<T>> class queue
{
    static_assert(std::is_same_v<T, typename Container::value_type>, "all::queue T must match Container::value_type");

  public:
    using container_type = Container;
    using value_type = typename Container::value_type;
    using size_type = typename Container::size_type;
    using reference = typename Container::reference;
    using const_reference = typename Container::const_reference;

  protected:
    Container c{};

  public:
    constexpr queue() = default;

    constexpr explicit queue(const Container &cont) : c(cont)
    {
    }

    constexpr explicit queue(Container &&cont) : c(std::move(cont))
    {
    }

    constexpr queue(const queue &other) = default;
    constexpr queue(queue &&other) = default;

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr queue(InputIt first, InputIt last) : c(first, last)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr explicit queue(const Alloc &alloc) : c(alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr queue(const Container &cont, const Alloc &alloc) : c(cont, alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr queue(Container &&cont, const Alloc &alloc) : c(std::move(cont), alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr queue(const queue &other, const Alloc &alloc) : c(other.c, alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr queue(queue &&other, const Alloc &alloc) : c(std::move(other.c), alloc)
    {
    }

    template <typename InputIt, typename Alloc, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr queue(InputIt first, InputIt last, const Alloc &alloc) : c(first, last, alloc)
    {
    }

    constexpr ~queue() = default;

    constexpr queue &operator=(const queue &other) = default;
    constexpr queue &operator=(queue &&other) = default;

    [[nodiscard]] constexpr reference front()
    {
        return c.front();
    }

    [[nodiscard]] constexpr const_reference front() const
    {
        return c.front();
    }

    [[nodiscard]] constexpr reference back()
    {
        return c.back();
    }

    [[nodiscard]] constexpr const_reference back() const
    {
        return c.back();
    }

    [[nodiscard]] constexpr bool empty() const noexcept(noexcept(c.empty()))
    {
        return c.empty();
    }

    [[nodiscard]] constexpr size_type size() const noexcept(noexcept(c.size()))
    {
        return c.size();
    }

    constexpr void push(const value_type &value)
    {
        c.push_back(value);
    }

    constexpr void push(value_type &&value)
    {
        c.push_back(std::move(value));
    }

    template <typename... Args> constexpr decltype(auto) emplace(Args &&...args)
    {
        return c.emplace_back(std::forward<Args>(args)...);
    }

    constexpr void pop()
    {
        c.pop_front();
    }

    constexpr void swap(queue &other) noexcept(std::is_nothrow_swappable_v<Container>)
    {
        using std::swap;
        swap(c, other.c);
    }

    template <typename U, typename C> friend constexpr bool operator==(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator!=(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator<(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator<=(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator>(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator>=(const queue<U, C> &lhs, const queue<U, C> &rhs);

    template <typename U, typename C>
        requires std::three_way_comparable<C>
    friend constexpr std::compare_three_way_result_t<C> operator<=>(const queue<U, C> &lhs, const queue<U, C> &rhs);
};

template <typename Container> queue(Container) -> queue<typename Container::value_type, Container>;

template <typename InputIt> queue(InputIt, InputIt) -> queue<typename std::iterator_traits<InputIt>::value_type>;

template <typename Container, typename Alloc>
    requires std::uses_allocator_v<Container, Alloc>
queue(Container, Alloc) -> queue<typename Container::value_type, Container>;

template <typename InputIt, typename Alloc>
queue(InputIt, InputIt, Alloc) -> queue<typename std::iterator_traits<InputIt>::value_type,
                                        all::ring_buffer<typename std::iterator_traits<InputIt>::value_type, Alloc>>;

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator==(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c == rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator!=(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c != rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator<(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c < rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator<=(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c <= rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator>(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c > rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator>=(const queue<T, Container> &lhs, const queue<T, Container> &rhs)
{
    return lhs.c >= rhs.c;
}

template <typename T, typename Container>
    requires std::three_way_comparable<Container>
[[nodiscard]] constexpr std::compare_three_way_result_t<Container> operator<=>(const queue<T, Container> &lhs,
                                                                               const queue<T, Container> &rhs)
{
    return lhs.c <=> rhs.c;
}

template <typename T, typename Container>
    requires std::is_swappable_v<Container>
constexpr void swap(queue<T, Container> &lhs, queue<T, Container> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

} // namespace all

namespace std
{

template <typename T, typename Container, typename Alloc>
struct uses_allocator<all::queue<T, Container>, Alloc> : std::uses_allocator<Container, Alloc>::type
{
};

} // namespace std
