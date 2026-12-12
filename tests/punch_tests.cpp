#include "punch_aid.hpp"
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

    bool near(float a, float b, float tolerance = 0.01f) { return std::abs(a - b) <= tolerance; }

    // A zombie `distance` units out at absolute yaw `yaw` (degrees), `dz` above the player.
    nav::Vec3 at(nav::Vec3 player, float yaw, float distance, float dz = 0)
    {
        const float a = yaw / 57.2957795f;
        return player + nav::Vec3{distance * std::cos(a), distance * std::sin(a), dz};
    }

    void vanilla_yaw()
    {
        check(near(punch::vanilla_yaw(1, 0), 0.0573f, 0.01f), "+X is about 0 (y nudged to 0.001)");
        check(near(punch::vanilla_yaw(0, 1), 90), "+Y is 90");
        check(near(punch::vanilla_yaw(0, -1), -90), "-Y is -90");
        check(near(punch::vanilla_yaw(-1, 1), 135), "-X+Y is 135");
        check(near(punch::vanilla_yaw(-1, -1), -135), "-X-Y is -135");
        check(punch::vanilla_yaw(-1, 0.0001f) > 179 && punch::vanilla_yaw(-1, 0.0001f) <= 180, "just above -X is near +180");
        check(punch::vanilla_yaw(-1, -0.01f) < -179, "just below -X is near -180");
        check(punch::vanilla_yaw(0, 0) == 0, "zero vector is 0");
    }

    void cone_and_ranges()
    {
        const nav::Vec3 p{100, 200, 50};
        using R = punch::Result;
        check(punch::check(p, 0, at(p, 0, 40), punch::upgraded).result == R::full, "straight ahead at 40 is full");
        check(punch::check(p, 0, at(p, 0, 63.9f), punch::upgraded).result == R::full, "63.9 is full");
        check(punch::check(p, 0, at(p, 0, 64.5f), punch::upgraded).result == R::half, "64.5 is half");
        check(punch::check(p, 0, at(p, 0, 99.5f), punch::upgraded).result == R::half, "99.5 is half");
        check(punch::check(p, 0, at(p, 0, 100.5f), punch::upgraded).result == R::out_of_range, "100.5 is out");
        check(punch::check(p, 0, at(p, 0, 85), punch::air).result == R::full, "air: 85 is full");
        check(punch::check(p, 0, at(p, 0, 91), punch::air).result == R::half, "air: 91 is half");
        check(punch::check(p, 0, at(p, 34, 50), punch::base).result == R::full, "34 deg is in");
        check(punch::check(p, 0, at(p, -34, 50), punch::base).result == R::full, "-34 deg is in");
        check(punch::check(p, 0, at(p, 36, 50), punch::base).result == R::out_of_angle, "36 deg is out");
        // A zombie touching your side: 30 units out, 45 degrees off.
        check(punch::check(p, 0, at(p, 45, 30), punch::base).result == R::out_of_angle, "side contact misses");
        // Height: 80 flat, 70 up is 106 in 3D.
        const auto h = punch::check(p, 0, at(p, 0, 80, 70), punch::base);
        check(h.result == R::height, "height pushes past 100");
        check(near(h.flat, 80, 0.05f) && near(h.distance, 106.3f, 0.1f), "height distances");
        // 50 flat, 40 up is 64.03: half damage even though it is 50 on the flat.
        check(punch::check(p, 0, at(p, 0, 50, 40), punch::base).result == R::half, "height lowers to half");
    }

    void seam()
    {
        const nav::Vec3 p{0, 0, 0};
        using R = punch::Result;
        // Facing 170: a zombie at 185 (-175) is 15 deg to the left but vanilla's diff is 345.
        const auto c = punch::check(p, 170, at(p, -175, 50), punch::upgraded);
        check(c.result == R::seam, "across the seam misses");
        check(near(c.off, 15, 0.05f), "seam miss is 15 deg off");
        check(punch::check(p, 170, at(p, 160, 50), punch::upgraded).result == R::full, "same side of the seam hits");
        check(punch::check(p, -170, at(p, 175, 50), punch::upgraded).result == R::seam, "mirror: facing -170");
        check(punch::check(p, 10, at(p, -10, 50), punch::upgraded).result == R::full, "no seam at yaw 0");
        float from = 0, to = 0;
        check(punch::seam_gap(170, from, to) && near(from, 10) && near(to, 35), "gap facing 170 is offsets 10..35");
        check(punch::seam_gap(-160, from, to) && near(from, -35) && near(to, -20), "gap facing -160 is offsets -35..-20");
        check(punch::seam_gap(180, from, to) && near(from, 0) && near(to, 35), "facing 180 loses half");
        check(!punch::seam_gap(140, from, to), "facing 140 keeps the whole cone");
        check(!punch::seam_gap(-145, from, to), "facing -145 keeps the whole cone");
    }

    void damage()
    {
        check(punch::damage(punch::base, true) == 2250 && punch::damage(punch::base, false) == 1125, "base damage");
        check(punch::damage(punch::upgraded, true) == 11275 && punch::damage(punch::upgraded, false) == 5637, "upgraded damage");
        check(punch::damage(punch::lightning, false) == 5637, "elements use the upgraded damage");
    }
} // namespace

int main()
{
    vanilla_yaw();
    cone_and_ranges();
    seam();
    damage();
    if (failures)
    {
        std::printf("punch_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("punch_tests: all passed\n");
    return 0;
}
