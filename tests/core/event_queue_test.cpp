#include <gtest/gtest.h>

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

TEST(EventQueueTest, KeepsPushOrderUntilCleared)
{
    EventQueue<DamageEvent, 8> queue;
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ((EventQueue<DamageEvent, 8>::capacity()), 8);

    EXPECT_TRUE(queue.push(DamageEvent{1, 5.0F}));
    EXPECT_TRUE(queue.emplace(2, 7.5F));
    EXPECT_EQ(queue.size(), 2);
    EXPECT_EQ(queue[1].target, 2);

    std::vector<int> targets;
    for (const DamageEvent& e : queue)
        targets.push_back(e.target);
    EXPECT_EQ(targets, (std::vector<int>{1, 2}));

    queue.clear();
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(queue.begin(), queue.end());
}

TEST(EventQueueTest, DropsAndCountsEventsPastCapacity)
{
    EventQueue<int, 2> queue;
    EXPECT_TRUE(queue.push(1));
    EXPECT_TRUE(queue.push(2));
    EXPECT_FALSE(queue.push(3));
    EXPECT_FALSE(queue.emplace(4));
    EXPECT_EQ(queue.size(), 2);
    EXPECT_EQ(queue.dropped(), 2);

    // The drop count survives clear(); the queue accepts events again
    queue.clear();
    EXPECT_TRUE(queue.push(5));
    EXPECT_EQ(queue.dropped(), 2);
}
