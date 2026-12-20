#pragma once

#include <cstdint>

namespace ns_2f2d
{
    /**
     * Generational handle into a Pool: a slot index plus the slot's generation when
     * the handle was made. Once the object is destroyed the slot's generation moves on,
     * so an old handle resolves to nothing instead of to whatever reuses the slot.
     *
     * Tag makes handles of different pools distinct types:
     *     struct ActorTag {};
     *     using ActorHandle = Handle<ActorTag>;
     * Generation 0 never appears in a pool, so a default handle is always invalid.
     */
    template <typename Tag> struct Handle
    {
            std::uint32_t index = 0;
            std::uint32_t generation = 0;

            constexpr bool valid() const
            {
                return generation != 0;
            }

            constexpr explicit operator bool() const
            {
                return valid();
            }

            friend constexpr bool operator==(const Handle& a, const Handle& b)
            {
                return a.index == b.index && a.generation == b.generation;
            }

            friend constexpr bool operator!=(const Handle& a, const Handle& b)
            {
                return !(a == b);
            }
    };
} // namespace ns_2f2d
