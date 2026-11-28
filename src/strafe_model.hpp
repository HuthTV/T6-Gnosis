#pragma once
#include <algorithm>
#include <cmath>

// Strafe trainer model: an independent re-implementation of how one player move changes the horizontal
// velocity (friction, acceleration toward the wish direction, then each axis truncated toward zero), from
// measured game rules, not engine code. Checked against live engine moves in research/strafe-probe (air moves
// exact on 97-99 %, open ground about 90 %). Walls and slopes are not modelled.
namespace strafe
{
    constexpr float stop_speed = 100.0f, friction = 5.5f, air_accel = 1.0f, ground_accel = 9.0f;
    constexpr float strafe_scale = 0.8f, back_scale = 0.7f, sprint_scale = 1.5f, ads_air_scale = 0.4f;
    constexpr float degrees = 57.2957795f;

    struct Velocity
    {
        float x = 0, y = 0;

        float speed() const { return std::sqrt(x * x + y * y); }
    };

    // One move's input: the command's movement keys and the player state that shapes the move.
    struct Input
    {
        int msec = 0;
        int forward = 0, right = 0; // usercmd axes, -127..127, right < 0 is left
        bool ground = false, sprint = false, ads = false;
        float speed = 190;      // player state speed
        float ground_scale = 1; // weapon or script speed scale on the ground (1 when unknown)

        bool moving() const { return forward != 0 || right != 0; }

        // A strafe: forward or back plus one side key (W+A, W+D, S+A, S+D). Only then does the trainer guide.
        bool strafing() const { return forward != 0 && right != 0; }
    };

    // Sprinting scales the side input to 84 of 127 (live, 2026-11-25).
    inline int effective_right(const Input& in) { return in.ground && in.sprint ? in.right * 84 / 127 : in.right; }

    // Wish direction relative to the view, degrees, positive = to the left.
    inline float key_offset(const Input& in)
    {
        return std::atan2(static_cast<float>(-effective_right(in)), static_cast<float>(in.forward)) * degrees;
    }

    inline float wish_speed(const Input& in)
    {
        const float f = static_cast<float>(std::abs(in.forward)), r = static_cast<float>(std::abs(effective_right(in)));
        if (!in.ground) return in.speed * std::max(f, r) / 127.0f * (in.ads ? ads_air_scale : 1.0f);
        if (in.sprint) return in.speed * sprint_scale * in.ground_scale * std::max(f, r) / 127.0f;
        const float fs = in.forward < 0 ? f * back_scale : f;
        return in.speed * in.ground_scale * std::max(fs, r * strafe_scale) / 127.0f;
    }

    inline Velocity apply_friction(Velocity v, float dt)
    {
        const float speed = v.speed();
        if (speed < 1.0f) return {};
        const float drop = std::max(speed, stop_speed) * friction * dt;
        const float scale = std::max(speed - drop, 0.0f) / speed;
        return {v.x * scale, v.y * scale};
    }

    inline float truncate_axis(float value) { return static_cast<float>(static_cast<int>(value)); }

    // The move with the wish direction at absolute yaw `wish_yaw` (degrees). Returns the velocity after truncation.
    inline Velocity step(Velocity v, float wish_yaw, const Input& in, bool truncate = true)
    {
        const float dt = static_cast<float>(in.msec) * 0.001f;
        if (in.ground) v = apply_friction(v, dt);
        if (in.moving())
        {
            const double a = wish_yaw / degrees;
            const float wx = static_cast<float>(std::cos(a)), wy = static_cast<float>(std::sin(a));
            const float wish = wish_speed(in);
            const float add = wish - (v.x * wx + v.y * wy);
            if (add > 0)
            {
                float accel = dt * (in.ground ? ground_accel : air_accel);
                accel = accel * std::max(wish, stop_speed);
                accel = std::min(accel, add);
                v.x += wx * accel;
                v.y += wy * accel;
            }
        }
        if (truncate) v = {truncate_axis(v.x), truncate_axis(v.y)};
        return v;
    }

    // The engine's own wish direction for the held keys and view yaw (raw forward/right, normalized).
    inline float wish_yaw_for_view(float view_yaw, const Input& in) { return view_yaw + key_offset(in); }

    inline float wrap(float a)
    {
        while (a > 180)
            a -= 360;
        while (a < -180)
            a += 360;
        return a;
    }

    // Where to aim. Angles are absolute wish yaws in degrees. `best` maximizes the speed after the move,
    // [low, high] is the run of directions around it that still gain speed. `gains` is false when no
    // direction gains (for example air moves of 5 ms or less), then only `best` (least loss) is meaningful.
    struct Band
    {
        bool gains = false, ideal_gains = false;
        float best = 0, low = 0, high = 0;
        float best_speed = 0, ideal_width = 0;
        float ideal_best_speed = 0;                          // best speed before truncation
        float ideal_best = 0, ideal_low = 0, ideal_high = 0; // smooth aim and gain range before truncation
        float baseline = 0;                                  // speed after the move with no keys (friction only), untruncated
        float zone_low = 0, zone_high = 0;                   // aims that reach 70 % of the best push (smooth, never empty)
        float wide_low = 0, wide_high = 0;                   // aims that reach 40 % of the best push
    };

    // Speed after the move with no movement keys (ground friction only), untruncated.
    inline float coast_speed(Velocity v, const Input& in)
    {
        Input coast = in;
        coast.forward = coast.right = 0;
        return step(v, 0, coast, false).speed();
    }

    inline Band band(Velocity v, const Input& in, float resolution = 0.1f, bool want_ideal = true)
    {
        Band out{};
        const float now = v.speed();
        const float heading = now > 0.5f ? std::atan2(v.y, v.x) * degrees : 0.0f;
        auto speed_at = [&](float offset) { return step(v, heading + offset, in).speed(); };
        // Coarse 1 degree scan, then refine around the best direction.
        float best_speed = -1, best_offset = 0;
        float ideal_low = 1e9f, ideal_high = -1e9f, ideal_best = -1, ideal_best_offset = 0;
        for (int i = 0; i < 360; ++i)
        {
            const float offset = -180.0f + static_cast<float>(i);
            const float s = speed_at(offset);
            if (s > best_speed)
            {
                best_speed = s;
                best_offset = offset;
            }
            const float raw = want_ideal ? step(v, heading + offset, in, false).speed() : 0.0f;
            if (raw > ideal_best)
            {
                ideal_best = raw;
                ideal_best_offset = offset;
            }
            if (want_ideal && raw > now + 0.01f)
            {
                ideal_low = std::min(ideal_low, offset);
                ideal_high = std::max(ideal_high, offset);
            }
        }
        const float center = best_offset;
        for (float offset = center - 1.0f; offset <= center + 1.0f; offset += resolution)
        {
            const float s = speed_at(offset);
            if (s > best_speed)
            {
                best_speed = s;
                best_offset = offset;
            }
        }
        if (want_ideal)
            for (float offset = ideal_best_offset - 1.0f; offset <= ideal_best_offset + 1.0f; offset += resolution)
            {
                const float raw = step(v, heading + offset, in, false).speed();
                if (raw > ideal_best)
                {
                    ideal_best = raw;
                    ideal_best_offset = offset;
                }
            }
        out.ideal_best_speed = ideal_best;
        out.ideal_best = wrap(heading + ideal_best_offset);
        if (want_ideal && ideal_high >= ideal_low)
        {
            // Refine the smooth gain range edges to the resolution.
            float lo = ideal_best_offset, hi = ideal_best_offset;
            const float edge = std::max(resolution, 0.25f);
            while (lo - edge > -180.0f && step(v, heading + lo - edge, in, false).speed() > now + 0.01f)
                lo -= edge;
            while (hi + edge < 180.0f && step(v, heading + hi + edge, in, false).speed() > now + 0.01f)
                hi += edge;
            out.ideal_low = wrap(heading + lo);
            out.ideal_high = wrap(heading + hi);
        }
        if (want_ideal)
        {
            // Quality zones: share of the best push (speed above coasting) an aim reaches. On the ground friction
            // nearly cancels the push, so "any gain" is a sliver: this measure keeps a readable width.
            out.baseline = coast_speed(v, in);
            const float push = ideal_best - out.baseline;
            const float edge = std::max(resolution, 0.25f);
            auto reach = [&](float share, float& low_out, float& high_out) {
                float lo = ideal_best_offset, hi = ideal_best_offset;
                if (push > 0.001f)
                {
                    while (lo - edge > ideal_best_offset - 120.0f &&
                           step(v, heading + lo - edge, in, false).speed() - out.baseline >= share * push)
                        lo -= edge;
                    while (hi + edge < ideal_best_offset + 120.0f &&
                           step(v, heading + hi + edge, in, false).speed() - out.baseline >= share * push)
                        hi += edge;
                }
                low_out = wrap(heading + lo);
                high_out = wrap(heading + hi);
            };
            reach(0.7f, out.zone_low, out.zone_high);
            reach(0.4f, out.wide_low, out.wide_high);
        }
        out.best = wrap(heading + best_offset);
        out.best_speed = best_speed;
        out.ideal_gains = ideal_high >= ideal_low;
        out.ideal_width = out.ideal_gains ? ideal_high - ideal_low : 0;
        out.gains = best_speed > now + 0.5f;
        if (!out.gains)
        {
            out.low = out.high = out.best;
            return out;
        }
        const float edge_step = std::max(resolution, 0.25f);
        float low = best_offset, high = best_offset;
        while (low - edge_step > -180.0f && speed_at(low - edge_step) > now + 0.5f)
            low -= edge_step;
        while (high + edge_step < 180.0f && speed_at(high + edge_step) > now + 0.5f)
            high += edge_step;
        out.low = wrap(heading + low);
        out.high = wrap(heading + high);
        return out;
    }

    // How well one move was aimed, 0-100: the push it gave (speed above coasting, before truncation) against the
    // most any aim could give. Smooth (no whole-number flicker) and fair on the ground, where friction eats most of it.
    inline int aim_quality(Velocity before, const Input& in, float wish_yaw)
    {
        const Band b = band(before, in, 0.25f, true);
        const float possible = b.ideal_best_speed - b.baseline;
        if (possible <= 0.01f) return 100;
        const float got = step(before, wish_yaw, in, false).speed() - b.baseline;
        return static_cast<int>(std::round(std::clamp(got / possible, 0.0f, 1.0f) * 100.0f));
    }

    // Best possible speed after a run of moves from `start`, choosing the best direction each move
    // (greedy, close to optimal for strafing).
    template<class Moves> float ideal_speed(Velocity start, const Moves& moves)
    {
        Velocity v = start;
        for (const Input& in : moves)
        {
            const Band b = band(v, in, 0.25f, false);
            v = step(v, b.best, in);
        }
        return v.speed();
    }

    // 0-100: share of the possible speed gain that was reached.
    inline int grade(float start, float actual, float ideal)
    {
        const float possible = ideal - start;
        if (possible < 2.0f) return actual >= ideal - 1.0f ? 100 : std::max(0, 100 - static_cast<int>((ideal - actual) * 10));
        return static_cast<int>(std::round(std::clamp((actual - start) / possible, 0.0f, 1.0f) * 100.0f));
    }
} // namespace strafe
