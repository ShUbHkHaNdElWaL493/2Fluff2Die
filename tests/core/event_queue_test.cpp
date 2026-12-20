#include <doctest/doctest.h>

#include <vector>

#include "core/event_queue.hpp"

using ns_2f2d::EventQueue;

namespace
{
    struct DamageEvent
    {
            int target = 0;
            float amount = 0.0F;
    };
} // namespace

TEST_CASE("EventQueue keeps events in push order until cleared")
{
    EventQueue<DamageEvent, 8> queue;
    CHECK(queue.empty());
    CHECK(EventQueue<DamageEvent, 8>::capacity() == 8);

    CHECK(queue.push(DamageEvent{1, 5.0F}));
    CHECK(queue.emplace(2, 7.5F));
    CHECK(queue.size() == 2);
    CHECK(queue[1].target == 2);

    std::vector<int> targets;
    for (const DamageEvent& e : queue)
        targets.push_back(e.target);
    CHECK(targets == std::vector<int>{1, 2});

    queue.clear();
    CHECK(queue.empty());
    CHECK(queue.begin() == queue.end());
}

TEST_CASE("EventQueue drops and counts events past capacity")
{
    EventQueue<int, 2> queue;
    CHECK(queue.push(1));
    CHECK(queue.push(2));
    CHECK_FALSE(queue.push(3));
    CHECK_FALSE(queue.emplace(4));
    CHECK(queue.size() == 2);
    CHECK(queue.dropped() == 2);

    // The drop count survives clear(); the queue accepts events again
    queue.clear();
    CHECK(queue.push(5));
    CHECK(queue.dropped() == 2);
}
