#include "robot_aid.hpp"
#include <array>
#include <cmath>
#include <cstdio>

namespace
{
    int failures = 0;

    void check(bool good, const char* why)
    {
        if (!good)
        {
            ++failures;
            std::printf("FAIL: %s\n", why);
        }
    }
} // namespace

int main()
{
    robot::Player player;
    player.valid = true;
    const nav::Vec3 foot{1000, 2000, 300};
    player.origin = nav::Vec3{1000 + 1200, 2000, 300 - 900};
    check(!robot::counts(player, foot), "exactly 1500 away does not count (vanilla tests < 1500)");
    player.origin = nav::Vec3{1000 + 1199, 2000, 300 - 900};
    check(robot::counts(player, foot), "just inside the sphere counts");
    player.head = 1;
    check(!robot::counts(player, foot), "inside a robot head never counts");
    player.head = -1;
    player.valid = false;
    check(!robot::counts(player, foot), "a downed player never counts");

    check(robot::fresh(100, 300, 250) && !robot::fresh(100, 400, 250) && !robot::fresh(0, 10, 250) && !robot::fresh(500, 400, 250),
          "freshness window");
    for (int r = 0; r < robot::robot_count; ++r)
    {
        const auto steps = robot::planned(r);
        check(steps.first && steps.count > 4 && steps.count < robot::max_steps, "every real route has a recorded walk");
        bool alternate = true, any_reach = false;
        for (int i = 0; i < steps.count; ++i)
        {
            if (i > 0 && steps.first[i].foot == steps.first[i - 1].foot) alternate = false;
            any_reach = any_reach || steps.first[i].reaches;
        }
        check(alternate, "recorded big steps alternate feet");
        check(any_reach, "every route has steps a player can be inside");
        const auto spot = robot::at(steps.first[1]);
        check(robot::off_table(r, 1, spot) == 0, "a step on its recorded spot is 0 off");
        check(std::abs(robot::off_table(r, 1, nav::Vec3{spot.x + 3, spot.y + 4, spot.z}) - 5) < 0.01f, "off_table is the 3D distance");
        check(robot::off_table(r, steps.count, spot) < 0 && robot::off_table(r, -1, spot) < 0,
              "step numbers past the recording have no spot");
    }
    check(!robot::planned(3).first && robot::planned(3).count == 0, "the intro walk has no recorded steps");

    robot::View view;
    const std::uint64_t now = 1000;
    for (auto& r : view.robots)
        r.updated = now;
    view.robots[0].walking = view.robots[2].walking = true;
    auto active = robot::active(view, now);
    check(active[0] && !active[1] && active[2], "without a hatch every walking robot is active");
    view.robots[2].hatch = 0;
    active = robot::active(view, now);
    check(!active[0] && !active[1] && active[2], "the walking robot with the hatch is the only active one");
    view.robots[2].updated = 1;
    active = robot::active(view, now);
    check(active[0] && !active[2], "a stale robot is not active");

    // Zones: robot 0 walks route 0 with the hatch. Its first reaching steps are 8 and 9.
    {
        const std::uint64_t later = 100000;
        robot::View z;
        for (auto& r : z.robots)
            r.updated = later;
        auto& r = z.robots[0];
        r.walking = true;
        r.hatch = 0;
        z.robots[1].walking = true; // no hatch: not active while robot 0 has one
        const auto route = robot::planned(0);
        int first = -1, second = -1;
        for (int i = 0; i < route.count && second < 0; ++i)
            if (route.first[i].reaches) (first < 0 ? first : second) = i;
        check(first >= 0 && second > first, "route 0 has two reaching steps");
        std::array<robot::Zone, robot::max_zones> out{};
        int count = robot::zones(z, later, out);
        check(count == 2 && out[0].kind == robot::ZoneKind::next && out[1].kind == robot::ZoneKind::after,
              "a walk without steps yet: the next and the after zone");
        check(count == 2 && out[0].centre.x == route.first[first].x && out[1].centre.x == route.first[second].x,
              "the zones are the first two reaching steps");
        check(count == 2 && out[0].amount == 0, "the next step only builds up once it is the very next step");

        r.checked = first;
        z.steps[0][0] = robot::Step{0, first - 1, robot::at(route.first[first - 1]), {}, 0, false, later - 1875};
        count = robot::zones(z, later, out);
        check(count == 2 && std::abs(out[0].amount - 0.5f) < 0.01f, "half a step interval after the last step: half built");

        r.checked = first + 1;
        z.steps[0][1] = robot::Step{0, first, robot::at(route.first[first]), {}, 0, false, later - 750};
        count = robot::zones(z, later, out);
        check(count == 3 && out[0].kind == robot::ZoneKind::impact && out[0].centre.x == route.first[first].x,
              "a reaching step just checked is an impact, first");
        check(count == 3 && std::abs(out[0].amount - 0.5f) < 0.01f, "the impact fades over highlight_ms");
        check(count == 3 && out[1].kind == robot::ZoneKind::next && out[1].centre.x == route.first[second].x &&
                  std::abs(out[1].amount - 0.2f) < 0.01f,
              "then the next step, building from the last check");

        z.steps[0][1].updated = later - robot::highlight_ms - 1;
        count = robot::zones(z, later, out);
        check(count == 2 && out[0].kind == robot::ZoneKind::next, "an old impact is gone");
    }

    std::printf("Robot aid checks: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
