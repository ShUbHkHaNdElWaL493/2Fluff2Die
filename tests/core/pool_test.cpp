#include <doctest/doctest.h>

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

TEST_CASE("Pool create, get and destroy")
{
    Pool<Actor, 4, ActorTag> pool;
    CHECK(pool.empty());
    CHECK(Pool<Actor, 4, ActorTag>::capacity() == 4);

    const ActorHandle hero = pool.create("hero", 100);
    REQUIRE(hero.valid());
    CHECK(pool.size() == 1);
    REQUIRE(pool.get(hero) != nullptr);
    CHECK(pool.get(hero)->name == "hero");
    CHECK(pool.get(hero)->hp == 100);

    pool.get(hero)->hp -= 30;
    CHECK(pool.get(hero)->hp == 70);

    CHECK(pool.destroy(hero));
    CHECK(pool.size() == 0);
    CHECK_FALSE(pool.alive(hero));
    CHECK(pool.get(hero) == nullptr);
    CHECK_FALSE(pool.destroy(hero)); // double destroy is harmless
}

TEST_CASE("Pool stale handles never resolve to the slot's new object")
{
    Pool<Actor, 1, ActorTag> pool;
    const ActorHandle first = pool.create("first", 1);
    REQUIRE(pool.destroy(first));

    const ActorHandle second = pool.create("second", 2);
    REQUIRE(second.valid());
    CHECK(second.index == first.index); // slot reused
    CHECK(second != first);             // but a new generation
    CHECK(pool.get(first) == nullptr);
    REQUIRE(pool.get(second) != nullptr);
    CHECK(pool.get(second)->name == "second");

    CHECK(pool.get(ActorHandle{}) == nullptr);
    CHECK(pool.get(ActorHandle{99, 1}) == nullptr); // out of range
}

TEST_CASE("Pool refuses creation when full")
{
    Pool<int, 3> pool;
    for (int i = 0; i < 3; ++i)
        REQUIRE(pool.create(i).valid());
    CHECK(pool.full());

    const auto overflow = pool.create(42);
    CHECK_FALSE(overflow.valid());
    CHECK(pool.size() == 3);
}

TEST_CASE("Pool forEach visits live objects in slot order")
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
            CHECK(pool.alive(handle));
            visited.push_back(value);
        });
    CHECK(visited == std::vector<int>{0, 20, 40});

    // Destroying the visited object during iteration is allowed
    pool.forEach([&](auto handle, int&) { pool.destroy(handle); });
    CHECK(pool.empty());
}

TEST_CASE("Pool clear invalidates every handle")
{
    Pool<int, 2> pool;
    const auto a = pool.create(1);
    const auto b = pool.create(2);
    pool.clear();
    CHECK(pool.empty());
    CHECK(pool.get(a) == nullptr);
    CHECK(pool.get(b) == nullptr);

    const auto c = pool.create(3);
    CHECK(c.index == 0);
    CHECK(c != a);
    REQUIRE(pool.get(c) != nullptr);
    CHECK(*pool.get(c) == 3);
}
