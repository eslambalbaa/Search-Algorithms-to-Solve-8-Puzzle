#pragma once

#include "../hash.hpp"
#include "../vector.hpp"

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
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

#if defined(__SSE2__)
#include <emmintrin.h>
#define ALL_SWISS_HAS_SSE2 1
#else
#define ALL_SWISS_HAS_SSE2 0
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ALL_SWISS_LIKELY(x) __builtin_expect(!!(x), 1)
#define ALL_SWISS_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define ALL_SWISS_ALWAYS_INLINE [[gnu::always_inline]] inline
#else
#define ALL_SWISS_LIKELY(x) (x)
#define ALL_SWISS_UNLIKELY(x) (x)
#define ALL_SWISS_ALWAYS_INLINE inline
#endif

namespace all::detail
{

enum class ctrl_t : std::int8_t
{
    kEmpty = -128,  // 0b10000000
    kDeleted = -2,  // 0b11111110
    kSentinel = -1, // 0b11111111
};

#if ALL_SWISS_HAS_SSE2
inline constexpr std::size_t kSwissGroupWidth = 16;

alignas(16) inline constexpr ctrl_t kEmptySwissGroup[32] = {
    ctrl_t::kSentinel, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty};

struct swiss_group
{
    using mask_type = std::uint32_t;
    __m128i ctrl;

    ALL_SWISS_ALWAYS_INLINE explicit swiss_group(const ctrl_t *p) noexcept
        : ctrl(_mm_loadu_si128(reinterpret_cast<const __m128i *>(p)))
    {
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_h2(std::uint8_t h2) const noexcept
    {
        return static_cast<mask_type>(_mm_movemask_epi8(_mm_cmpeq_epi8(ctrl, _mm_set1_epi8(static_cast<char>(h2)))));
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_empty() const noexcept
    {
        return static_cast<mask_type>(
            _mm_movemask_epi8(_mm_cmpeq_epi8(ctrl, _mm_set1_epi8(static_cast<char>(ctrl_t::kEmpty)))));
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_empty_or_deleted() const noexcept
    {
        return static_cast<mask_type>(
            _mm_movemask_epi8(_mm_cmpgt_epi8(_mm_set1_epi8(static_cast<char>(ctrl_t::kSentinel)), ctrl)));
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_full() const noexcept
    {
        return (~static_cast<mask_type>(_mm_movemask_epi8(ctrl))) & 0xFFFFU;
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE static std::size_t lowest_index(mask_type m) noexcept
    {
        return static_cast<std::size_t>(std::countr_zero(m));
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE static mask_type shift_mask_right(mask_type m, std::size_t rem) noexcept
    {
        return m >> rem;
    }
};
#else
inline constexpr std::size_t kSwissGroupWidth = 8;

alignas(8) inline constexpr ctrl_t kEmptySwissGroup[16] = {
    ctrl_t::kSentinel, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty,
    ctrl_t::kEmpty,    ctrl_t::kEmpty, ctrl_t::kEmpty, ctrl_t::kEmpty};

struct swiss_group
{
    using mask_type = std::uint64_t;
    std::uint64_t ctrl = 0;

    ALL_SWISS_ALWAYS_INLINE explicit swiss_group(const ctrl_t *p) noexcept
    {
        std::memcpy(&ctrl, p, 8);
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_h2(std::uint8_t h2) const noexcept
    {
        const std::uint64_t pattern = static_cast<std::uint64_t>(h2) * 0x0101010101010101ULL;
        const std::uint64_t x = ctrl ^ pattern;
        return (x - 0x0101010101010101ULL) & (~x) & 0x8080808080808080ULL;
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_empty() const noexcept
    {
        return ctrl & (~(ctrl << 1)) & 0x8080808080808080ULL;
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_empty_or_deleted() const noexcept
    {
        return ctrl & (~(ctrl << 7)) & 0x8080808080808080ULL;
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE mask_type match_full() const noexcept
    {
        return (~ctrl) & 0x8080808080808080ULL;
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE static std::size_t lowest_index(mask_type m) noexcept
    {
        return static_cast<std::size_t>(std::countr_zero(m) >> 3);
    }

    [[nodiscard]] ALL_SWISS_ALWAYS_INLINE static mask_type shift_mask_right(mask_type m, std::size_t rem) noexcept
    {
        return m >> (rem * 8);
    }
};
#endif

[[nodiscard]] ALL_SWISS_ALWAYS_INLINE std::uint8_t extract_h2(std::size_t hash) noexcept
{
    return static_cast<std::uint8_t>(hash & 0x7FU);
}

[[nodiscard]] ALL_SWISS_ALWAYS_INLINE std::size_t extract_h1(std::size_t hash) noexcept
{
    return hash >> 7;
}

template <typename Hash> [[nodiscard]] ALL_SWISS_ALWAYS_INLINE std::size_t mix_hash_if_needed(std::size_t h) noexcept
{
    if constexpr (has_avalanching_tag<Hash>)
    {
        return h;
    }
    else
    {
        return static_cast<std::size_t>(avalanche64(static_cast<std::uint64_t>(h)));
    }
}

template <typename T>
concept is_transparent_functor = requires { typename T::is_transparent; };

template <typename Policy, typename Allocator> class swiss_node_handle
{
    using alloc_traits = std::allocator_traits<Allocator>;
    using slot_type = typename Policy::slot_type;

  public:
    using key_type = typename Policy::key_type;
    using mapped_type = typename Policy::mapped_type;
    using value_type = typename Policy::value_type;
    using allocator_type = Allocator;

  private:
    struct storage_type
    {
        alignas(slot_type) std::byte bytes[sizeof(slot_type)];
    };

    slot_type *ptr_ = nullptr;
    std::optional<Allocator> alloc_{};

    using node_alloc_t = typename alloc_traits::template rebind_alloc<storage_type>;
    using node_alloc_traits = std::allocator_traits<node_alloc_t>;

    void destroy_and_deallocate() noexcept
    {
        if (ptr_ != nullptr)
        {
            Policy::destroy_node(*alloc_, ptr_);
            node_alloc_t na(*alloc_);
            node_alloc_traits::deallocate(na, reinterpret_cast<storage_type *>(ptr_), 1);
            ptr_ = nullptr;
            alloc_.reset();
        }
    }

    template <typename, typename, typename, typename> friend class swiss_table;

    swiss_node_handle(slot_type *p, const Allocator &a) noexcept : ptr_(p), alloc_(a)
    {
    }

  public:
    constexpr swiss_node_handle() noexcept = default;

    swiss_node_handle(swiss_node_handle &&other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)), alloc_(std::move(other.alloc_))
    {
        other.alloc_.reset();
    }

    swiss_node_handle(const swiss_node_handle &) = delete;
    swiss_node_handle &operator=(const swiss_node_handle &) = delete;

    swiss_node_handle &operator=(swiss_node_handle &&other) noexcept(
        alloc_traits::propagate_on_container_move_assignment::value || alloc_traits::is_always_equal::value)
    {
        if (this != &other)
        {
            destroy_and_deallocate();
            if (other.ptr_ != nullptr)
            {
                alloc_.emplace(std::move(*other.alloc_));
                ptr_ = std::exchange(other.ptr_, nullptr);
                other.alloc_.reset();
            }
        }
        return *this;
    }

    ~swiss_node_handle()
    {
        destroy_and_deallocate();
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return ptr_ == nullptr;
    }

    explicit operator bool() const noexcept
    {
        return ptr_ != nullptr;
    }

    [[nodiscard]] allocator_type get_allocator() const
    {
        return *alloc_;
    }

    [[nodiscard]] decltype(auto) key() const
    {
        return Policy::node_key(*ptr_);
    }

    template <typename P = Policy>
        requires(!std::same_as<typename P::mapped_type, void>)
    [[nodiscard]] typename P::mapped_type &mapped() const
    {
        return Policy::node_mapped(*ptr_);
    }

    template <typename P = Policy>
        requires std::same_as<typename P::mapped_type, void>
    [[nodiscard]] value_type &value() const
    {
        return Policy::node_key(*ptr_);
    }

    void swap(swiss_node_handle &other) noexcept(alloc_traits::propagate_on_container_swap::value ||
                                                 alloc_traits::is_always_equal::value)
    {
        using std::swap;
        swap(ptr_, other.ptr_);
        if constexpr (alloc_traits::propagate_on_container_swap::value)
        {
            swap(alloc_, other.alloc_);
        }
        else if (alloc_.has_value() != other.alloc_.has_value() ||
                 (alloc_.has_value() && !(*alloc_ == *other.alloc_)))
        {
            std::optional<Allocator> tmp;
            if (alloc_.has_value())
            {
                tmp.emplace(std::move(*alloc_));
            }
            alloc_.reset();
            if (other.alloc_.has_value())
            {
                alloc_.emplace(std::move(*other.alloc_));
            }
            other.alloc_.reset();
            if (tmp.has_value())
            {
                other.alloc_.emplace(std::move(*tmp));
            }
        }
    }

    friend void swap(swiss_node_handle &lhs, swiss_node_handle &rhs) noexcept(noexcept(lhs.swap(rhs)))
    {
        lhs.swap(rhs);
    }
};

template <typename Policy, typename Hash, typename KeyEqual, typename Allocator> class swiss_table
{
  public:
    using key_type = typename Policy::key_type;
    using mapped_type = typename Policy::mapped_type;
    using value_type = typename Policy::value_type;
    using slot_type = typename Policy::slot_type;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = KeyEqual;
    using allocator_type = Allocator;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = typename std::allocator_traits<Allocator>::pointer;
    using const_pointer = typename std::allocator_traits<Allocator>::const_pointer;
    using node_type = swiss_node_handle<Policy, Allocator>;

  private:
    using alloc_traits = std::allocator_traits<Allocator>;

    static constexpr std::size_t kBackingAlign =
        alignof(slot_type) > kSwissGroupWidth ? alignof(slot_type) : kSwissGroupWidth;

    struct alignas(kBackingAlign) backing_chunk
    {
        std::byte bytes[kBackingAlign];
    };

    using chunk_alloc_t = typename alloc_traits::template rebind_alloc<backing_chunk>;
    using chunk_alloc_traits = std::allocator_traits<chunk_alloc_t>;

    ctrl_t *ctrl_ = const_cast<ctrl_t *>(kEmptySwissGroup);
    slot_type *slots_ = nullptr;
    size_type size_ = 0;
    size_type capacity_ = 0;
    size_type growth_left_ = 0;
    float max_load_factor_ = 0.875f;
    [[no_unique_address]] Hash hash_{};
    [[no_unique_address]] KeyEqual eq_{};
    [[no_unique_address]] Allocator alloc_{};

    [[nodiscard]] static constexpr size_type align_up(size_type n, size_type a) noexcept
    {
        return (n + a - 1) & ~(a - 1);
    }

    [[nodiscard]] static constexpr size_type backing_bytes(size_type cap) noexcept
    {
        const size_type ctrl_bytes = align_up(cap + kSwissGroupWidth, alignof(slot_type));
        return ctrl_bytes + cap * sizeof(slot_type);
    }

    [[nodiscard]] static constexpr size_type backing_chunk_count(size_type cap) noexcept
    {
        return (backing_bytes(cap) + kBackingAlign - 1) / kBackingAlign;
    }

    [[nodiscard]] size_type max_capacity() const noexcept
    {
        const chunk_alloc_t ca(alloc_);
        const size_type max_chunks = chunk_alloc_traits::max_size(ca);
        const size_type max_bytes = max_chunks > ((std::numeric_limits<size_type>::max)() / kBackingAlign)
                                        ? (std::numeric_limits<size_type>::max)()
                                        : max_chunks * kBackingAlign;
        const size_type overhead = kSwissGroupWidth + alignof(slot_type) + kBackingAlign;
        if (max_bytes <= overhead)
        {
            return 0;
        }
        const size_type raw_cap = (max_bytes - overhead) / (sizeof(slot_type) + 1);
        const size_type max_pow2 = size_type{1} << (std::numeric_limits<size_type>::digits - 2);
        const size_type capped = (std::min)(raw_cap, max_pow2);
        return capped < kSwissGroupWidth ? 0 : std::bit_floor(capped);
    }

    [[nodiscard]] constexpr size_type compute_max_load(size_type cap) const noexcept
    {
        if (cap == 0)
        {
            return 0;
        }
        const double raw = static_cast<double>(cap) * static_cast<double>(max_load_factor_);
        size_type lim = static_cast<size_type>(raw);
        if (lim == 0)
        {
            lim = 1;
        }
        if (lim >= cap)
        {
            lim = cap - 1;
        }
        return lim;
    }

    [[nodiscard]] size_type normalize_capacity(size_type min_cap) const
    {
        if (min_cap == 0)
        {
            return 0;
        }
        const size_type limit = max_capacity();
        if (min_cap > limit)
        {
            throw std::length_error("all::swiss_table: requested capacity exceeds max_size()");
        }
        if (min_cap <= kSwissGroupWidth)
        {
            return kSwissGroupWidth;
        }
        return std::bit_ceil(min_cap);
    }

    [[nodiscard]] size_type min_cap_for_elements(size_type count) const
    {
        if (count == 0)
        {
            return 0;
        }
        if (count > max_size())
        {
            throw std::length_error("all::swiss_table: requested size exceeds max_size()");
        }
        const double needed = static_cast<double>(count) / static_cast<double>(max_load_factor_);
        const size_type limit = max_capacity();
        if (needed >= static_cast<double>(limit))
        {
            if (compute_max_load(limit) >= count)
            {
                return limit;
            }
            throw std::length_error("all::swiss_table: requested size exceeds max_size()");
        }
        size_type c = static_cast<size_type>(needed);
        if (static_cast<double>(c) * static_cast<double>(max_load_factor_) < static_cast<double>(count))
        {
            ++c;
        }
        if (c <= count)
        {
            c = count + 1;
        }
        return normalize_capacity(c);
    }

    void allocate_table(size_type cap)
    {
        chunk_alloc_t ca(alloc_);
        const size_type nchunks = backing_chunk_count(cap);
        backing_chunk *mem = chunk_alloc_traits::allocate(ca, nchunks);
        auto *raw = reinterpret_cast<std::byte *>(mem);
        ctrl_ = reinterpret_cast<ctrl_t *>(raw);
        const size_type ctrl_bytes = align_up(cap + kSwissGroupWidth, alignof(slot_type));
        slots_ = reinterpret_cast<slot_type *>(raw + ctrl_bytes);
        std::memset(ctrl_, static_cast<unsigned char>(ctrl_t::kEmpty), cap);
        std::memset(ctrl_ + cap, static_cast<unsigned char>(ctrl_t::kSentinel), kSwissGroupWidth);
        capacity_ = cap;
        size_ = 0;
        growth_left_ = compute_max_load(cap);
    }

    void deallocate_table() noexcept
    {
        if (capacity_ != 0)
        {
            chunk_alloc_t ca(alloc_);
            const size_type nchunks = backing_chunk_count(capacity_);
            chunk_alloc_traits::deallocate(ca, reinterpret_cast<backing_chunk *>(ctrl_), nchunks);
        }
        ctrl_ = const_cast<ctrl_t *>(kEmptySwissGroup);
        slots_ = nullptr;
        capacity_ = 0;
        size_ = 0;
        growth_left_ = 0;
    }

    void destroy_slots_in(ctrl_t *c, slot_type *s, size_type cap) noexcept
    {
        if constexpr (!Policy::is_trivially_destructible)
        {
            for (size_type base = 0; base < cap; base += kSwissGroupWidth)
            {
                auto full = swiss_group(c + base).match_full();
                while (full != 0)
                {
                    const size_type idx = base + swiss_group::lowest_index(full);
                    Policy::destroy(alloc_, s + idx);
                    full &= full - 1;
                }
            }
        }
    }

    void destroy_slots() noexcept
    {
        if (size_ == 0 || capacity_ == 0)
        {
            return;
        }
        destroy_slots_in(ctrl_, slots_, capacity_);
        size_ = 0;
    }

    template <typename K> [[nodiscard]] ALL_SWISS_ALWAYS_INLINE size_type compute_hash(const K &k) const
    {
        return mix_hash_if_needed<Hash>(static_cast<size_type>(hash_(k)));
    }

    struct find_result
    {
        size_type index;
        bool found;
    };

    template <typename K> [[nodiscard]] find_result find_slot(const K &k, size_type h) const
    {
        if (ALL_SWISS_UNLIKELY(capacity_ == 0))
        {
            return {0, false};
        }
        const std::uint8_t h2 = extract_h2(h);
        const size_type num_groups = capacity_ / kSwissGroupWidth;
        const size_type group_mask = num_groups - 1;
        size_type group = extract_h1(h) & group_mask;
        size_type step = 0;

        for (;;)
        {
            const size_type base = group * kSwissGroupWidth;
            const swiss_group g(ctrl_ + base);
            auto m = g.match_h2(h2);
            while (m != 0)
            {
                const size_type idx = base + swiss_group::lowest_index(m);
                if (ALL_SWISS_LIKELY(eq_(Policy::key(slots_[idx]), k)))
                {
                    return {idx, true};
                }
                m &= m - 1;
            }
            if (ALL_SWISS_LIKELY(g.match_empty() != 0))
            {
                return {capacity_, false};
            }
            ++step;
            group = (group + step) & group_mask;
        }
    }

    template <typename K> [[nodiscard]] size_type find_insert_slot(const K &k, size_type h, bool &already_exists) const
    {
        const std::uint8_t h2 = extract_h2(h);
        const size_type num_groups = capacity_ / kSwissGroupWidth;
        const size_type group_mask = num_groups - 1;
        size_type group = extract_h1(h) & group_mask;
        size_type step = 0;
        size_type first_deleted = capacity_;

        for (;;)
        {
            const size_type base = group * kSwissGroupWidth;
            const swiss_group g(ctrl_ + base);
            auto m = g.match_h2(h2);
            while (m != 0)
            {
                const size_type idx = base + swiss_group::lowest_index(m);
                if (ALL_SWISS_LIKELY(eq_(Policy::key(slots_[idx]), k)))
                {
                    already_exists = true;
                    return idx;
                }
                m &= m - 1;
            }
            if (first_deleted == capacity_)
            {
                const auto avail = g.match_empty_or_deleted();
                if (avail != 0)
                {
                    const size_type cand = base + swiss_group::lowest_index(avail);
                    if (ctrl_[cand] == ctrl_t::kEmpty)
                    {
                        already_exists = false;
                        return cand;
                    }
                    first_deleted = cand;
                }
            }
            const auto empty_m = g.match_empty();
            if (empty_m != 0)
            {
                already_exists = false;
                if (first_deleted != capacity_)
                {
                    return first_deleted;
                }
                return base + swiss_group::lowest_index(empty_m);
            }
            ++step;
            group = (group + step) & group_mask;
        }
    }

    [[nodiscard]] size_type find_empty_slot_for_rehash(size_type h) const noexcept
    {
        const size_type num_groups = capacity_ / kSwissGroupWidth;
        const size_type group_mask = num_groups - 1;
        size_type group = extract_h1(h) & group_mask;
        size_type step = 0;

        for (;;)
        {
            const size_type base = group * kSwissGroupWidth;
            const auto empty_m = swiss_group(ctrl_ + base).match_empty();
            if (empty_m != 0)
            {
                return base + swiss_group::lowest_index(empty_m);
            }
            ++step;
            group = (group + step) & group_mask;
        }
    }

    void rehash_impl(size_type new_cap)
    {
        if (new_cap == 0)
        {
            destroy_slots();
            deallocate_table();
            return;
        }

        ctrl_t *old_ctrl = ctrl_;
        slot_type *old_slots = slots_;
        const size_type old_cap = capacity_;
        const size_type old_size = size_;
        const size_type old_growth_left = growth_left_;

        allocate_table(new_cap);

        if (old_size > 0)
        {
            if constexpr (Policy::is_trivially_relocatable)
            {
                try
                {
                    for (size_type base = 0; base < old_cap; base += kSwissGroupWidth)
                    {
                        auto full = swiss_group(old_ctrl + base).match_full();
                        while (full != 0)
                        {
                            const size_type old_idx = base + swiss_group::lowest_index(full);
                            const size_type h = compute_hash(Policy::key(old_slots[old_idx]));
                            const size_type new_idx = find_empty_slot_for_rehash(h);
                            Policy::relocate(alloc_, slots_ + new_idx, old_slots + old_idx);
                            ctrl_[new_idx] = static_cast<ctrl_t>(extract_h2(h));
                            ++size_;
                            --growth_left_;
                            full &= full - 1;
                        }
                    }
                }
                catch (...)
                {
                    // For trivially relocatable types, relocate only bit-copied into slots_,
                    // so old_slots still holds all live elements. Do NOT destroy slots_!
                    deallocate_table();
                    ctrl_ = old_ctrl;
                    slots_ = old_slots;
                    capacity_ = old_cap;
                    size_ = old_size;
                    growth_left_ = old_growth_left;
                    throw;
                }
            }
            else
            {
                try
                {
                    for (size_type base = 0; base < old_cap; base += kSwissGroupWidth)
                    {
                        auto full = swiss_group(old_ctrl + base).match_full();
                        while (full != 0)
                        {
                            const size_type old_idx = base + swiss_group::lowest_index(full);
                            const size_type h = compute_hash(Policy::key(old_slots[old_idx]));
                            const size_type new_idx = find_empty_slot_for_rehash(h);
                            Policy::move_construct(alloc_, slots_ + new_idx, old_slots + old_idx);
                            ctrl_[new_idx] = static_cast<ctrl_t>(extract_h2(h));
                            ++size_;
                            --growth_left_;
                            full &= full - 1;
                        }
                    }
                }
                catch (...)
                {
                    // Destroy newly constructed slots; old_slots was never destroyed so no double-destroy.
                    destroy_slots();
                    deallocate_table();
                    ctrl_ = old_ctrl;
                    slots_ = old_slots;
                    capacity_ = old_cap;
                    size_ = old_size;
                    growth_left_ = old_growth_left;
                    throw;
                }
                destroy_slots_in(old_ctrl, old_slots, old_cap);
            }
        }

        if (old_cap != 0)
        {
            chunk_alloc_t ca(alloc_);
            chunk_alloc_traits::deallocate(ca, reinterpret_cast<backing_chunk *>(old_ctrl),
                                           backing_chunk_count(old_cap));
        }
    }

    void prepare_for_insert_growth()
    {
        if (capacity_ == 0)
        {
            allocate_table(kSwissGroupWidth);
            return;
        }
        // Drop tombstones in-place if load is <= 50%, otherwise double capacity.
        if (size_ <= capacity_ / 2)
        {
            rehash_impl(capacity_);
            return;
        }
        if (capacity_ > max_capacity() / 2)
        {
            throw std::length_error("all::swiss_table: capacity overflow");
        }
        rehash_impl(capacity_ * 2);
    }

    void erase_slot(size_type idx) noexcept
    {
        Policy::destroy(alloc_, slots_ + idx);
        --size_;
        const size_type group_base = idx & ~(kSwissGroupWidth - 1);
        if (swiss_group(ctrl_ + group_base).match_empty() != 0)
        {
            ctrl_[idx] = ctrl_t::kEmpty;
            ++growth_left_;
        }
        else
        {
            ctrl_[idx] = ctrl_t::kDeleted;
        }
    }

    template <bool IsConst> class basic_iterator
    {
      public:
        using iterator_category = std::forward_iterator_tag;
        using iterator_concept = std::forward_iterator_tag;
        using value_type = typename Policy::value_type;
        using difference_type = std::ptrdiff_t;
        using pointer = std::conditional_t<IsConst, const value_type *, value_type *>;
        using reference = std::conditional_t<IsConst, const value_type &, value_type &>;

      private:
        ctrl_t *ctrl_ = nullptr;
        slot_type *slot_ = nullptr;

        friend class swiss_table;
        friend class basic_iterator<!IsConst>;

        void skip_empty_or_deleted() noexcept
        {
            if (ctrl_ == nullptr)
            {
                return;
            }
            const auto addr = reinterpret_cast<std::uintptr_t>(ctrl_);
            const std::size_t rem = static_cast<std::size_t>(addr & (kSwissGroupWidth - 1));
            if (rem != 0)
            {
                const ctrl_t *aligned = ctrl_ - rem;
                const auto full = swiss_group::shift_mask_right(swiss_group(aligned).match_full(), rem);
                if (full != 0)
                {
                    const std::size_t step = swiss_group::lowest_index(full);
                    ctrl_ += step;
                    slot_ += step;
                    return;
                }
                const std::size_t advance = kSwissGroupWidth - rem;
                ctrl_ += advance;
                slot_ += advance;
            }

            for (;;)
            {
                if (*ctrl_ == ctrl_t::kSentinel)
                {
                    return;
                }
                const auto full = swiss_group(ctrl_).match_full();
                if (full != 0)
                {
                    const std::size_t step = swiss_group::lowest_index(full);
                    ctrl_ += step;
                    slot_ += step;
                    return;
                }
                ctrl_ += kSwissGroupWidth;
                slot_ += kSwissGroupWidth;
            }
        }

        basic_iterator(ctrl_t *c, slot_type *s, bool skip) noexcept : ctrl_(c), slot_(s)
        {
            if (skip)
            {
                skip_empty_or_deleted();
            }
        }

      public:
        constexpr basic_iterator() noexcept = default;

        template <bool OtherConst>
            requires(IsConst && !OtherConst)
        basic_iterator(const basic_iterator<OtherConst> &other) noexcept : ctrl_(other.ctrl_), slot_(other.slot_)
        {
        }

        [[nodiscard]] reference operator*() const noexcept
        {
            return Policy::element(*slot_);
        }

        [[nodiscard]] pointer operator->() const noexcept
        {
            return std::addressof(Policy::element(*slot_));
        }

        basic_iterator &operator++() noexcept
        {
            ++ctrl_;
            ++slot_;
            skip_empty_or_deleted();
            return *this;
        }

        basic_iterator operator++(int) noexcept
        {
            basic_iterator tmp = *this;
            ++(*this);
            return tmp;
        }

        [[nodiscard]] friend bool operator==(const basic_iterator &a, const basic_iterator &b) noexcept
        {
            return a.ctrl_ == b.ctrl_;
        }

        [[nodiscard]] friend bool operator!=(const basic_iterator &a, const basic_iterator &b) noexcept
        {
            return a.ctrl_ != b.ctrl_;
        }
    };

    template <bool IsConst> class basic_local_iterator
    {
      public:
        using iterator_category = std::forward_iterator_tag;
        using iterator_concept = std::forward_iterator_tag;
        using value_type = typename Policy::value_type;
        using difference_type = std::ptrdiff_t;
        using pointer = std::conditional_t<IsConst, const value_type *, value_type *>;
        using reference = std::conditional_t<IsConst, const value_type &, value_type &>;

      private:
        slot_type *slot_ = nullptr;
        friend class swiss_table;
        friend class basic_local_iterator<!IsConst>;

        explicit basic_local_iterator(slot_type *s) noexcept : slot_(s)
        {
        }

      public:
        constexpr basic_local_iterator() noexcept = default;

        template <bool OtherConst>
            requires(IsConst && !OtherConst)
        basic_local_iterator(const basic_local_iterator<OtherConst> &other) noexcept : slot_(other.slot_)
        {
        }

        [[nodiscard]] reference operator*() const noexcept
        {
            return Policy::element(*slot_);
        }

        [[nodiscard]] pointer operator->() const noexcept
        {
            return std::addressof(Policy::element(*slot_));
        }

        basic_local_iterator &operator++() noexcept
        {
            slot_ = nullptr;
            return *this;
        }

        basic_local_iterator operator++(int) noexcept
        {
            basic_local_iterator tmp = *this;
            slot_ = nullptr;
            return tmp;
        }

        [[nodiscard]] friend bool operator==(const basic_local_iterator &a, const basic_local_iterator &b) noexcept
        {
            return a.slot_ == b.slot_;
        }

        [[nodiscard]] friend bool operator!=(const basic_local_iterator &a, const basic_local_iterator &b) noexcept
        {
            return a.slot_ != b.slot_;
        }
    };

  public:
    using iterator = basic_iterator<false>;
    using const_iterator = basic_iterator<true>;
    using local_iterator = basic_local_iterator<false>;
    using const_local_iterator = basic_local_iterator<true>;

    struct insert_return_type
    {
        iterator position;
        bool inserted;
        node_type node;
    };

    swiss_table() = default;

    explicit swiss_table(size_type bucket_count, const Hash &hash = Hash(), const KeyEqual &equal = KeyEqual(),
                         const Allocator &alloc = Allocator())
        : hash_(hash), eq_(equal), alloc_(alloc)
    {
        if (bucket_count > 0)
        {
            allocate_table(normalize_capacity(bucket_count));
        }
    }

    explicit swiss_table(const Allocator &alloc) : alloc_(alloc)
    {
    }

    swiss_table(const swiss_table &other)
        : swiss_table(other, alloc_traits::select_on_container_copy_construction(other.alloc_))
    {
    }

    swiss_table(const swiss_table &other, const Allocator &alloc)
        : max_load_factor_(other.max_load_factor_), hash_(other.hash_), eq_(other.eq_), alloc_(alloc)
    {
        if (other.size_ > 0)
        {
            allocate_table(other.capacity_);
            try
            {
                for (size_type base = 0; base < other.capacity_; base += kSwissGroupWidth)
                {
                    auto full = swiss_group(other.ctrl_ + base).match_full();
                    while (full != 0)
                    {
                        const size_type idx = base + swiss_group::lowest_index(full);
                        Policy::copy_construct(alloc_, slots_ + idx, other.slots_ + idx);
                        ctrl_[idx] = other.ctrl_[idx];
                        ++size_;
                        --growth_left_;
                        full &= full - 1;
                    }
                }
            }
            catch (...)
            {
                destroy_slots();
                deallocate_table();
                throw;
            }
        }
    }

    swiss_table(swiss_table &&other) noexcept
        : ctrl_(std::exchange(other.ctrl_, const_cast<ctrl_t *>(kEmptySwissGroup))),
          slots_(std::exchange(other.slots_, nullptr)), size_(std::exchange(other.size_, 0)),
          capacity_(std::exchange(other.capacity_, 0)), growth_left_(std::exchange(other.growth_left_, 0)),
          max_load_factor_(other.max_load_factor_), hash_(std::move(other.hash_)), eq_(std::move(other.eq_)),
          alloc_(std::move(other.alloc_))
    {
    }

    swiss_table(swiss_table &&other, const Allocator &alloc)
        : max_load_factor_(other.max_load_factor_), hash_(std::move(other.hash_)), eq_(std::move(other.eq_)),
          alloc_(alloc)
    {
        if constexpr (alloc_traits::is_always_equal::value)
        {
            ctrl_ = std::exchange(other.ctrl_, const_cast<ctrl_t *>(kEmptySwissGroup));
            slots_ = std::exchange(other.slots_, nullptr);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
            growth_left_ = std::exchange(other.growth_left_, 0);
        }
        else if (alloc_ == other.alloc_)
        {
            ctrl_ = std::exchange(other.ctrl_, const_cast<ctrl_t *>(kEmptySwissGroup));
            slots_ = std::exchange(other.slots_, nullptr);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
            growth_left_ = std::exchange(other.growth_left_, 0);
        }
        else if (other.size_ > 0)
        {
            allocate_table(min_cap_for_elements(other.size_));
            try
            {
                for (size_type base = 0; base < other.capacity_; base += kSwissGroupWidth)
                {
                    auto full = swiss_group(other.ctrl_ + base).match_full();
                    while (full != 0)
                    {
                        const size_type old_idx = base + swiss_group::lowest_index(full);
                        const size_type h = compute_hash(Policy::key(other.slots_[old_idx]));
                        const size_type new_idx = find_empty_slot_for_rehash(h);
                        Policy::move_construct(alloc_, slots_ + new_idx, other.slots_ + old_idx);
                        ctrl_[new_idx] = static_cast<ctrl_t>(extract_h2(h));
                        ++size_;
                        --growth_left_;
                        full &= full - 1;
                    }
                }
            }
            catch (...)
            {
                destroy_slots();
                deallocate_table();
                throw;
            }
        }
    }

    ~swiss_table()
    {
        destroy_slots();
        deallocate_table();
    }

    swiss_table &operator=(const swiss_table &other)
    {
        if (this == &other)
        {
            return *this;
        }
        if constexpr (alloc_traits::propagate_on_container_copy_assignment::value)
        {
            if (alloc_ != other.alloc_)
            {
                destroy_slots();
                deallocate_table();
                alloc_ = other.alloc_;
            }
        }
        hash_ = other.hash_;
        eq_ = other.eq_;
        max_load_factor_ = other.max_load_factor_;
        clear();
        if (other.size_ > 0)
        {
            if (capacity_ < other.capacity_)
            {
                deallocate_table();
                allocate_table(other.capacity_);
            }
            for (size_type base = 0; base < other.capacity_; base += kSwissGroupWidth)
            {
                auto full = swiss_group(other.ctrl_ + base).match_full();
                while (full != 0)
                {
                    const size_type idx = base + swiss_group::lowest_index(full);
                    const size_type h = compute_hash(Policy::key(other.slots_[idx]));
                    const size_type dst = find_empty_slot_for_rehash(h);
                    Policy::copy_construct(alloc_, slots_ + dst, other.slots_ + idx);
                    ctrl_[dst] = static_cast<ctrl_t>(extract_h2(h));
                    ++size_;
                    --growth_left_;
                    full &= full - 1;
                }
            }
        }
        return *this;
    }

    swiss_table &operator=(swiss_table &&other) noexcept(alloc_traits::propagate_on_container_move_assignment::value ||
                                                         alloc_traits::is_always_equal::value)
    {
        if (this == &other)
        {
            return *this;
        }
        destroy_slots();
        if constexpr (alloc_traits::propagate_on_container_move_assignment::value)
        {
            deallocate_table();
            alloc_ = std::move(other.alloc_);
            ctrl_ = std::exchange(other.ctrl_, const_cast<ctrl_t *>(kEmptySwissGroup));
            slots_ = std::exchange(other.slots_, nullptr);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
            growth_left_ = std::exchange(other.growth_left_, 0);
            max_load_factor_ = other.max_load_factor_;
            hash_ = std::move(other.hash_);
            eq_ = std::move(other.eq_);
        }
        else if (alloc_traits::is_always_equal::value || alloc_ == other.alloc_)
        {
            deallocate_table();
            ctrl_ = std::exchange(other.ctrl_, const_cast<ctrl_t *>(kEmptySwissGroup));
            slots_ = std::exchange(other.slots_, nullptr);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
            growth_left_ = std::exchange(other.growth_left_, 0);
            max_load_factor_ = other.max_load_factor_;
            hash_ = std::move(other.hash_);
            eq_ = std::move(other.eq_);
        }
        else
        {
            max_load_factor_ = other.max_load_factor_;
            hash_ = std::move(other.hash_);
            eq_ = std::move(other.eq_);
            if (other.size_ == 0)
            {
                if (capacity_ != 0)
                {
                    std::memset(ctrl_, static_cast<unsigned char>(ctrl_t::kEmpty), capacity_);
                    growth_left_ = compute_max_load(capacity_);
                }
            }
            else if (other.size_ > 0)
            {
                const size_type min_cap = min_cap_for_elements(other.size_);
                if (capacity_ < min_cap)
                {
                    deallocate_table();
                    allocate_table(min_cap);
                }
                else
                {
                    std::memset(ctrl_, static_cast<unsigned char>(ctrl_t::kEmpty), capacity_);
                    growth_left_ = compute_max_load(capacity_);
                }
                for (size_type base = 0; base < other.capacity_; base += kSwissGroupWidth)
                {
                    auto full = swiss_group(other.ctrl_ + base).match_full();
                    while (full != 0)
                    {
                        const size_type old_idx = base + swiss_group::lowest_index(full);
                        const size_type h = compute_hash(Policy::key(other.slots_[old_idx]));
                        const size_type dst = find_empty_slot_for_rehash(h);
                        Policy::move_construct(alloc_, slots_ + dst, other.slots_ + old_idx);
                        ctrl_[dst] = static_cast<ctrl_t>(extract_h2(h));
                        ++size_;
                        --growth_left_;
                        full &= full - 1;
                    }
                }
            }
        }
        return *this;
    }

    [[nodiscard]] allocator_type get_allocator() const noexcept
    {
        return alloc_;
    }

    [[nodiscard]] iterator begin() noexcept
    {
        return iterator(ctrl_, slots_, true);
    }

    [[nodiscard]] const_iterator begin() const noexcept
    {
        return const_iterator(ctrl_, slots_, true);
    }

    [[nodiscard]] const_iterator cbegin() const noexcept
    {
        return const_iterator(ctrl_, slots_, true);
    }

    [[nodiscard]] iterator end() noexcept
    {
        return iterator(ctrl_ + capacity_, slots_ + capacity_, false);
    }

    [[nodiscard]] const_iterator end() const noexcept
    {
        return const_iterator(ctrl_ + capacity_, slots_ + capacity_, false);
    }

    [[nodiscard]] const_iterator cend() const noexcept
    {
        return const_iterator(ctrl_ + capacity_, slots_ + capacity_, false);
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return size_ == 0;
    }

    [[nodiscard]] size_type size() const noexcept
    {
        return size_;
    }

    [[nodiscard]] size_type max_size() const noexcept
    {
        return compute_max_load(max_capacity());
    }

    void clear() noexcept
    {
        if (capacity_ != 0)
        {
            destroy_slots();
            std::memset(ctrl_, static_cast<unsigned char>(ctrl_t::kEmpty), capacity_);
            growth_left_ = compute_max_load(capacity_);
        }
    }

    template <typename K, typename... Args> std::pair<iterator, bool> emplace_key_args(const K &k, Args &&...args)
    {
        const size_type h = compute_hash(k);
        if (capacity_ == 0)
        {
            allocate_table(kSwissGroupWidth);
        }
        bool exists = false;
        size_type idx = find_insert_slot(k, h, exists);
        if (exists)
        {
            return {iterator(ctrl_ + idx, slots_ + idx, false), false};
        }
        if (ALL_SWISS_UNLIKELY(ctrl_[idx] == ctrl_t::kEmpty && growth_left_ == 0))
        {
            alignas(slot_type) std::byte raw[sizeof(slot_type)];
            auto *tmp = reinterpret_cast<slot_type *>(raw);
            Policy::construct(alloc_, tmp, std::forward<Args>(args)...);
            try
            {
                prepare_for_insert_growth();
                idx = find_empty_slot_for_rehash(h);
                Policy::relocate(alloc_, slots_ + idx, tmp);
            }
            catch (...)
            {
                Policy::destroy(alloc_, tmp);
                throw;
            }
            ctrl_[idx] = static_cast<ctrl_t>(extract_h2(h));
            ++size_;
            --growth_left_;
            return {iterator(ctrl_ + idx, slots_ + idx, false), true};
        }
        const bool was_empty = (ctrl_[idx] == ctrl_t::kEmpty);
        Policy::construct(alloc_, slots_ + idx, std::forward<Args>(args)...);
        ctrl_[idx] = static_cast<ctrl_t>(extract_h2(h));
        ++size_;
        if (was_empty)
        {
            --growth_left_;
        }
        return {iterator(ctrl_ + idx, slots_ + idx, false), true};
    }

    template <typename... Args> std::pair<iterator, bool> emplace_generic(Args &&...args)
    {
        alignas(slot_type) std::byte raw[sizeof(slot_type)];
        auto *tmp = reinterpret_cast<slot_type *>(raw);
        Policy::construct(alloc_, tmp, std::forward<Args>(args)...);
        try
        {
            const key_type &k = Policy::key(*tmp);
            const size_type h = compute_hash(k);
            if (capacity_ == 0)
            {
                allocate_table(kSwissGroupWidth);
            }
            bool exists = false;
            size_type idx = find_insert_slot(k, h, exists);
            if (exists)
            {
                Policy::destroy(alloc_, tmp);
                return {iterator(ctrl_ + idx, slots_ + idx, false), false};
            }
            if (ctrl_[idx] == ctrl_t::kEmpty && growth_left_ == 0)
            {
                prepare_for_insert_growth();
                idx = find_empty_slot_for_rehash(h);
            }
            const bool was_empty = (ctrl_[idx] == ctrl_t::kEmpty);
            Policy::relocate(alloc_, slots_ + idx, tmp);
            ctrl_[idx] = static_cast<ctrl_t>(extract_h2(h));
            ++size_;
            if (was_empty)
            {
                --growth_left_;
            }
            return {iterator(ctrl_ + idx, slots_ + idx, false), true};
        }
        catch (...)
        {
            Policy::destroy(alloc_, tmp);
            throw;
        }
    }

    template <typename K> [[nodiscard]] iterator find(const K &k)
    {
        if (ALL_SWISS_UNLIKELY(size_ == 0))
        {
            return end();
        }
        const size_type h = compute_hash(k);
        const find_result res = find_slot(k, h);
        if (!res.found)
        {
            return end();
        }
        return iterator(ctrl_ + res.index, slots_ + res.index, false);
    }

    template <typename K> [[nodiscard]] const_iterator find(const K &k) const
    {
        if (ALL_SWISS_UNLIKELY(size_ == 0))
        {
            return end();
        }
        const size_type h = compute_hash(k);
        const find_result res = find_slot(k, h);
        if (!res.found)
        {
            return end();
        }
        return const_iterator(ctrl_ + res.index, slots_ + res.index, false);
    }

    template <typename K> [[nodiscard]] size_type count(const K &k) const
    {
        return find(k) != end() ? 1 : 0;
    }

    template <typename K> [[nodiscard]] bool contains(const K &k) const
    {
        return find(k) != end();
    }

    template <typename K> [[nodiscard]] std::pair<iterator, iterator> equal_range(const K &k)
    {
        iterator it = find(k);
        if (it == end())
        {
            return {it, it};
        }
        iterator next = it;
        ++next;
        return {it, next};
    }

    template <typename K> [[nodiscard]] std::pair<const_iterator, const_iterator> equal_range(const K &k) const
    {
        const_iterator it = find(k);
        if (it == end())
        {
            return {it, it};
        }
        const_iterator next = it;
        ++next;
        return {it, next};
    }

    iterator erase(const_iterator pos) noexcept
    {
        const size_type idx = static_cast<size_type>(pos.ctrl_ - ctrl_);
        iterator next(ctrl_ + idx + 1, slots_ + idx + 1, false);
        erase_slot(idx);
        next.skip_empty_or_deleted();
        return next;
    }

    iterator erase(iterator pos) noexcept
    {
        return erase(const_iterator(pos));
    }

    iterator erase(const_iterator first, const_iterator last) noexcept
    {
        while (first != last)
        {
            first = erase(first);
        }
        return iterator(first.ctrl_, first.slot_, false);
    }

    template <typename K> size_type erase_key(const K &k)
    {
        if (ALL_SWISS_UNLIKELY(size_ == 0))
        {
            return 0;
        }
        const size_type h = compute_hash(k);
        const find_result res = find_slot(k, h);
        if (!res.found)
        {
            return 0;
        }
        erase_slot(res.index);
        return 1;
    }

    node_type extract(const_iterator pos)
    {
        using storage_type = typename node_type::storage_type;
        using node_alloc_t = typename alloc_traits::template rebind_alloc<storage_type>;
        using node_alloc_traits = std::allocator_traits<node_alloc_t>;

        const size_type idx = static_cast<size_type>(pos.ctrl_ - ctrl_);
        node_alloc_t na(alloc_);
        storage_type *mem = node_alloc_traits::allocate(na, 1);
        auto *dst = reinterpret_cast<slot_type *>(mem);
        try
        {
            Policy::construct_node(alloc_, dst, slots_ + idx);
        }
        catch (...)
        {
            node_alloc_traits::deallocate(na, mem, 1);
            throw;
        }
        erase_slot(idx);
        return node_type(dst, alloc_);
    }

    template <typename K> node_type extract_key(const K &k)
    {
        const_iterator it = find(k);
        if (it == end())
        {
            return node_type{};
        }
        return extract(it);
    }

    insert_return_type insert(node_type &&nh)
    {
        if (nh.empty())
        {
            return {end(), false, node_type{}};
        }
        const key_type &k = Policy::node_key(*nh.ptr_);
        const size_type h = compute_hash(k);
        if (capacity_ == 0)
        {
            allocate_table(kSwissGroupWidth);
        }
        bool exists = false;
        size_type idx = find_insert_slot(k, h, exists);
        if (exists)
        {
            return {iterator(ctrl_ + idx, slots_ + idx, false), false, std::move(nh)};
        }
        if (ctrl_[idx] == ctrl_t::kEmpty && growth_left_ == 0)
        {
            prepare_for_insert_growth();
            idx = find_empty_slot_for_rehash(h);
        }
        const bool was_empty = (ctrl_[idx] == ctrl_t::kEmpty);
        Policy::construct_from_node(alloc_, slots_ + idx, nh.ptr_);
        ctrl_[idx] = static_cast<ctrl_t>(extract_h2(h));
        ++size_;
        if (was_empty)
        {
            --growth_left_;
        }
        nh.destroy_and_deallocate();
        return {iterator(ctrl_ + idx, slots_ + idx, false), true, node_type{}};
    }

    iterator insert(const_iterator, node_type &&nh)
    {
        return insert(std::move(nh)).position;
    }

    template <typename H2, typename E2> void merge(swiss_table<Policy, H2, E2, Allocator> &source)
    {
        if (static_cast<const void *>(this) == static_cast<const void *>(&source))
        {
            return;
        }
        for (auto it = source.begin(); it != source.end();)
        {
            auto cur = it++;
            const size_type idx = static_cast<size_type>(cur.ctrl_ - source.ctrl_);
            const key_type &k = Policy::key(source.slots_[idx]);
            if (!contains(k))
            {
                insert(source.extract(cur));
            }
        }
    }

    template <typename H2, typename E2> void merge(swiss_table<Policy, H2, E2, Allocator> &&source)
    {
        merge(source);
    }

    void swap(swiss_table &other) noexcept(alloc_traits::propagate_on_container_swap::value ||
                                           alloc_traits::is_always_equal::value)
    {
        using std::swap;
        swap(ctrl_, other.ctrl_);
        swap(slots_, other.slots_);
        swap(size_, other.size_);
        swap(capacity_, other.capacity_);
        swap(growth_left_, other.growth_left_);
        swap(max_load_factor_, other.max_load_factor_);
        swap(hash_, other.hash_);
        swap(eq_, other.eq_);
        if constexpr (alloc_traits::propagate_on_container_swap::value)
        {
            swap(alloc_, other.alloc_);
        }
    }

    [[nodiscard]] size_type bucket_count() const noexcept
    {
        return capacity_;
    }

    [[nodiscard]] size_type max_bucket_count() const noexcept
    {
        return max_capacity();
    }

    [[nodiscard]] size_type bucket_size(size_type n) const noexcept
    {
        if (n >= capacity_)
        {
            return 0;
        }
        return static_cast<std::int8_t>(ctrl_[n]) >= 0 ? 1 : 0;
    }

    [[nodiscard]] size_type bucket(const key_type &k) const
    {
        if (capacity_ == 0)
        {
            return 0;
        }
        const size_type h = compute_hash(k);
        const find_result res = find_slot(k, h);
        if (res.found)
        {
            return res.index;
        }
        return (extract_h1(h) & ((capacity_ / kSwissGroupWidth) - 1)) * kSwissGroupWidth;
    }

    [[nodiscard]] local_iterator begin(size_type n) noexcept
    {
        return bucket_size(n) != 0 ? local_iterator(slots_ + n) : local_iterator(nullptr);
    }

    [[nodiscard]] const_local_iterator begin(size_type n) const noexcept
    {
        return bucket_size(n) != 0 ? const_local_iterator(slots_ + n) : const_local_iterator(nullptr);
    }

    [[nodiscard]] const_local_iterator cbegin(size_type n) const noexcept
    {
        return begin(n);
    }

    [[nodiscard]] local_iterator end(size_type) noexcept
    {
        return local_iterator(nullptr);
    }

    [[nodiscard]] const_local_iterator end(size_type) const noexcept
    {
        return const_local_iterator(nullptr);
    }

    [[nodiscard]] const_local_iterator cend(size_type) const noexcept
    {
        return const_local_iterator(nullptr);
    }

    [[nodiscard]] float load_factor() const noexcept
    {
        return capacity_ == 0 ? 0.0f : static_cast<float>(size_) / static_cast<float>(capacity_);
    }

    [[nodiscard]] float max_load_factor() const noexcept
    {
        return max_load_factor_;
    }

    void max_load_factor(float ml)
    {
        if (ml < 0.1f)
        {
            ml = 0.1f;
        }
        if (ml > 0.9375f)
        {
            ml = 0.9375f;
        }
        max_load_factor_ = ml;
        if (capacity_ > 0)
        {
            const size_type min_cap = min_cap_for_elements(size_);
            if (min_cap > capacity_)
            {
                rehash_impl(min_cap);
            }
            else
            {
                const size_type new_max = compute_max_load(capacity_);
                size_type empty_count = 0;
                for (size_type base = 0; base < capacity_; base += kSwissGroupWidth)
                {
                    empty_count += static_cast<size_type>(std::popcount(swiss_group(ctrl_ + base).match_empty()));
                }
                const size_type used_including_deleted = capacity_ - empty_count;
                growth_left_ = new_max > used_including_deleted ? (new_max - used_including_deleted) : 0;
            }
        }
    }

    void rehash(size_type count)
    {
        const size_type min_for_elems = min_cap_for_elements(size_);
        const size_type target = normalize_capacity((std::max)(count, min_for_elems));
        if (target > capacity_ || (count == 0 && size_ == 0 && capacity_ != 0))
        {
            rehash_impl(target);
        }
    }

    void reserve(size_type count)
    {
        const size_type target = min_cap_for_elements(count);
        if (target > capacity_)
        {
            rehash_impl(target);
        }
    }

    [[nodiscard]] hasher hash_function() const
    {
        return hash_;
    }

    [[nodiscard]] key_equal key_eq() const
    {
        return eq_;
    }

    template <typename, typename, typename, typename> friend class swiss_table;
};

} // namespace all::detail
