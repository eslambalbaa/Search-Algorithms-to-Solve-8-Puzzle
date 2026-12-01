#pragma once

#include "detail/swiss_table.hpp"

#include <concepts>
#include <cstddef>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

namespace all
{

namespace detail
{

template <typename Key, typename T, typename Allocator> struct map_swiss_policy
{
    using key_type = Key;
    using mapped_type = T;
    using value_type = std::pair<const Key, T>;
    using mutable_value_type = std::pair<std::remove_const_t<Key>, T>;

    static constexpr bool is_trivially_relocatable =
        all::is_trivially_relocatable_v<std::remove_const_t<Key>> && all::is_trivially_relocatable_v<T>;
    static constexpr bool is_trivially_destructible = std::is_trivially_destructible_v<value_type>;

    union slot_type {
        value_type value;
        mutable_value_type mutable_value;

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
        return s.value.first;
    }

    [[nodiscard]] static std::remove_const_t<key_type> &node_key(slot_type &s) noexcept
    {
        return s.mutable_value.first;
    }

    [[nodiscard]] static mapped_type &node_mapped(slot_type &s) noexcept
    {
        return s.mutable_value.second;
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
        if constexpr (std::is_nothrow_move_constructible_v<std::remove_const_t<Key>> ||
                      !std::is_copy_constructible_v<std::remove_const_t<Key>>)
        {
            alloc_traits::construct(
                alloc, std::addressof(dst->value), std::piecewise_construct,
                std::forward_as_tuple(std::move(const_cast<std::remove_const_t<Key> &>(src->value.first))),
                std::forward_as_tuple(std::move_if_noexcept(src->value.second)));
        }
        else
        {
            alloc_traits::construct(alloc, std::addressof(dst->value), std::piecewise_construct,
                                    std::forward_as_tuple(src->value.first),
                                    std::forward_as_tuple(std::move_if_noexcept(src->value.second)));
        }
    }

    static void construct_node(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        if constexpr (std::is_nothrow_move_constructible_v<std::remove_const_t<Key>> ||
                      !std::is_copy_constructible_v<std::remove_const_t<Key>>)
        {
            alloc_traits::construct(alloc, std::addressof(dst->mutable_value),
                                    std::move(const_cast<std::remove_const_t<Key> &>(src->value.first)),
                                    std::move_if_noexcept(src->value.second));
        }
        else
        {
            alloc_traits::construct(alloc, std::addressof(dst->mutable_value), src->value.first,
                                    std::move_if_noexcept(src->value.second));
        }
    }

    static void destroy_node(Allocator &alloc, slot_type *s) noexcept
    {
        alloc_traits::destroy(alloc, std::addressof(s->mutable_value));
    }

    static void construct_from_node(Allocator &alloc, slot_type *dst, slot_type *src)
    {
        alloc_traits::construct(alloc, std::addressof(dst->value), std::piecewise_construct,
                                std::forward_as_tuple(std::move_if_noexcept(src->mutable_value.first)),
                                std::forward_as_tuple(std::move_if_noexcept(src->mutable_value.second)));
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

template <typename Key, typename T, typename Hash = all::hash<Key>, typename KeyEqual = std::equal_to<Key>,
          typename Allocator = std::allocator<std::pair<const Key, T>>>
class unordered_map
{
    using policy_type = detail::map_swiss_policy<Key, T, Allocator>;
    using table_type = detail::swiss_table<policy_type, Hash, KeyEqual, Allocator>;

    table_type table_;

    template <typename, typename, typename, typename, typename> friend class unordered_map;

  public:
    using key_type = Key;
    using mapped_type = T;
    using value_type = std::pair<const Key, T>;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = KeyEqual;
    using allocator_type = Allocator;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = typename std::allocator_traits<Allocator>::pointer;
    using const_pointer = typename std::allocator_traits<Allocator>::const_pointer;
    using iterator = typename table_type::iterator;
    using const_iterator = typename table_type::const_iterator;
    using local_iterator = typename table_type::local_iterator;
    using const_local_iterator = typename table_type::const_local_iterator;
    using node_type = typename table_type::node_type;
    using insert_return_type = typename table_type::insert_return_type;

  private:
    template <typename K, typename V> std::pair<iterator, bool> emplace_pair_args(K &&k, V &&v)
    {
        if constexpr (std::same_as<std::remove_cvref_t<K>, Key>)
        {
            return table_.emplace_key_args(k, std::forward<K>(k), std::forward<V>(v));
        }
        else
        {
            return table_.emplace_generic(std::forward<K>(k), std::forward<V>(v));
        }
    }

    template <typename P> std::pair<iterator, bool> emplace_single_arg(P &&p)
    {
        using Decayed = std::remove_cvref_t<P>;
        if constexpr (std::same_as<Decayed, value_type> || std::same_as<Decayed, std::pair<Key, T>>)
        {
            return table_.emplace_key_args(p.first, std::forward<P>(p));
        }
        else
        {
            return table_.emplace_generic(std::forward<P>(p));
        }
    }

  public:
    unordered_map() = default;

    explicit unordered_map(size_type bucket_count, const Hash &hash = Hash(), const key_equal &equal = key_equal(),
                           const Allocator &alloc = Allocator())
        : table_(bucket_count, hash, equal, alloc)
    {
    }

    unordered_map(size_type bucket_count, const Allocator &alloc)
        : unordered_map(bucket_count, Hash(), key_equal(), alloc)
    {
    }

    unordered_map(size_type bucket_count, const Hash &hash, const Allocator &alloc)
        : unordered_map(bucket_count, hash, key_equal(), alloc)
    {
    }

    explicit unordered_map(const Allocator &alloc) : table_(alloc)
    {
    }

    template <std::input_iterator InputIt>
    unordered_map(InputIt first, InputIt last, size_type bucket_count = 0, const Hash &hash = Hash(),
                  const key_equal &equal = key_equal(), const Allocator &alloc = Allocator())
        : table_(bucket_count, hash, equal, alloc)
    {
        insert(first, last);
    }

    template <std::input_iterator InputIt>
    unordered_map(InputIt first, InputIt last, size_type bucket_count, const Allocator &alloc)
        : unordered_map(first, last, bucket_count, Hash(), key_equal(), alloc)
    {
    }

    template <std::input_iterator InputIt>
    unordered_map(InputIt first, InputIt last, size_type bucket_count, const Hash &hash, const Allocator &alloc)
        : unordered_map(first, last, bucket_count, hash, key_equal(), alloc)
    {
    }

    unordered_map(const unordered_map &) = default;
    unordered_map(const unordered_map &other, const Allocator &alloc) : table_(other.table_, alloc)
    {
    }

    unordered_map(unordered_map &&) noexcept = default;
    unordered_map(unordered_map &&other, const Allocator &alloc) : table_(std::move(other.table_), alloc)
    {
    }

    unordered_map(std::initializer_list<value_type> init, size_type bucket_count = 0, const Hash &hash = Hash(),
                  const key_equal &equal = key_equal(), const Allocator &alloc = Allocator())
        : table_(bucket_count > init.size() ? bucket_count : init.size(), hash, equal, alloc)
    {
        insert(init);
    }

    unordered_map(std::initializer_list<value_type> init, size_type bucket_count, const Allocator &alloc)
        : unordered_map(init, bucket_count, Hash(), key_equal(), alloc)
    {
    }

    unordered_map(std::initializer_list<value_type> init, size_type bucket_count, const Hash &hash,
                  const Allocator &alloc)
        : unordered_map(init, bucket_count, hash, key_equal(), alloc)
    {
    }

    ~unordered_map() = default;

    unordered_map &operator=(const unordered_map &) = default;
    unordered_map &operator=(unordered_map &&) noexcept(
        std::allocator_traits<Allocator>::propagate_on_container_move_assignment::value ||
        std::allocator_traits<Allocator>::is_always_equal::value) = default;

    unordered_map &operator=(std::initializer_list<value_type> init)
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
        return table_.begin();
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
        return table_.end();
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
        return table_.emplace_key_args(value.first, value);
    }

    std::pair<iterator, bool> insert(value_type &&value)
    {
        return table_.emplace_key_args(value.first, std::move(value));
    }

    template <typename P>
        requires std::constructible_from<value_type, P &&>
    std::pair<iterator, bool> insert(P &&value)
    {
        return emplace(std::forward<P>(value));
    }

    iterator insert(const_iterator, const value_type &value)
    {
        return insert(value).first;
    }

    iterator insert(const_iterator, value_type &&value)
    {
        return insert(std::move(value)).first;
    }

    template <typename P>
        requires std::constructible_from<value_type, P &&>
    iterator insert(const_iterator, P &&value)
    {
        return emplace(std::forward<P>(value)).first;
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
        return table_.insert(std::move(nh));
    }

    iterator insert(const_iterator hint, node_type &&nh)
    {
        return table_.insert(hint, std::move(nh));
    }

    template <typename M> std::pair<iterator, bool> insert_or_assign(const Key &k, M &&obj)
    {
        auto res = table_.emplace_key_args(k, std::piecewise_construct, std::forward_as_tuple(k),
                                           std::forward_as_tuple(std::forward<M>(obj)));
        if (!res.second)
        {
            res.first->second = std::forward<M>(obj);
        }
        return res;
    }

    template <typename M> std::pair<iterator, bool> insert_or_assign(Key &&k, M &&obj)
    {
        auto res = table_.emplace_key_args(k, std::piecewise_construct, std::forward_as_tuple(std::move(k)),
                                           std::forward_as_tuple(std::forward<M>(obj)));
        if (!res.second)
        {
            res.first->second = std::forward<M>(obj);
        }
        return res;
    }

    template <typename M> iterator insert_or_assign(const_iterator, const Key &k, M &&obj)
    {
        return insert_or_assign(k, std::forward<M>(obj)).first;
    }

    template <typename M> iterator insert_or_assign(const_iterator, Key &&k, M &&obj)
    {
        return insert_or_assign(std::move(k), std::forward<M>(obj)).first;
    }

    template <typename... Args> std::pair<iterator, bool> emplace(Args &&...args)
    {
        if constexpr (sizeof...(Args) == 2)
        {
            return emplace_pair_args(std::forward<Args>(args)...);
        }
        else if constexpr (sizeof...(Args) == 1)
        {
            return emplace_single_arg(std::forward<Args>(args)...);
        }
        else
        {
            return table_.emplace_generic(std::forward<Args>(args)...);
        }
    }

    template <typename... Args> iterator emplace_hint(const_iterator, Args &&...args)
    {
        return emplace(std::forward<Args>(args)...).first;
    }

    template <typename... Args> std::pair<iterator, bool> try_emplace(const Key &k, Args &&...args)
    {
        return table_.emplace_key_args(k, std::piecewise_construct, std::forward_as_tuple(k),
                                       std::forward_as_tuple(std::forward<Args>(args)...));
    }

    template <typename... Args> std::pair<iterator, bool> try_emplace(Key &&k, Args &&...args)
    {
        return table_.emplace_key_args(k, std::piecewise_construct, std::forward_as_tuple(std::move(k)),
                                       std::forward_as_tuple(std::forward<Args>(args)...));
    }

    template <typename... Args> iterator try_emplace(const_iterator, const Key &k, Args &&...args)
    {
        return try_emplace(k, std::forward<Args>(args)...).first;
    }

    template <typename... Args> iterator try_emplace(const_iterator, Key &&k, Args &&...args)
    {
        return try_emplace(std::move(k), std::forward<Args>(args)...).first;
    }

    iterator erase(iterator pos) noexcept
    {
        return table_.erase(pos);
    }

    iterator erase(const_iterator pos) noexcept
    {
        return table_.erase(pos);
    }

    iterator erase(const_iterator first, const_iterator last) noexcept
    {
        return table_.erase(first, last);
    }

    size_type erase(const Key &key)
    {
        return table_.erase_key(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual> &&
                 !std::convertible_to<K &&, iterator> && !std::convertible_to<K &&, const_iterator>)
    size_type erase(K &&key)
    {
        return table_.erase_key(key);
    }

    void swap(unordered_map &other) noexcept(noexcept(table_.swap(other.table_)))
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
                 !std::convertible_to<K &&, iterator> && !std::convertible_to<K &&, const_iterator>)
    node_type extract(K &&key)
    {
        return table_.extract_key(key);
    }

    template <typename H2, typename E2> void merge(unordered_map<Key, T, H2, E2, Allocator> &source)
    {
        table_.merge(source.table_);
    }

    template <typename H2, typename E2> void merge(unordered_map<Key, T, H2, E2, Allocator> &&source)
    {
        table_.merge(std::move(source.table_));
    }

    [[nodiscard]] T &at(const Key &key)
    {
        iterator it = find(key);
        if (it == end())
        {
            throw std::out_of_range("all::unordered_map::at: key not found");
        }
        return it->second;
    }

    [[nodiscard]] const T &at(const Key &key) const
    {
        const_iterator it = find(key);
        if (it == end())
        {
            throw std::out_of_range("all::unordered_map::at: key not found");
        }
        return it->second;
    }

    T &operator[](const Key &key)
    {
        return try_emplace(key).first->second;
    }

    T &operator[](Key &&key)
    {
        return try_emplace(std::move(key)).first->second;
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
        return table_.find(key);
    }

    [[nodiscard]] const_iterator find(const Key &key) const
    {
        return table_.find(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] iterator find(const K &key)
    {
        return table_.find(key);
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
        return table_.equal_range(key);
    }

    [[nodiscard]] std::pair<const_iterator, const_iterator> equal_range(const Key &key) const
    {
        return table_.equal_range(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] std::pair<iterator, iterator> equal_range(const K &key)
    {
        return table_.equal_range(key);
    }

    template <typename K>
        requires(detail::is_transparent_functor<Hash> && detail::is_transparent_functor<KeyEqual>)
    [[nodiscard]] std::pair<const_iterator, const_iterator> equal_range(const K &key) const
    {
        return table_.equal_range(key);
    }

    [[nodiscard]] local_iterator begin(size_type n) noexcept
    {
        return table_.begin(n);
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
        return table_.end(n);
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

template <typename Key, typename T, typename Hash, typename KeyEqual, typename Alloc>
[[nodiscard]] bool operator==(const unordered_map<Key, T, Hash, KeyEqual, Alloc> &lhs,
                              const unordered_map<Key, T, Hash, KeyEqual, Alloc> &rhs)
{
    if (lhs.size() != rhs.size())
    {
        return false;
    }
    for (const auto &[k, v] : lhs)
    {
        auto it = rhs.find(k);
        if (it == rhs.end() || !(it->second == v))
        {
            return false;
        }
    }
    return true;
}

template <typename Key, typename T, typename Hash, typename KeyEqual, typename Alloc>
void swap(unordered_map<Key, T, Hash, KeyEqual, Alloc> &lhs,
          unordered_map<Key, T, Hash, KeyEqual, Alloc> &rhs) noexcept(noexcept(lhs.swap(rhs)))
{
    lhs.swap(rhs);
}

template <typename Key, typename T, typename Hash, typename KeyEqual, typename Alloc, typename Pred>
typename unordered_map<Key, T, Hash, KeyEqual, Alloc>::size_type erase_if(
    unordered_map<Key, T, Hash, KeyEqual, Alloc> &c, Pred pred)
{
    typename unordered_map<Key, T, Hash, KeyEqual, Alloc>::size_type erased = 0;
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

namespace detail
{

template <typename Iter>
using iter_key_t = std::remove_const_t<typename std::iterator_traits<Iter>::value_type::first_type>;

template <typename Iter> using iter_mapped_t = typename std::iterator_traits<Iter>::value_type::second_type;

template <typename Iter> using iter_to_alloc_t = std::pair<std::add_const_t<iter_key_t<Iter>>, iter_mapped_t<Iter>>;

} // namespace detail

template <std::input_iterator InputIt, typename Hash = all::hash<detail::iter_key_t<InputIt>>,
          typename Pred = std::equal_to<detail::iter_key_t<InputIt>>,
          typename Alloc = std::allocator<detail::iter_to_alloc_t<InputIt>>>
unordered_map(InputIt, InputIt, typename unordered_map<int, int>::size_type = 0, Hash = Hash(), Pred = Pred(),
              Alloc = Alloc())
    -> unordered_map<detail::iter_key_t<InputIt>, detail::iter_mapped_t<InputIt>, Hash, Pred, Alloc>;

template <typename Key, typename T, typename Hash = all::hash<Key>, typename Pred = std::equal_to<Key>,
          typename Alloc = std::allocator<std::pair<const Key, T>>>
unordered_map(std::initializer_list<std::pair<Key, T>>, typename unordered_map<int, int>::size_type = 0, Hash = Hash(),
              Pred = Pred(), Alloc = Alloc()) -> unordered_map<Key, T, Hash, Pred, Alloc>;

template <std::input_iterator InputIt, typename Alloc>
unordered_map(InputIt, InputIt, typename unordered_map<int, int>::size_type, Alloc)
    -> unordered_map<detail::iter_key_t<InputIt>, detail::iter_mapped_t<InputIt>,
                     all::hash<detail::iter_key_t<InputIt>>, std::equal_to<detail::iter_key_t<InputIt>>, Alloc>;

template <std::input_iterator InputIt, typename Hash, typename Alloc>
unordered_map(InputIt, InputIt, typename unordered_map<int, int>::size_type, Hash, Alloc)
    -> unordered_map<detail::iter_key_t<InputIt>, detail::iter_mapped_t<InputIt>, Hash,
                     std::equal_to<detail::iter_key_t<InputIt>>, Alloc>;

template <typename Key, typename T, typename Alloc>
unordered_map(std::initializer_list<std::pair<Key, T>>, typename unordered_map<int, int>::size_type, Alloc)
    -> unordered_map<Key, T, all::hash<Key>, std::equal_to<Key>, Alloc>;

template <typename Key, typename T, typename Hash, typename Alloc>
unordered_map(std::initializer_list<std::pair<Key, T>>, typename unordered_map<int, int>::size_type, Hash, Alloc)
    -> unordered_map<Key, T, Hash, std::equal_to<Key>, Alloc>;

} // namespace all
