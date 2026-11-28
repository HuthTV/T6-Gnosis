#include "strafe_model.hpp"
#include "strafe_vectors.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace strafe;

void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::cerr << "strafe model check failed: " << what << "\n";
        std::exit(1);
    }
}

Input input(int msec, int forward, int right, bool ground, bool sprint = false)
{
    Input in{};
    in.msec = msec;
    in.forward = forward;
    in.right = right;
    in.ground = ground;
    in.sprint = sprint;
    return in;
}

int main()
{
    // Key offsets: W+A is 45 degrees left, sprinting W+A 33.5 degrees (side input 84 of 127).
    check(std::abs(key_offset(input(12, 127, -127, false)) - 45.0f) < 0.01f, "air W+A offset");
    check(std::abs(key_offset(input(12, 127, -127, true, true)) - 33.48f) < 0.05f, "sprint W+A offset");
    check(std::abs(key_offset(input(12, 0, 127, false)) + 90.0f) < 0.01f, "D only offset");
    // Wish speeds measured live: run 190, strafe only 152, sprint 285, air 190.
    check(std::abs(wish_speed(input(12, 127, 0, true)) - 190) < 0.01f, "run");
    check(std::abs(wish_speed(input(12, 0, -127, true)) - 152) < 0.01f, "strafe only");
    check(std::abs(wish_speed(input(12, 127, -127, true, true)) - 285) < 0.01f, "sprint");
    check(std::abs(wish_speed(input(12, 127, -127, false)) - 190) < 0.01f, "air");

    // Air strafing gains at 12 ms and gains nothing at 5 ms (accel 0.95 u/s per move is truncated away).
    const Velocity fast{285, 0};
    const Band b12 = band(fast, input(12, 127, -127, false));
    check(b12.gains && b12.best_speed > 285, "12 ms gains");
    const Velocity diagonal{200, 200};
    check(!band(diagonal, input(5, 127, -127, false)).gains, "5 ms gains nothing");
    check(band(diagonal, input(5, 127, -127, false)).ideal_gains, "5 ms gains without truncation");

    // Quality zones stay readable on the ground, where friction leaves only a sliver that still gains speed.
    for (const float speed : {150.0f, 285.0f, 320.0f})
    {
        const Band g = band({speed, 0}, input(12, 127, -127, true, true));
        const float zone = wrap(g.zone_high - g.zone_low), wide = wrap(g.wide_high - g.wide_low);
        std::cout << "ground sprint " << speed << ": 70% zone " << zone << " deg, 40% zone " << wide << " deg\n";
        check(zone >= 4.0f && wide > zone, "ground zone width");
    }
    const Band a12 = band(fast, input(12, 127, -127, false));
    std::cout << "air 285 at 12 ms: 70% zone " << wrap(a12.zone_high - a12.zone_low) << " deg\n";

    // Engine moves logged live: the model must reproduce them. Moves against walls are in the set and
    // cannot match, so the bar is a share, not every move.
    int air = 0, air_ok = 0, ground = 0, ground_ok = 0;
    for (const auto& m : logged_moves)
    {
        Input in = input(m.msec, m.forward, m.right, m.ground != 0, m.sprint != 0);
        in.ads = m.ads != 0;
        in.speed = static_cast<float>(m.speed);
        const Velocity v = step({m.vx, m.vy}, wish_yaw_for_view(m.yaw, in), in);
        const bool ok = v.x == m.post_x && v.y == m.post_y;
        if (m.ground)
        {
            ++ground;
            ground_ok += ok;
        }
        else
        {
            ++air;
            air_ok += ok;
        }
    }
    std::cout << "Logged moves reproduced: air " << air_ok << "/" << air << ", ground " << ground_ok << "/" << ground << "\n";
    // 2026-11-25: 299 of 360 air and 162 of 240 ground, the same as the Python model. The misses are wall moves.
    check(air_ok * 100 >= air * 80, "air moves reproduced");
    check(ground_ok * 100 >= ground * 60, "ground moves reproduced");

    // Grades: full gain is 100, half is 50, no possible gain and none lost is 100.
    check(grade(285, 315, 315) == 100 && grade(285, 300, 315) == 50 && grade(285, 285, 285) == 100, "grades");
    std::vector<Input> moves(40, input(12, 127, -127, false));
    check(ideal_speed(fast, moves) > 300, "ideal jump gains");
    std::cout << "Strafe model tests passed\n";
}
