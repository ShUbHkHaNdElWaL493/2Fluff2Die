#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "core/handle.hpp"
#include "logger/logger.hpp"

namespace ns_2f2d
{
    /**
     * Fixed-capacity object pool with generational handles (see ARCHITECTURE.md,
     * "World, pools and handles"). All storage lives inside the pool: creating and
     * destroying objects never allocates.
     *
     *     struct ActorTag {};
     *     Pool<Actor, 32, ActorTag> actors;
     *     Handle<ActorTag> h = actors.create(args...);   // invalid handle if full
     *     if (Actor* a = actors.get(h)) { ... }          // nullptr once destroyed
     *
     * forEach visits live objects in slot order, so iteration is deterministic.
     * Destroying the visited object inside forEach is fine; creating objects is not.
     */
    template <typename T, std::uint32_t Capacity, typename Tag = T> class Pool
    {
            static_assert(Capacity > 0, "Pool capacity must be positive");
            static_assert(Capacity < 0xffffffffU, "Pool capacity too large");

        public:

            using HandleType = Handle<Tag>;

            Pool()
            {
                clear();
            }

            template <typename... Args> HandleType create(Args&&... args)
            {
                if (free_head == k_no_slot)
                {
                    LOG_WARN("Pool full (capacity " << Capacity << "): create() refused");
                    return HandleType{};
                }
                const std::uint32_t index = free_head;
                Slot& slot = slots[index];
                free_head = slot.next_free;
                slot.value.emplace(std::forward<Args>(args)...);
                ++count;
                return HandleType{index, slot.generation};
            }

            // Returns false if the handle was already stale or invalid
            bool destroy(HandleType handle)
            {
                if (!alive(handle)) return false;
                Slot& slot = slots[handle.index];
                slot.value.reset();
                // Generation 0 is reserved for invalid handles
                slot.generation = (slot.generation == 0xffffffffU) ? 1U : slot.generation + 1U;
                slot.next_free = free_head;
                free_head = handle.index;
                --count;
                return true;
            }

            bool alive(HandleType handle) const
            {
                return handle.valid() && handle.index < Capacity &&
                       slots[handle.index].generation == handle.generation && slots[handle.index].value.has_value();
            }

            T* get(HandleType handle)
            {
                if (!alive(handle)) return nullptr;
                auto& value = slots[handle.index].value;
                return value.has_value() ? &*value : nullptr;
            }

            const T* get(HandleType handle) const
            {
                if (!alive(handle)) return nullptr;
                auto& value = slots[handle.index].value;
                return value.has_value() ? &*value : nullptr;
            }

            // fn(HandleType, T&) for every live object, in slot order
            template <typename Fn> void forEach(Fn&& fn)
            {
                for (std::uint32_t i = 0; i < Capacity; ++i)
                {
                    auto& slot = slots[i];
                    if (slot.value.has_value()) fn(HandleType{i, slot.generation}, *slot.value);
                }
            }

            template <typename Fn> void forEach(Fn&& fn) const
            {
                for (std::uint32_t i = 0; i < Capacity; ++i)
                {
                    auto& slot = slots[i];
                    if (slot.value.has_value()) fn(HandleType{i, slot.generation}, *slot.value);
                }
            }

            // Destroys every object; all existing handles become stale
            void clear()
            {
                for (std::uint32_t i = 0; i < Capacity; ++i)
                {
                    Slot& slot = slots[i];
                    if (slot.value.has_value())
                    {
                        slot.value.reset();
                        slot.generation = (slot.generation == 0xffffffffU) ? 1U : slot.generation + 1U;
                    }
                    // Lowest index first, so a fresh pool fills slots 0, 1, 2, ...
                    slot.next_free = (i + 1 < Capacity) ? i + 1 : k_no_slot;
                }
                free_head = 0;
                count = 0;
            }

            std::uint32_t size() const
            {
                return count;
            }

            bool empty() const
            {
                return count == 0;
            }

            bool full() const
            {
                return count == Capacity;
            }

            static constexpr std::uint32_t capacity()
            {
                return Capacity;
            }

        private:

            static constexpr std::uint32_t k_no_slot = 0xffffffffU;

            struct Slot
            {
                    std::optional<T> value;
                    std::uint32_t generation = 1;
                    std::uint32_t next_free = k_no_slot;
            };

            std::array<Slot, Capacity> slots{};
            std::uint32_t free_head = 0;
            std::uint32_t count = 0;
    };
} // namespace ns_2f2d
