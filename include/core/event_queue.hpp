#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    /**
     * Fixed-capacity queue for one event type (see ARCHITECTURE.md, "Events").
     *
     * Systems push events during a tick; consumers read them at fixed points in the
     * tick order with range-for; clear() at the end of the tick. No callbacks, no
     * allocation. Pushing into a full queue drops the event, counts it, and logs a
     * warning once per tick.
     *
     * E must be default-constructible (events are small plain structs).
     */
    template <typename E, std::size_t Capacity> class EventQueue
    {
            static_assert(Capacity > 0, "EventQueue capacity must be positive");

        public:

            bool push(const E& event)
            {
                if (!reserveSlot()) return false;
                events[count++] = event;
                return true;
            }

            template <typename... Args> bool emplace(Args&&... args)
            {
                if (!reserveSlot()) return false;
                events[count++] = E{std::forward<Args>(args)...};
                return true;
            }

            const E* begin() const
            {
                return events.data();
            }

            const E* end() const
            {
                return events.data() + count;
            }

            const E& operator[](std::size_t i) const
            {
                return events[i];
            }

            std::size_t size() const
            {
                return count;
            }

            bool empty() const
            {
                return count == 0;
            }

            static constexpr std::size_t capacity()
            {
                return Capacity;
            }

            // Events dropped because the queue was full, since construction
            std::uint64_t dropped() const
            {
                return total_dropped;
            }

            // End of tick: forget this tick's events
            void clear()
            {
                count = 0;
                dropped_this_tick = 0;
            }

        private:

            bool reserveSlot()
            {
                if (count < Capacity) return true;
                ++total_dropped;
                if (dropped_this_tick++ == 0)
                {
                    LOG_WARN("EventQueue full (capacity " << Capacity << "): dropping events this tick");
                }
                return false;
            }

            std::array<E, Capacity> events{};
            std::size_t count = 0;
            std::size_t dropped_this_tick = 0;
            std::uint64_t total_dropped = 0;
    };
} // namespace ns_2f2d
