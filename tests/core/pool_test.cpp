#include <gtest/gtest.h>

#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/pool.hpp"

using ns_2f2d::Handle;
using ns_2f2d::Pool;

namespace
{
    struct ActorTag
    {
    };
    struct ProjectileTag
    {
    };

    struct Actor
    {
            std::string name;
            int hp = 0;

            Actor(std::string n, int h) : name(std::move(n)), hp(h) {}
    };

    using ActorHandle = Handle<ActorTag>;
    using ProjectileHandle = Handle<ProjectileTag>;

    // Handles from different pools are different types and never convert
    static_assert(!std::is_convertible_v<ActorHandle, ProjectileHandle>);
    static_assert(!std::is_constructible_v<ProjectileHandle, ActorHandle>);
    static_assert(!ActorHandle{}.valid());
} // namespace

TEST(PoolTest, CreateGetAndDestroy)
{
    Pool<Actor, 4, ActorTag> pool;
    EXPECT_TRUE(pool.empty());
    EXPECT_EQ((Pool<Actor, 4, ActorTag>::capacity()), 4);

    const ActorHandle hero = pool.create("hero", 100);
    ASSERT_TRUE(hero.valid());
    EXPECT_EQ(pool.size(), 1);
    ASSERT_NE(pool.get(hero), nullptr);
    EXPECT_EQ(pool.get(hero)->name, "hero");
    EXPECT_EQ(pool.get(hero)->hp, 100);

    pool.get(hero)->hp -= 30;
    EXPECT_EQ(pool.get(hero)->hp, 70);

    EXPECT_TRUE(pool.destroy(hero));
    EXPECT_EQ(pool.size(), 0);
    EXPECT_FALSE(pool.alive(hero));
    EXPECT_EQ(pool.get(hero), nullptr);
    EXPECT_FALSE(pool.destroy(hero)); // double destroy is harmless
}

TEST(PoolTest, StaleHandlesNeverResolveToNewObject)
{
    Pool<Actor, 1, ActorTag> pool;
    const ActorHandle first = pool.create("first", 1);
    ASSERT_TRUE(pool.destroy(first));

    const ActorHandle second = pool.create("second", 2);
    ASSERT_TRUE(second.valid());
    EXPECT_EQ(second.index, first.index); // slot reused
    EXPECT_NE(second, first);             // but a new generation
    EXPECT_EQ(pool.get(first), nullptr);
    ASSERT_NE(pool.get(second), nullptr);
    EXPECT_EQ(pool.get(second)->name, "second");

    EXPECT_EQ((pool.get(ActorHandle{})), nullptr);
    EXPECT_EQ(pool.get(ActorHandle{99, 1}), nullptr); // out of range
}

TEST(PoolTest, RefusesCreationWhenFull)
{
    Pool<int, 3> pool;
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(pool.create(i).valid());
    EXPECT_TRUE(pool.full());

    const auto overflow = pool.create(42);
    EXPECT_FALSE(overflow.valid());
    EXPECT_EQ(pool.size(), 3);
}

TEST(PoolTest, ForEachVisitsLiveObjectsInSlotOrder)
{
    Pool<int, 5> pool;
    std::vector<Pool<int, 5>::HandleType> handles;
    handles.reserve(5);
    for (int i = 0; i < 5; ++i)
        handles.push_back(pool.create(i * 10));
    pool.destroy(handles[1]);
    pool.destroy(handles[3]);

    std::vector<int> visited;
    pool.forEach(
        [&](auto handle, int& value)
        {
            EXPECT_TRUE(pool.alive(handle));
            visited.push_back(value);
        });
    EXPECT_EQ(visited, (std::vector<int>{0, 20, 40}));

    // Destroying the visited object during iteration is allowed
    pool.forEach([&](auto handle, int&) { pool.destroy(handle); });
    EXPECT_TRUE(pool.empty());
}

TEST(PoolTest, ClearInvalidatesEveryHandle)
{
    Pool<int, 2> pool;
    const auto a = pool.create(1);
    const auto b = pool.create(2);
    pool.clear();
    EXPECT_TRUE(pool.empty());
    EXPECT_EQ(pool.get(a), nullptr);
    EXPECT_EQ(pool.get(b), nullptr);

    const auto c = pool.create(3);
    EXPECT_EQ(c.index, 0);
    EXPECT_NE(c, a);
    ASSERT_NE(pool.get(c), nullptr);
    EXPECT_EQ(*pool.get(c), 3);
}
