#pragma once

#include "detail/swiss_table.hpp"

#include <concepts>
#include <cstddef>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <type_traits>
#include <utility>

namespace all
{

namespace detail
{

template <typename Key, typename Allocator> struct set_swiss_policy
{
    using key_type = Key;
    using mapped_type = void;
    using value_type = Key;

    static constexpr bool is_trivially_relocatable = all::is_trivially_relocatable_v<Key>;
    static constexpr bool is_trivially_destructible = std::is_trivially_destructible_v<value_type>;

    union slot_type {
        value_type value;

        slot_type() noexcept
        {
        }
        ~slot_type()
        {
        }
    };

    using alloc_traits = std::allocator_traits<Allocator>;

    [[nodiscard]] static const key_type &key(const slot_type &s) noexcept
    {
        return s.value;
    }

    [[nodiscard]] static key_type &node_key(slot_type &s) noexcept
    {
        return s.value;
    }

    [[nodiscard]] static value_type &element(slot_type &s) noexcept
    {
        return s.value;
    }

    [[nodiscard]] static const value_type &element(const slot_type &s) noexcept
    {
        return s.value;
    }

    template <typename... Args> static void construct(Allocator &alloc, slot_type *s, Args &&...args)
    {
        alloc_traits::construct(alloc, std::addressof(s->value), std::forward<Args>(args)...);
    }

    static void destroy(Allocator &alloc, slot_type *s) noexcept
    {
        alloc_traits::destroy(alloc, std::addressof(s->value));
    }

    static void copy_construct(Allocator &alloc, slot_type *dst, const slot_type *src)
    {
        alloc_traits::construct(alloc, std::addressof(dst->value), src->value);
    }

    static void move_construct(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        alloc_traits::construct(alloc, std::addressof(dst->value), std::move_if_noexcept(src->value));
    }

    static void construct_node(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        move_construct(alloc, dst, src);
    }

    static void destroy_node(Allocator &alloc, slot_type *s) noexcept
    {
        destroy(alloc, s);
    }

    static void construct_from_node(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        move_construct(alloc, dst, src);
    }

    static void relocate(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        if constexpr (is_trivially_relocatable)
        {
            std::memcpy(static_cast<void *>(std::addressof(dst->value)),
                        static_cast<const void *>(std::addressof(src->value)), sizeof(value_type));
        }
        else
        {
            move_construct(alloc, dst, src);
            destroy(alloc, src);
        }
    }
};

} // namespace detail

template <typename Key, typename Hash = all::hash<Key>, typename KeyEqual = std::equal_to<Key>,
          typename Allocator = std::allocator<Key>>
class unordered_set
{
    using policy_type = detail::set_swiss_policy<Key, Allocator>;
    using table_type = detail::swiss_table<policy_type, Hash, KeyEqual, Allocator>;

    table_type table_;

    template <typename, typename, typename, typename> friend class unordered_set;

  public:
    using key_type = Key;
    using value_type = Key;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = KeyEqual;
    using allocator_type = Allocator;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = typename std::allocator_traits<Allocator>::pointer;
    using const_pointer = typename std::allocator_traits<Allocator>::const_pointer;
    using iterator = typename table_type::const_iterator;
    using const_iterator = typename table_type::const_iterator;
    using local_iterator = typename table_type::const_local_iterator;
    using const_local_iterator = typename table_type::const_local_iterator;
    using node_type = typename table_type::node_type;

    struct insert_return_type
    {
        iterator position;
        bool inserted;
        node_type node;
    };

  private:
    template <typename Arg> std::pair<iterator, bool> emplace_single_arg(Arg &&arg)
    {
        if constexpr (std::same_as<std::remove_cvref_t<Arg>, Key>)
        {
            auto res = table_.emplace_key_args(arg, std::forward<Arg>(arg));
            return {const_iterator(res.first), res.second};
        }
        else
        {
            auto res = table_.emplace_generic(std::forward<Arg>(arg));
            return {const_iterator(res.first), res.second};
        }
    }

  public:
    unordered_set() = default;

    explicit unordered_set(size_type bucket_count, const Hash &hash = Hash(), const key_equal &equal = key_equal(),
                           const Allocator &alloc = Allocator())
        : table_(bucket_count, hash, equal, alloc)
    {
    }

    unordered_set(size_type bucket_count, const Allocator &alloc)
        : unordered_set(bucket_count, Hash(), key_equal(), alloc)
    {
    }

    unordered_set(size_type bucket_count, const Hash &hash, const Allocator &alloc)
        : unordered_set(bucket_count, hash, key_equal(), alloc)
    {
    }

    explicit unordered_set(const Allocator &alloc) : table_(alloc)
    {
    }

    template <std::input_iterator InputIt>
    unordered_set(InputIt first, InputIt last, size_type bucket_count = 0, const Hash &hash = Hash(),
                  const key_equal &equal = key_equal(), const Allocator &alloc = Allocator())
        : table_(bucket_count, hash, equal, alloc)
    {
        insert(first, last);
    }

    template <std::input_iterator InputIt>
    unordered_set(InputIt first, InputIt last, size_type bucket_count, const Allocator &alloc)
        : unordered_set(first, last, bucket_count, Hash(), key_equal(), alloc)
    {
    }

    template <std::input_iterator InputIt>
    unordered_set(InputIt first, InputIt last, size_type bucket_count, const Hash &hash, const Allocator &alloc)
        : unordered_set(first, last, bucket_count, hash, key_equal(), alloc)
    {
    }

    unordered_set(const unordered_set &) = default;
    unordered_set(const unordered_set &other, const Allocator &alloc) : table_(other.table_, alloc)
    {
    }

    unordered_set(unordered_set &&) noexcept = default;
    unordered_set(unordered_set &&other, const Allocator &alloc) : table_(std::move(other.table_), alloc)
    {
    }

    unordered_set(std::initializer_list<value_type> init, size_type bucket_count = 0, const Hash &hash = Hash(),
                  const key_equal &equal = key_equal(), const Allocator &alloc = Allocator())
        : table_(bucket_count > init.size() ? bucket_count : init.size(), hash, equal, alloc)
    {
        insert(init);
    }

    unordered_set(std::initializer_list<value_type> init, size_type bucket_count, const Allocator &alloc)
        : unordered_set(init, bucket_count, Hash(), key_equal(), alloc)
    {
    }

    unordered_set(std::initializer_list<value_type> init, size_type bucket_count, const Hash &hash,
                  const Allocator &alloc)
        : unordered_set(init, bucket_count, hash, key_equal(), alloc)
    {
    }

    ~unordered_set() = default;

    unordered_set &operator=(const unordered_set &) = default;
    unordered_set &operator=(unordered_set &&) noexcept(
        std::allocator_traits<Allocator>::propagate_on_container_move_assignment::value ||
        std::allocator_traits<Allocator>::is_always_equal::value) = default;

    unordered_set &operator=(std::initializer_list<value_type> init)
    {
        clear();
        reserve(init.size());
        insert(init);
        return *this;
    }

    [[nodiscard]] allocator_type get_allocator() const noexcept
    {
        return table_.get_allocator();
    }

    [[nodiscard]] iterator begin() noexcept
    {
        return table_.cbegin();
    }

    [[nodiscard]] const_iterator begin() const noexcept
    {
        return table_.begin();
    }

    [[nodiscard]] const_iterator cbegin() const noexcept
    {
        return table_.cbegin();
    }

    [[nodiscard]] iterator end() noexcept
    {
        return table_.cend();
    }

    [[nodiscard]] const_iterator end() const noexcept
    {
        return table_.end();
    }

    [[nodiscard]] const_iterator cend() const noexcept
    {
        return table_.cend();
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return table_.empty();
    }

    [[nodiscard]] size_type size() const noexcept
    {
        return table_.size();
    }

    [[nodiscard]] size_type max_size() const noexcept
    {
        return table_.max_size();
    }

    void clear() noexcept
    {
        table_.clear();
    }

    std::pair<iterator, bool> insert(const value_type &value)
    {
        auto res = table_.emplace_key_args(value, value);
        return {const_iterator(res.first), res.second};
    }

    std::pair<iterator, bool> insert(value_type &&value)
    {
        auto res = table_.emplace_key_args(value, std::move(value));
        return {const_iterator(res.first), res.second};
    }

    iterator insert(const_iterator, const value_type &value)
    {
        return insert(value).first;
    }

    iterator insert(const_iterator, value_type &&value)
    {
        return insert(std::move(value)).first;
    }

    template <std::input_iterator InputIt> void insert(InputIt first, InputIt last)
    {
        if constexpr (std::random_access_iterator<InputIt>)
        {
            const auto n = static_cast<size_type>(last - first);
            if (n > 0)
            {
                reserve(size() + n);
            }
        }
        for (; first != last; ++first)
        {
            emplace(*first);
        }
    }

    void insert(std::initializer_list<value_type> init)
    {
        reserve(size() + init.size());
        for (const auto &v : init)
        {
            insert(v);
        }
    }

    insert_return_type insert(node_type &&nh)
    {
        auto res = table_.insert(std::move(nh));
        return {const_iterator(res.position), res.inserted, std::move(res.node)};
    }

    iterator insert(const_iterator hint, node_type &&nh)
    {
        return const_iterator(table_.insert(hint, std::move(nh)));
    }

    template <typename... Args> std::pair<iterator, bool> emplace(Args &&...args)
    {
        if constexpr (sizeof...(Args) == 1)
        {
            return emplace_single_arg(std::forward<Args>(args)...);
        }
        else
        {
            auto res = table_.emplace_generic(std::forward<Args>(args)...);
            return {const_iterator(res.first), res.second};
        }
    }

    template <typename... Args> iterator emplace_hint(const_iterator, Args &&...args)
    {
        return emplace(std::forward<Args>(args)...).first;
    }

    iterator erase(const_iterator pos) noexcept
    {
        return const_iterator(table_.erase(pos));
    }

    iterator erase(const_iterator first, const_iterator last) noexcept
    {
        return const_iterator(table_.erase(first, last));
    }

    size_type erase(const Key &key)
    {
        return table_.erase_key(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual> &&
                 !std::convertible_to<K &&, const_iterator>)
    size_type erase(K &&key)
    {
        return table_.erase_key(key);
    }

    void swap(unordered_set &other) noexcept(noexcept(table_.swap(other.table_)))
    {
        table_.swap(other.table_);
    }

    node_type extract(const_iterator pos)
    {
        return table_.extract(pos);
    }

    node_type extract(const Key &key)
    {
        return table_.extract_key(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual> &&
                 !std::convertible_to<K &&, const_iterator>)
    node_type extract(K &&key)
    {
        return table_.extract_key(key);
    }

    template <typename H2, typename E2> void merge(unordered_set<Key, H2, E2, Allocator> &source)
    {
        table_.merge(source.table_);
    }

    template <typename H2, typename E2> void merge(unordered_set<Key, H2, E2, Allocator> &&source)
    {
        table_.merge(std::move(source.table_));
    }

    [[nodiscard]] size_type count(const Key &key) const
    {
        return table_.count(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] size_type count(const K &key) const
    {
        return table_.count(key);
    }

    [[nodiscard]] iterator find(const Key &key)
    {
        return const_iterator(table_.find(key));
    }

    [[nodiscard]] const_iterator find(const Key &key) const
    {
        return table_.find(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] iterator find(const K &key)
    {
        return const_iterator(table_.find(key));
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] const_iterator find(const K &key) const
    {
        return table_.find(key);
    }

    [[nodiscard]] bool contains(const Key &key) const
    {
        return table_.contains(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] bool contains(const K &key) const
    {
        return table_.contains(key);
    }

    [[nodiscard]] std::pair<iterator, iterator> equal_range(const Key &key)
    {
        auto r = table_.equal_range(key);
        return {const_iterator(r.first), const_iterator(r.second)};
    }

    [[nodiscard]] std::pair<const_iterator, const_iterator> equal_range(const Key &key) const
    {
        return table_.equal_range(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] std::pair<iterator, iterator> equal_range(const K &key)
    {
        auto r = table_.equal_range(key);
        return {const_iterator(r.first), const_iterator(r.second)};
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] std::pair<const_iterator, const_iterator> equal_range(const K &key) const
    {
        return table_.equal_range(key);
    }

    [[nodiscard]] local_iterator begin(size_type n) noexcept
    {
        return table_.cbegin(n);
    }

    [[nodiscard]] const_local_iterator begin(size_type n) const noexcept
    {
        return table_.begin(n);
    }

    [[nodiscard]] const_local_iterator cbegin(size_type n) const noexcept
    {
        return table_.cbegin(n);
    }

    [[nodiscard]] local_iterator end(size_type n) noexcept
    {
        return table_.cend(n);
    }

    [[nodiscard]] const_local_iterator end(size_type n) const noexcept
    {
        return table_.end(n);
    }

    [[nodiscard]] const_local_iterator cend(size_type n) const noexcept
    {
        return table_.cend(n);
    }

    [[nodiscard]] size_type bucket_count() const noexcept
    {
        return table_.bucket_count();
    }

    [[nodiscard]] size_type max_bucket_count() const noexcept
    {
        return table_.max_bucket_count();
    }

    [[nodiscard]] size_type bucket_size(size_type n) const noexcept
    {
        return table_.bucket_size(n);
    }

    [[nodiscard]] size_type bucket(const Key &key) const
    {
        return table_.bucket(key);
    }

    [[nodiscard]] float load_factor() const noexcept
    {
        return table_.load_factor();
    }

    [[nodiscard]] float max_load_factor() const noexcept
    {
        return table_.max_load_factor();
    }

    void max_load_factor(float ml)
    {
        table_.max_load_factor(ml);
    }

    void rehash(size_type count)
    {
        table_.rehash(count);
    }

    void reserve(size_type count)
    {
        table_.reserve(count);
    }

    [[nodiscard]] hasher hash_function() const
    {
        return table_.hash_function();
    }

    [[nodiscard]] key_equal key_eq() const
    {
        return table_.key_eq();
    }
};

template <typename Key, typename Hash, typename KeyEqual, typename Alloc>
[[nodiscard]] bool operator==(const unordered_set<Key, Hash, KeyEqual, Alloc> &lhs,
                              const unordered_set<Key, Hash, KeyEqual, Alloc> &rhs)
{
    if (lhs.size() != rhs.size())
    {
        return false;
    }
    for (const auto &k : lhs)
    {
        if (!rhs.contains(k))
        {
            return false;
        }
    }
    return true;
}

template <typename Key, typename Hash, typename KeyEqual, typename Alloc>
void swap(unordered_set<Key, Hash, KeyEqual, Alloc> &lhs,
          unordered_set<Key, Hash, KeyEqual, Alloc> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

template <typename Key, typename Hash, typename KeyEqual, typename Alloc, typename Pred>
typename unordered_set<Key, Hash, KeyEqual, Alloc>::size_type erase_if(unordered_set<Key, Hash, KeyEqual, Alloc> &c,
                                                                       Pred pred)
{
    typename unordered_set<Key, Hash, KeyEqual, Alloc>::size_type erased = 0;
    for (auto it = c.begin(), last = c.end(); it != last;)
    {
        if (pred(*it))
        {
            it = c.erase(it);
            ++erased;
        }
        else
        {
            ++it;
        }
    }
    return erased;
}

template <std::input_iterator InputIt, typename Hash = all::hash<typename std::iterator_traits<InputIt>::value_type>,
          typename Pred = std::equal_to<typename std::iterator_traits<InputIt>::value_type>,
          typename Alloc = std::allocator<typename std::iterator_traits<InputIt>::value_type>>
unordered_set(InputIt, InputIt, typename unordered_set<int>::size_type = 0, Hash = Hash(), Pred = Pred(),
              Alloc = Alloc()) -> unordered_set<typename std::iterator_traits<InputIt>::value_type, Hash, Pred, Alloc>;

template <typename Key, typename Hash = all::hash<Key>, typename Pred = std::equal_to<Key>,
          typename Alloc = std::allocator<Key>>
unordered_set(std::initializer_list<Key>, typename unordered_set<int>::size_type = 0, Hash = Hash(), Pred = Pred(),
              Alloc = Alloc()) -> unordered_set<Key, Hash, Pred, Alloc>;

template <std::input_iterator InputIt, typename Alloc>
unordered_set(InputIt, InputIt, typename unordered_set<int>::size_type, Alloc)
    -> unordered_set<typename std::iterator_traits<InputIt>::value_type,
                     all::hash<typename std::iterator_traits<InputIt>::value_type>,
                     std::equal_to<typename std::iterator_traits<InputIt>::value_type>, Alloc>;

template <std::input_iterator InputIt, typename Hash, typename Alloc>
unordered_set(InputIt, InputIt, typename unordered_set<int>::size_type, Hash, Alloc)
    -> unordered_set<typename std::iterator_traits<InputIt>::value_type, Hash,
                     std::equal_to<typename std::iterator_traits<InputIt>::value_type>, Alloc>;

template <typename Key, typename Alloc>
unordered_set(std::initializer_list<Key>, typename unordered_set<int>::size_type, Alloc)
    -> unordered_set<Key, all::hash<Key>, std::equal_to<Key>, Alloc>;

template <typename Key, typename Hash, typename Alloc>
unordered_set(std::initializer_list<Key>, typename unordered_set<int>::size_type, Hash, Alloc)
    -> unordered_set<Key, Hash, std::equal_to<Key>, Alloc>;

} // namespace all
