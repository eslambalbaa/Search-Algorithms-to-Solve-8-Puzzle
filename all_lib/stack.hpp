#pragma once

#include "vector.hpp"
#include <compare>
#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

namespace all
{

template <typename T, typename Container = all::vector<T>> class stack
{
    static_assert(std::is_same_v<T, typename Container::value_type>, "all::stack T must match Container::value_type");

  public:
    using container_type = Container;
    using value_type = typename Container::value_type;
    using size_type = typename Container::size_type;
    using reference = typename Container::reference;
    using const_reference = typename Container::const_reference;

  protected:
    Container c{};

  public:
    constexpr stack() = default;

    constexpr explicit stack(const Container &cont) : c(cont)
    {
    }

    constexpr explicit stack(Container &&cont) : c(std::move(cont))
    {
    }

    constexpr stack(const stack &other) = default;
    constexpr stack(stack &&other) = default;

    template <typename InputIt, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
    constexpr stack(InputIt first, InputIt last) : c(first, last)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr explicit stack(const Alloc &alloc) : c(alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr stack(const Container &cont, const Alloc &alloc) : c(cont, alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr stack(Container &&cont, const Alloc &alloc) : c(std::move(cont), alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr stack(const stack &other, const Alloc &alloc) : c(other.c, alloc)
    {
    }

    template <typename Alloc>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr stack(stack &&other, const Alloc &alloc) : c(std::move(other.c), alloc)
    {
    }

    template <typename InputIt, typename Alloc, typename = std::enable_if_t<!std::is_integral_v<InputIt>>>
        requires std::uses_allocator_v<Container, Alloc>
    constexpr stack(InputIt first, InputIt last, const Alloc &alloc) : c(first, last, alloc)
    {
    }

    constexpr ~stack() = default;

    constexpr stack &operator=(const stack &other) = default;
    constexpr stack &operator=(stack &&other) = default;

    [[nodiscard]] constexpr reference top()
    {
        return c.back();
    }

    [[nodiscard]] constexpr const_reference top() const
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
        c.pop_back();
    }

    constexpr void swap(stack &other) noexcept(std::is_nothrow_swappable_v<Container>)
    {
        using std::swap;
        swap(c, other.c);
    }

    template <typename U, typename C> friend constexpr bool operator==(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator!=(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator<(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator<=(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator>(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C> friend constexpr bool operator>=(const stack<U, C> &lhs, const stack<U, C> &rhs);

    template <typename U, typename C>
        requires std::three_way_comparable<C>
    friend constexpr std::compare_three_way_result_t<C> operator<=>(const stack<U, C> &lhs, const stack<U, C> &rhs);
};

template <typename Container> stack(Container) -> stack<typename Container::value_type, Container>;

template <typename InputIt> stack(InputIt, InputIt) -> stack<typename std::iterator_traits<InputIt>::value_type>;

template <typename Container, typename Alloc>
    requires std::uses_allocator_v<Container, Alloc>
stack(Container, Alloc) -> stack<typename Container::value_type, Container>;

template <typename InputIt, typename Alloc>
stack(InputIt, InputIt, Alloc) -> stack<typename std::iterator_traits<InputIt>::value_type,
                                        all::vector<typename std::iterator_traits<InputIt>::value_type, Alloc>>;

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator==(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c == rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator!=(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c != rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator<(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c < rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator<=(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c <= rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator>(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c > rhs.c;
}

template <typename T, typename Container>
[[nodiscard]] constexpr bool operator>=(const stack<T, Container> &lhs, const stack<T, Container> &rhs)
{
    return lhs.c >= rhs.c;
}

template <typename T, typename Container>
    requires std::three_way_comparable<Container>
[[nodiscard]] constexpr std::compare_three_way_result_t<Container> operator<=>(const stack<T, Container> &lhs,
                                                                               const stack<T, Container> &rhs)
{
    return lhs.c <=> rhs.c;
}

template <typename T, typename Container>
    requires std::is_swappable_v<Container>
constexpr void swap(stack<T, Container> &lhs, stack<T, Container> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

} // namespace all

namespace std
{

template <typename T, typename Container, typename Alloc>
struct uses_allocator<all::stack<T, Container>, Alloc> : std::uses_allocator<Container, Alloc>::type
{
};

} // namespace std
