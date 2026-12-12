// Gain rose (strafe::gain_rose): the speed change of one move per wish direction, with and without the per-axis
// truncation, and the com_maxfps band text of the frame length.
#include "strafe_model.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace strafe;

void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::cerr << "gain rose check failed: " << what << "\n";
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

// The rose of heading -h must be the rose of heading h mirrored about the view (offset o against -o).
void check_mirror(const Input& in, float heading, float speed, const char* what)
{
    const float a = heading / degrees;
    const Velocity v{truncate_axis(speed * std::cos(a)), truncate_axis(speed * std::sin(a))};
    const Velocity m{v.x, -v.y};
    const Rose r = gain_rose(v, in, 0, 360), mirrored = gain_rose(m, in, 0, 360);
    for (int i = 1; i < 360; ++i)
    {
        const int j = 360 - i; // offset -180 + i mirrors to 180 - i
        check(std::abs(r.offset(i) + mirrored.offset(j)) < 1e-4f, "mirror offsets");
        check(std::abs(r.gain[i] - mirrored.gain[j]) < 1e-3f, what);
        check(std::abs(r.ideal[i] - mirrored.ideal[j]) < 1e-3f, what);
    }
    check(std::abs(r.best_gain - mirrored.best_gain) < 1e-3f, what);
    check(std::abs(r.ideal_best_gain - mirrored.ideal_best_gain) < 1e-3f, what);
}

int main()
{
    // (1) 4 ms in the air from (201, 201): every axis gains under 1 u/s per move and is truncated away.
    for (const Input& in : {input(4, 127, -127, false), input(4, 0, 0, false)})
    {
        const Rose r = gain_rose({201, 201}, in, 45, 360);
        check(static_cast<int>(r.gain.size()) == 360 && static_cast<int>(r.ideal.size()) == 360, "360 directions");
        check(r.best_gain <= 0.0f, "4 ms diagonal: no direction gains after truncation");
        check(r.ideal_best_gain > 0.0f, "4 ms diagonal: gains before truncation");
        std::cout << "air 4 ms from (201, 201): best " << r.best_gain << ", untruncated best " << r.ideal_best_gain << "\n";
    }

    // (2) 8 ms in the air from (285, 0): some direction gains, the untruncated best is larger. The real gain is a
    // whole 1 u/s (x 285 to 286, y 0 to -1) in a window about 0.7 degrees wide near 48.9 degrees off +X, not the
    // +0.0017 of the plain perpendicular push (y 0 to -1 only) a whole-degree scan finds. It must not depend on
    // where the view points within a degree.
    const Rose axis8 = gain_rose({285, 0}, input(8, 127, -127, false), 0, 360);
    check(axis8.best_gain >= 0.99f, "8 ms along an axis gains a whole 1 u/s");
    for (const float view : {0.3f, 0.5f, -0.25f, 17.7f})
        check(std::abs(gain_rose({285, 0}, input(8, 127, -127, false), view, 360).best_gain - axis8.best_gain) < 0.01f,
              "best gain does not depend on the sub-degree view yaw");
    check(axis8.ideal_best_gain > axis8.best_gain, "untruncated best beats truncated best");
    for (int i = 0; i < 360; ++i)
        check(axis8.ideal[i] <= axis8.ideal_best_gain && axis8.gain[i] <= axis8.best_gain, "best is the maximum");
    std::cout << "air 8 ms from (285, 0): best " << axis8.best_gain << " at " << axis8.best_offset << " deg, untruncated best "
              << axis8.ideal_best_gain << " at " << axis8.ideal_best_offset << " deg\n";

    // The rose is relative to the view: turning the view by 90 degrees shifts it by 90 steps.
    const Rose turned = gain_rose({285, 0}, input(8, 127, -127, false), -90, 360);
    for (int i = 0; i < 360; ++i)
        check(std::abs(turned.gain[(i + 90) % 360] - axis8.gain[i]) < 1e-3f, "view-relative offsets");

    // No key held: the rose uses W alone (wish speed 190 on foot, 285 sprinting).
    const Input none = rose_input(input(8, 0, 0, true));
    check(none.forward == 127 && none.right == 0 && std::abs(wish_speed(none) - 190) < 0.01f, "no keys = W");
    check(rose_input(input(8, 40, -60, false)).forward == 127 && rose_input(input(8, 40, -60, false)).right == -127, "full press");

    // Each bin holds the best of its 64-sample grid. The rose skips the parts of the grid its bound rules out, so
    // compare with the full grid wherever the untruncated change at the bin centre is above -1 u/s, and the best of
    // the rose with a 0.005 degree scan.
    for (const Input& in : {input(8, 127, -127, false), input(4, 127, 127, false), input(1, 127, -127, false),
                            input(16, 127, -127, true, true), input(8, 127, 0, true), input(33, -127, 127, true)})
        for (const float heading : {0.0f, 22.0f, 45.0f, 101.0f})
            for (const float speed : {150.0f, 285.0f, 360.0f})
            {
                const float a = heading / degrees;
                const Velocity v{truncate_axis(speed * std::cos(a)), truncate_axis(speed * std::sin(a))};
                const float view = heading + 7.3f, now = v.speed();
                const Rose r = gain_rose(v, in, view, 360);
                const Input full = rose_input(in);
                for (int i = 0; i < 360; ++i)
                {
                    if (step(v, view + r.offset(i), full, false).speed() - now <= -1.0f) continue;
                    float most = step(v, view + r.offset(i), full).speed() - now;
                    for (int s = 0; s < 64; ++s)
                    {
                        const float offset = r.offset(i) + (static_cast<float>(2 * s + 1) / 128.0f - 0.5f);
                        most = std::max(most, step(v, view + offset, full).speed() - now);
                    }
                    check(std::abs(r.gain[i] - most) < 1e-3f, "bin value is the best of its grid");
                }
                float scan = -1e9f;
                for (int k = 0; k < 72000; ++k)
                    scan = std::max(scan, step(v, view - 180.0f + static_cast<float>(k) * 0.005f, full).speed() - now);
                check(r.best_gain >= scan - 0.01f, "best matches a fine scan");
            }

    // (3) Mirror symmetry: heading h and -h give mirrored roses.
    for (const float h : {0.0f, 22.0f, 45.0f, 67.0f, 135.0f})
    {
        check_mirror(input(8, 127, -127, false), h, 285, "air mirror");
        check_mirror(input(4, 127, 127, false), h, 300, "air 4 ms mirror");
        check_mirror(input(8, 127, -127, true, true), h, 250, "ground sprint mirror");
    }

    // Off-axis angle.
    check(off_axis(0) == 0 && off_axis(90) == 0 && off_axis(-180) == 0, "on axis");
    check(std::abs(off_axis(22) - 22) < 1e-4f && std::abs(off_axis(-112) - 22) < 1e-4f && std::abs(off_axis(135) - 45) < 1e-4f,
          "off axis");

    // (4) com_maxfps band text: k comes from floor(1000 / (k + 1)) + 1 to floor(1000 / k).
    check(maxfps_band(1) == "501-1000 or 0", "band 1 ms");
    check(maxfps_band(4) == "201-250", "band 4 ms");
    check(maxfps_band(6) == "143-166", "band 6 ms");
    check(maxfps_band(8) == "112-125", "band 8 ms");
    check(maxfps_band(16) == "59-62", "band 16 ms");
    check(maxfps_band(40) == "25", "band 40 ms");
    check(maxfps_band(48) == "none", "band 48 ms");
    check(maxfps_band(0) == "?", "band 0 ms");
    for (int k = 1; k <= 30; ++k)
        for (int fps = 1; fps <= 1000; ++fps)
            if (1000 / fps == k)
            {
                const std::string band = maxfps_band(k);
                check(band != "none", "every reachable length has a band");
            }

    std::cout << "gain rose tests passed\n";
    return 0;
}
