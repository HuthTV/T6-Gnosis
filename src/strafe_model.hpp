#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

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

    // Gain rose: the speed change of one move for every wish direction around the view, at the current frame length.
    // It shows how the frame length and the heading against the world axes decide what strafing can gain, because
    // the cut toward zero on each world axis erases any per-axis gain under 1 u/s.
    struct Rose
    {
        int steps = 0;
        std::vector<float> gain;  // speed change of the move per direction, after the per-axis truncation
        std::vector<float> ideal; // the same without truncation
        float best_gain = 0, best_offset = 0;             // largest truncated change and its offset
        float ideal_best_gain = 0, ideal_best_offset = 0; // largest untruncated change and its offset

        // Direction i as an offset from the view yaw, degrees, positive = to the left, from -180 up to (not incl.) 180.
        float offset(int i) const { return -180.0f + 360.0f * static_cast<float>(i) / static_cast<float>(steps); }
    };

    // The rose's input: the held keys as a full press (127), or W alone when no key is held, so the wish speed is
    // the one a full key press gives in this state (ground, sprint, ADS, speed scale).
    inline Input rose_input(Input in)
    {
        auto full = [](int axis) { return axis > 0 ? 127 : (axis < 0 ? -127 : 0); };
        in.forward = full(in.forward);
        in.right = full(in.right);
        if (!in.moving()) in.forward = 127;
        return in;
    }

    // Upper bound of the speed after truncation for every wish yaw in a range, by interval arithmetic over `step`:
    // the push is the wish speed minus the speed along the wish direction, clamped to 0 and the acceleration cap,
    // and truncation toward zero leaves at most floor(|x|) and floor(|y|). Built once per velocity and state.
    struct TruncationBound
    {
        Velocity v; // after ground friction
        double speed = 0, wish = 0, cap = 0;
        bool moving = false;

        TruncationBound(Velocity start, const Input& in)
        {
            const float dt = static_cast<float>(in.msec) * 0.001f;
            v = in.ground ? apply_friction(start, dt) : start;
            speed = std::sqrt(static_cast<double>(v.x) * v.x + static_cast<double>(v.y) * v.y);
            wish = wish_speed(in);
            cap = dt * (in.ground ? ground_accel : air_accel) * std::max(wish, static_cast<double>(stop_speed));
            moving = in.moving();
        }

        // Wish yaws turning left from the direction (c0, s0) to (c1, s1), cos and sin of both ends, less than 90
        // degrees apart. A maximum or minimum of cos, sin or the speed along the wish direction lies inside the range
        // where its derivative changes sign between the ends.
        float operator()(double c0, double s0, double c1, double s1) const
        {
            double most_x = std::abs(v.x), most_y = std::abs(v.y);
            if (moving)
            {
                double cos_low = std::min(c0, c1), cos_high = std::max(c0, c1);
                double sin_low = std::min(s0, s1), sin_high = std::max(s0, s1);
                if (s0 <= 0 && s1 >= 0 && c0 + c1 > 0) cos_high = 1;
                if (s0 >= 0 && s1 <= 0 && c0 + c1 < 0) cos_low = -1;
                if (c0 >= 0 && c1 <= 0 && s0 + s1 > 0) sin_high = 1;
                if (c0 <= 0 && c1 >= 0 && s0 + s1 < 0) sin_low = -1;
                // Speed along the wish direction and its derivative.
                const double a0 = c0 * v.x + s0 * v.y, a1 = c1 * v.x + s1 * v.y;
                const double d0 = c0 * v.y - s0 * v.x, d1 = c1 * v.y - s1 * v.x;
                double along_low = std::min(a0, a1), along_high = std::max(a0, a1);
                if (d0 >= 0 && d1 <= 0 && a0 + a1 > 0) along_high = speed;
                if (d0 <= 0 && d1 >= 0 && a0 + a1 < 0) along_low = -speed;
                const double push_low = std::clamp(wish - along_high, 0.0, cap), push_high = std::clamp(wish - along_low, 0.0, cap);
                auto reach = [&](double base, double low, double high) {
                    const double p0 = low * push_low, p1 = low * push_high, p2 = high * push_low, p3 = high * push_high;
                    const double least = std::min(std::min(p0, p1), std::min(p2, p3)), most = std::max(std::max(p0, p1), std::max(p2, p3));
                    return std::max(std::abs(base + least), std::abs(base + most));
                };
                most_x = reach(v.x, cos_low, cos_high);
                most_y = reach(v.y, sin_low, sin_high);
            }
            // A little for the float rounding of the model move.
            const float margin = 0.002f;
            return Velocity{std::floor(static_cast<float>(most_x) + margin), std::floor(static_cast<float>(most_y) + margin)}.speed();
        }
    };

    // For `steps` wish directions (absolute yaw = view_yaw + offset), the speed change of one move from `v` with the
    // state in `held` (msec included), at least 8 steps. Pure. Each entry is the best change anywhere in its bin (offset(i) +- half a
    // step) on a grid of 64 samples per bin, not only at the bin centre: after truncation a move gains only in narrow
    // windows (at 8 ms in the air from 285 u/s about 0.7 degrees wide), which a plain 1 degree scan mostly steps
    // over, so the result would jump when the view turns by a fraction of a degree.
    //
    // Most of the grid is skipped: `TruncationBound` gives the most a bin, or an eighth of it, can reach, and only the
    // eighths that could beat the bin's centre value are sampled (8 samples each). Where the untruncated change at
    // the centre is -1 u/s or less, only eighths that could beat the best centre of the rose are sampled, to keep the
    // cost down at 1 ms frames. Those thresholds are fixed before the fine pass and every grid is symmetric about the
    // bin centre, so the result does not depend on scan order and mirrored headings give mirrored roses.
    inline Rose gain_rose(Velocity v, const Input& held, float view_yaw, int steps = 360)
    {
        Rose out;
        out.steps = std::max(steps, 8);
        out.gain.assign(out.steps, -1e9f);
        out.ideal.assign(out.steps, -1e9f);
        const Input in = rose_input(held);
        const float now = v.speed();
        const float width = 360.0f / static_cast<float>(out.steps);
        std::vector<float> at(out.steps), ideal_at(out.steps); // offset of each bin's best sample
        // One model move gives both values: the truncation is its last operation.
        auto sample = [&](int i, float offset) {
            const Velocity raw = step(v, view_yaw + offset, in, false);
            const float gain = Velocity{truncate_axis(raw.x), truncate_axis(raw.y)}.speed() - now;
            const float ideal = raw.speed() - now;
            if (gain > out.gain[i])
            {
                out.gain[i] = gain;
                at[i] = offset;
            }
            if (ideal > out.ideal[i])
            {
                out.ideal[i] = ideal;
                ideal_at[i] = offset;
            }
        };
        for (int i = 0; i < out.steps; ++i)
            sample(i, out.offset(i));
        const float best_centre = *std::max_element(out.gain.begin(), out.gain.end());
        std::vector<float> beat(out.steps);
        for (int i = 0; i < out.steps; ++i)
            beat[i] = (out.ideal[i] > -1.0f ? out.gain[i] : std::max(out.gain[i], best_centre)) + 1e-4f;
        // Cos and sin of the bin edges (edge i is the low end of bin i), shared by neighbouring bins, and of the
        // eighths inside a bin, by turning the previous direction (no trig call per point).
        const TruncationBound bound(v, in);
        const double first = (static_cast<double>(view_yaw) + out.offset(0) - width * 0.5) / degrees;
        const double turn = width / degrees, turn_cos = std::cos(turn), turn_sin = std::sin(turn);
        const double part_cos = std::cos(turn / 8.0), part_sin = std::sin(turn / 8.0);
        std::vector<double> edge_cos(out.steps + 1), edge_sin(out.steps + 1);
        edge_cos[0] = std::cos(first);
        edge_sin[0] = std::sin(first);
        for (int i = 0; i < out.steps; ++i)
        {
            edge_cos[i + 1] = edge_cos[i] * turn_cos - edge_sin[i] * turn_sin;
            edge_sin[i + 1] = edge_sin[i] * turn_cos + edge_cos[i] * turn_sin;
        }
        for (int i = 0; i < out.steps; ++i)
        {
            if (bound(edge_cos[i], edge_sin[i], edge_cos[i + 1], edge_sin[i + 1]) - now <= beat[i]) continue;
            double c0 = edge_cos[i], s0 = edge_sin[i];
            for (int j = 0; j < 8; ++j)
            {
                const double c1 = j == 7 ? edge_cos[i + 1] : c0 * part_cos - s0 * part_sin;
                const double s1 = j == 7 ? edge_sin[i + 1] : s0 * part_cos + c0 * part_sin;
                if (bound(c0, s0, c1, s1) - now > beat[i])
                    for (int s = 8 * j; s < 8 * j + 8; ++s)
                        sample(i, out.offset(i) + width * (static_cast<float>(2 * s + 1) / 128.0f - 0.5f));
                c0 = c1;
                s0 = s1;
            }
        }
        for (int i = 0; i < out.steps; ++i)
        {
            if (i == 0 || out.gain[i] > out.best_gain)
            {
                out.best_gain = out.gain[i];
                out.best_offset = at[i];
            }
            if (i == 0 || out.ideal[i] > out.ideal_best_gain)
            {
                out.ideal_best_gain = out.ideal[i];
                out.ideal_best_offset = ideal_at[i];
            }
        }
        return out;
    }

    // Degrees between a yaw and the nearest world axis, 0 to 45.
    inline float off_axis(float yaw)
    {
        const float a = std::fmod(std::abs(yaw), 90.0f);
        return std::min(a, 90.0f - a);
    }

    // The com_maxfps values whose frame length is `msec`: the engine uses 1000 / com_maxfps (integer division),
    // so msec k comes from floor(1000 / (k + 1)) + 1 up to floor(1000 / k). 1 ms is also what an uncapped game
    // (com_maxfps 0) runs at on a fast PC. Some lengths have no value (for example 48 ms): "none".
    inline std::string maxfps_band(int msec)
    {
        if (msec <= 0) return "?";
        const int low = 1000 / (msec + 1) + 1, high = 1000 / msec;
        char text[32]{};
        if (low > high)
            std::snprintf(text, sizeof(text), "none");
        else if (low == high)
            std::snprintf(text, sizeof(text), "%d", low);
        else
            std::snprintf(text, sizeof(text), "%d-%d%s", low, high, msec == 1 ? " or 0" : "");
        return text;
    }

    // 0-100: share of the possible speed gain that was reached.
    inline int grade(float start, float actual, float ideal)
    {
        const float possible = ideal - start;
        if (possible < 2.0f) return actual >= ideal - 1.0f ? 100 : std::max(0, 100 - static_cast<int>((ideal - actual) * 10));
        return static_cast<int>(std::round(std::clamp((actual - start) / possible, 0.0f, 1.0f) * 100.0f));
    }
} // namespace strafe
