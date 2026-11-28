#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "navigation.hpp"

namespace plutonium::sdk::v1
{
    class iinterface;
}

// Origins Panzer aid (user request 2026-11-28: like the Avogadro aid, every aspect of his
// behaviour live: flamethrower range and the mud, critical spots, hitboxes, the claw).
// The GSC helper (gnosis_panzer_aid) mirrors vanilla _zm_ai_mechz's think checks with
// field reads and the traces its gates make, 20 Hz per Panzer (at most four):
//   GnosisPanzerState( number, state, flags, health, maxhealth, claw_ms, flame_ms, fail_count )
//   GnosisPanzerParts( number, helmet, helmet_need, cap, cap_need, core, core_need,
//       explosive_since_grab, explosive_to_cancel, armor )
//   GnosisPanzerAim( number, origin, angles, target, flame_tag, flame_angles, claw,
//       trigger_origin, trigger_angles )
//   GnosisPanzerGoal( number, jump_pos, has_jump, wrist )
//   GnosisPanzerBones( number, first, origin0, angles0, ... origin3, angles3 )   bones first..first+3
//   GnosisPanzerTrigger( mins, maxs )                                            1 Hz, flamethrower trigger extents
// His body is the native zombie marker with the same entity number, so the drawing follows
// him at render rate: everything that moves with him is shifted by his live origin minus
// the sampled one.
//
// Vanilla rules shown (_zm_ai_mechz.gsc, _ft, _claw, _booster). Each 0.5 s think picks the
// first that applies: you on the tank, a requested jump, the melee lock (you within 128),
// the claw, the flamethrower, else he walks at you. The melee lock (disable_complex_
// behaviors) blocks claw and flame until watch_for_player_dist, every 0.5 s, sees you
// beyond 256, or beyond 181 while you are slowed by the mud. 256 is outside the flame's
// 224, so out of the mud he can only flame again after you left his range and came back.
namespace panzer
{
    // Vanilla self.ai_state values, in the helper's numbering.
    enum State : int
    {
        unknown,
        spawning,
        idle,
        find_flesh,
        tracking_tank,
        flamethrower,
        grapple,
        zombie_think,
        state_count
    };

    // Helper flag bits (GNOSIS_PZ_* in the helper).
    enum Flag : int
    {
        helmet = 1,
        cap = 2,
        core = 4,
        firing = 8,
        melee_lock = 16,
        busy = 32,
        traversing = 64,
        mud = 128,
        on_tank = 256,
        claw_out = 512,
        grabbing = 1024,
        grabbed_you = 2048,
        jump = 4096,
        knocked = 8192,
        hidden = 16384,
        flame_arc = 32768,
        flame_range = 65536,
        flame_sight = 131072,
        claw_arc = 262144,
        claw_range = 524288,
        claw_trace = 1048576,
        grabbable = 2097152,
        claw_zone = 4194304,
        target = 8388608,
        tank_sweep = 16777216,
        unlock = 33554432,
        trigger = 67108864,
        claw_return = 134217728,
        flag_mask = 268435455
    };

    // Vanilla numbers. Flame: 100-223.6 units 3D (dist sq 10000-50000), but the think tests
    // the melee lock (within 128) first, so a flame starts only from 128. Yaw within 45
    // degrees and pitch within 60, measured from a point 26 units to his right, sight
    // from his feet +36 to yours +36, 5 s from the start of the last flame. Claw: 300-1000
    // units, the same arc from his origin, a 30x30x60 box trace from +65 to your +30,
    // 7 s cooldown, only with his power core. The claw flies at 1200 u/s and grabs within
    // 48 of your feet +36, reels in at 200 u/s holding someone (1000 empty).
    inline constexpr float flame_min = 100, flame_start = 128, flame_max = 223.607f, flame_offset = 26, arc_yaw = 45, arc_pitch = 60;
    inline constexpr float aggro = 128, unlock_firm = 256, unlock_mud = 181.02f;
    inline constexpr float claw_min = 300, claw_max = 1000, claw_speed = 1200, claw_grab = 48, claw_held_speed = 200;
    inline constexpr float jump_distance = 2100, sticky = 1024, sight_lift = 36, claw_trace_lift = 65, claw_target_lift = 30;
    inline constexpr int flame_cooldown = 5000, claw_cooldown = 7000, failed_paths = 3, flame_damage = 30, flame_damage_jugg = 45;
    inline constexpr int max_panzers = 4, armor_pieces = 6, armor_tiers = 7, bone_count = 21, bone_calls = 6;

    // Hit volume of each bone the helper poses (panzer::Bone order, gnosis_panzer_bones).
    // Box in the bone's own axes (x forward, y left, z up), from the model geometry: the
    // extent of the vertices that bone carries (zm_tomb xmodel export, LOD0). The engine's
    // own hit volumes (XBoneInfo) were not read, so these are approximate.
    struct BoneBox
    {
        const char* name;
        nav::Vec3 mins, maxs;
    };

    enum Bone : int
    {
        mainroot,
        spinelower,
        spine4,
        neck,
        head,
        jaw,
        shoulder_le,
        shoulder_ri,
        elbow_le,
        elbow_ri,
        hip_le,
        hip_ri,
        knee_le,
        knee_ri,
        ankle_le,
        ankle_ri,
        ball_le,
        ball_ri,
        faceplate,
        powersupply,
        claw_model
    };

    inline constexpr std::array<BoneBox, bone_count> boxes{{
        {"j_mainroot", {-9.6f, -9.7f, -13.6f}, {9.3f, 9.6f, 13.6f}},
        {"j_spinelower", {-3.5f, -26.9f, -30.6f}, {44.8f, 13.1f, 21.0f}},
        {"j_spine4", {12.4f, -1.7f, -3.6f}, {14.6f, 3.8f, 3.7f}},
        {"j_neck", {0.3f, -2.9f, -3.1f}, {3.1f, 3.0f, 3.1f}},
        {"j_head", {-2.0f, -4.7f, -4.8f}, {10.9f, 6.6f, 4.6f}},
        {"j_jaw", {-2.5f, -3.2f, 1.5f}, {2.1f, 0.0f, 5.0f}},
        {"j_shoulder_le", {-4.7f, -5.3f, -5.3f}, {11.9f, 5.3f, 5.3f}},
        {"j_shoulder_ri", {-11.4f, -5.3f, -5.3f}, {4.7f, 5.3f, 5.3f}},
        {"j_elbow_le", {-10.7f, -8.0f, -5.9f}, {11.5f, 8.1f, 9.0f}},
        {"j_elbow_ri", {-34.8f, -5.7f, -11.8f}, {14.8f, 6.7f, 5.7f}},
        {"j_hip_le", {-5.8f, -8.1f, -6.2f}, {17.7f, 7.3f, 6.1f}},
        {"j_hip_ri", {-17.7f, -7.3f, -6.1f}, {5.8f, 8.1f, 6.2f}},
        {"j_knee_le", {-1.2f, -7.9f, -5.8f}, {15.0f, 5.9f, 6.6f}},
        {"j_knee_ri", {-15.0f, -5.9f, -6.6f}, {1.2f, 7.9f, 5.8f}},
        {"j_ankle_le", {-0.9f, -5.6f, -4.5f}, {9.0f, 9.2f, 6.1f}},
        {"j_ankle_ri", {-9.0f, -9.2f, -6.1f}, {0.9f, 5.6f, 4.5f}},
        {"j_ball_le", {-1.0f, -4.7f, -3.8f}, {8.7f, 2.0f, 4.5f}},
        {"j_ball_ri", {-8.7f, -2.0f, -4.5f}, {1.0f, 4.7f, 3.8f}},
        {"faceplate (j_helmet)", {-6.5f, -10.5f, -9.8f}, {10.5f, 10.7f, 15.3f}},
        {"power core cap (tag_powersupply)", {-3.6f, -3.6f, -0.9f}, {3.6f, 3.6f, 1.1f}},
        {"claw (tag_claw)", {-0.1f, -6.7f, -7.0f}, {14.8f, 7.7f, 7.0f}},
    }};

    // What a hit on the bone does in mechz_damage_override (bullets, not explosives or
    // staffs, which ignore where they hit).
    enum class Zone
    {
        body,      // bullets 10 % (15 % with a shotgun)
        head,      // with the faceplate on: body damage that also wears the faceplate, full damage once it is off
        faceplate, // helmet: like the head
        core,      // tag_powersupply: the cap, then the core
        claw_arm   // left arm: drops whoever he holds (the claw model only once the victim is pulled in)
    };

    inline Zone zone(int bone)
    {
        switch (bone)
        {
        case head:
        case jaw: return Zone::head;
        case faceplate: return Zone::faceplate;
        case powersupply: return Zone::core;
        case shoulder_le:
        case elbow_le:
        case claw_model: return Zone::claw_arm;
        default: return Zone::body;
        }
    }

    struct Panzer
    {
        int number = -1, state = unknown, flags = 0, claw_ms = 0, flame_ms = 0, fail_count = 0, armor = 0;
        float health = 0, maxhealth = 0;
        float helmet = 0, helmet_need = 0, cap_damage = 0, cap_need = 0, core_damage = 0, core_need = 0, explosive = -1, cancel = 0;
        nav::Vec3 origin, angles, target, flame_tag, flame_angles, claw, trigger_origin, trigger_angles, jump, wrist;
        bool has_jump = false;
        std::array<nav::Vec3, bone_count> bone_origin{}, bone_angles{};
        std::uint64_t updated = 0, parts_updated = 0, aim_updated = 0, goal_updated = 0;
        std::array<std::uint64_t, bone_calls> bones_updated{};

        bool has(int flag) const { return (flags & flag) != 0; }
    };

    struct View
    {
        std::array<Panzer, max_panzers> panzers{};
        nav::Vec3 trigger_mins, trigger_maxs;
        std::uint64_t trigger_updated = 0;
    };

    inline constexpr std::uint64_t live_ms = 250, trigger_ms = 2500;

    inline bool fresh(std::uint64_t updated, std::uint64_t now, std::uint64_t lifetime)
    {
        return updated && now >= updated && now - updated <= lifetime;
    }

    // The slot for a State sample: the Panzer's own, else a free or stale one.
    inline int slot_for(const View& view, int number, std::uint64_t now)
    {
        int free = -1;
        for (int i = 0; i < max_panzers; ++i)
        {
            const auto& p = view.panzers[static_cast<std::size_t>(i)];
            if (p.number == number && fresh(p.updated, now, 1000)) return i;
            if (free < 0 && !fresh(p.updated, now, 1000)) free = i;
        }
        return free;
    }

    inline int find(const View& view, int number, std::uint64_t now)
    {
        for (int i = 0; i < max_panzers; ++i)
            if (view.panzers[static_cast<std::size_t>(i)].number == number &&
                fresh(view.panzers[static_cast<std::size_t>(i)].updated, now, 1000))
                return i;
        return -1;
    }

    // Engine angles (pitch, yaw, roll in degrees) to forward, right and up (AngleVectors).
    struct Axes
    {
        nav::Vec3 forward, right, up;
    };

    inline Axes axes(nav::Vec3 angles)
    {
        constexpr float radians = 3.14159265f / 180.0f;
        const float sp = std::sin(angles.x * radians), cp = std::cos(angles.x * radians);
        const float sy = std::sin(angles.y * radians), cy = std::cos(angles.y * radians);
        const float sr = std::sin(angles.z * radians), cr = std::cos(angles.z * radians);
        Axes a;
        a.forward = {cp * cy, cp * sy, -sp};
        a.right = {-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp};
        a.up = {cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp};
        return a;
    }

    // The 8 corners of a box given in local axes (x forward, y left, z up) at origin,
    // in the order lo/hi x, then y, then z (bit 0 x, bit 1 y, bit 2 z).
    inline std::array<nav::Vec3, 8> box_corners(nav::Vec3 origin, nav::Vec3 angles, nav::Vec3 mins, nav::Vec3 maxs)
    {
        const auto a = axes(angles);
        const auto left = a.right * -1.0f;
        std::array<nav::Vec3, 8> out{};
        for (unsigned i = 0; i < 8; ++i)
        {
            const float x = (i & 1) ? maxs.x : mins.x, y = (i & 2) ? maxs.y : mins.y, z = (i & 4) ? maxs.z : mins.z;
            out[i] = origin + a.forward * x + left * y + a.up * z;
        }
        return out;
    }

    // mechz_check_in_arc for a point: flat yaw within 45 degrees of his facing and pitch
    // within 60, from the point right_offset units to his right.
    inline bool in_arc(nav::Vec3 origin, nav::Vec3 angles, nav::Vec3 point, float right_offset)
    {
        const auto a = axes(nav::Vec3{0, angles.y, 0});
        const auto from = origin + a.right * right_offset;
        const auto to = point - from;
        const float flat = std::sqrt(to.x * to.x + to.y * to.y);
        if (flat < 1e-3f) return false;
        const float facing = (to.x * a.forward.x + to.y * a.forward.y) / flat;
        if (facing < std::cos(arc_yaw * 3.14159265f / 180.0f)) return false;
        const float pitch = std::atan2(std::abs(to.z), flat) * 180.0f / 3.14159265f;
        return pitch <= arc_pitch;
    }

    // Health at which the next armor piece falls: a piece falls each time int(7 * health /
    // maxhealth) drops while below 7, so at 6/7, 5/7 ... 1/7 of his maximum. -1 when none left.
    inline float next_armor_health(float health, float maxhealth)
    {
        if (maxhealth <= 0 || health <= 0) return -1;
        const int tier = std::min(static_cast<int>(armor_tiers * health / maxhealth), armor_tiers - 1);
        if (tier <= 0) return -1;
        return maxhealth * static_cast<float>(tier) / armor_tiers;
    }

    inline float unlock_radius(const Panzer& p) { return p.has(mud) ? unlock_mud : unlock_firm; }

    enum class Tone
    {
        title,
        plain,
        good,
        warn,
        bad,
        dim
    };

    struct Line
    {
        std::string text;
        Tone tone = Tone::plain;
    };

    // What his next think does with every gate as the helper saw it.
    enum class Next
    {
        none,
        busy,
        idle,
        tank,
        jump,
        melee_lock,
        claw,
        flame,
        walk
    };

    inline bool flame_ready(const Panzer& p)
    {
        return p.has(target) && !p.has(melee_lock) && !p.has(busy) && p.flame_ms <= 0 && p.has(flame_arc) && p.has(flame_range) &&
               p.has(flame_sight);
    }

    inline bool claw_ready(const Panzer& p)
    {
        return p.has(target) && p.has(core) && !p.has(melee_lock) && !p.has(busy) && p.claw_ms <= 0 && p.has(claw_arc) &&
               p.has(claw_range) && p.has(grabbable) && !p.has(claw_zone) && p.has(claw_trace);
    }

    // distance: his origin to yours (3D), -1 when unknown.
    inline Next next(const Panzer& p, float distance)
    {
        if (p.has(busy) || p.has(traversing) || p.has(knocked)) return Next::busy;
        if (!p.has(target)) return Next::idle;
        if (p.has(on_tank)) return Next::tank;
        if (p.has(jump)) return Next::jump;
        if (p.has(melee_lock) || (distance >= 0 && distance < aggro)) return Next::melee_lock;
        if (claw_ready(p)) return Next::claw;
        if (flame_ready(p)) return Next::flame;
        return Next::walk;
    }

    // The lines over his head: what he does, his health and parts, the melee lock and the
    // two attacks with each gate. distance as in next().
    inline std::vector<Line> describe(const Panzer& p, float distance, bool parts_fresh)
    {
        std::vector<Line> lines;
        char t[192]{};
        auto add = [&](Tone tone, const char* text) { lines.push_back({text, tone}); };
        auto seconds = [](int ms) { return static_cast<double>(std::max(ms, 0)) / 1000.0; };
        static constexpr const char* names[] = {"", "Landing", "Idle", "Chasing", "Going for the tank", "Flamethrower", "Claw", "Thinking"};
        const int state = p.state > unknown && p.state < state_count ? p.state : unknown;
        const char* doing = names[state];
        if (p.has(knocked))
            doing = "Knocked down";
        else if (p.has(grabbing))
            doing = "Holding";
        else if (p.has(claw_out))
            doing = "Claw out";
        else if (p.has(claw_return))
            doing = "Claw returning";
        else if (p.has(firing))
            doing = "Flaming";
        else if (p.has(jump))
            doing = "Heading to his jump spot";
        else if (state == flamethrower)
            doing = "Starting or ending a flame";
        std::snprintf(t, sizeof(t), "PANZER  %s%s", doing, p.has(busy) && !p.has(knocked) ? "  (busy: no thinking)" : "");
        add(Tone::title, t);

        // Health and armor.
        const float armor_at = next_armor_health(p.health, p.maxhealth);
        if (p.maxhealth > 0)
        {
            if (armor_at > 0)
                std::snprintf(t, sizeof(t), "Health %.0f / %.0f (%.0f %%)  |  next armor piece falls at %.0f", p.health, p.maxhealth,
                              100.0f * p.health / p.maxhealth, armor_at);
            else
                std::snprintf(t, sizeof(t), "Health %.0f / %.0f (%.0f %%)", p.health, p.maxhealth, 100.0f * p.health / p.maxhealth);
            add(Tone::plain, t);
        }

        if (parts_fresh)
        {
            if (p.has(helmet))
            {
                std::snprintf(t, sizeof(t), "Faceplate %.0f / %.0f  (head hits do body damage and wear it down)", p.helmet, p.helmet_need);
                add(Tone::plain, t);
            }
            else
                add(Tone::good, "FACEPLATE OFF: bullets to the head do full damage (10x body)");
            if (p.has(cap))
            {
                std::snprintf(t, sizeof(t), "Power core cap %.0f / %.0f  (bullets on the cap, not explosives)", p.cap_damage, p.cap_need);
                add(Tone::plain, t);
            }
            else if (p.has(core))
            {
                std::snprintf(t, sizeof(t), "CORE EXPOSED %.0f / %.0f: destroying it ends the claw and stuns him ~4 s (not while busy)",
                              p.core_damage, p.core_need);
                add(Tone::good, t);
            }
            else
                add(Tone::dim, "Power core destroyed: no more claw");
        }

        // The grab, first: it is what matters while it lasts.
        if (p.has(grabbed_you))
        {
            if (p.explosive >= 0 && p.cancel > 0)
                std::snprintf(t, sizeof(t), "GRABBED: shoot his left arm  |  explosives %.0f / %.0f", p.explosive, p.cancel);
            else
                std::snprintf(t, sizeof(t), "GRABBED: shoot his left arm to drop (the claw too once you are pulled in)");
            add(Tone::bad, t);
        }
        else if (p.has(grabbing))
            add(Tone::warn, "Holding a zombie: shoot his left arm to drop it");
        else if (p.has(claw_out))
            add(Tone::bad, "CLAW FLYING: grabs within 48 of your feet +36 (not with the shield out)");
        else if (p.has(claw_return))
            add(Tone::plain, "Claw returning: it can no longer grab");

        if (!p.has(target)) add(Tone::good, "Not targeting you (ignored, e.g. zombie blood): no flame or claw");

        // Melee lock and the mud.
        const int radius = static_cast<int>(unlock_radius(p) + 0.5f);
        if (p.has(melee_lock))
        {
            if (p.has(unlock))
                std::snprintf(t, sizeof(t), "Melee only: lifts at his next check (you are beyond %d%s)", radius, p.has(mud) ? ", mud" : "");
            else
                std::snprintf(t, sizeof(t), "Melee only (you came within 128): no flame or claw until you are beyond %d%s", radius,
                              p.has(mud) ? " (mud)" : "");
            add(Tone::warn, t);
        }
        else if (p.has(mud))
            add(Tone::dim, "In the mud: his melee lock lifts beyond 181 instead of 256 (inside his flame range)");

        // Flamethrower.
        if (p.has(firing))
            add(Tone::bad, "FLAMING: leave his 45 degree arc or get beyond 224 to stop it");
        else
        {
            const bool range = p.has(flame_range), arc = p.has(flame_arc), sight = p.has(flame_sight);
            if (flame_ready(p))
                add(Tone::bad, "FLAME READY: every gate passes (the claw goes first if it is ready too)");
            else
            {
                char cool[32] = "ready";
                if (p.flame_ms > 0) std::snprintf(cool, sizeof(cool), "%.1f s", seconds(p.flame_ms));
                std::snprintf(t, sizeof(t), "Flame: cooldown %s  |  range %s  |  arc %s  |  sight %s", cool, range ? "ok" : "no",
                              arc ? "ok" : "no",
                              !range  ? "-"
                              : sight ? "ok"
                                      : "no");
                add(Tone::dim, t);
            }
        }

        // Claw.
        if (p.has(core) && !p.has(claw_out) && !p.has(claw_return) && !p.has(grabbing))
        {
            if (claw_ready(p))
                add(Tone::bad, "CLAW READY: every gate passes");
            else if (p.has(claw_zone))
                add(Tone::dim, "Claw: never from this zone (ug_bottom_zone)");
            else
            {
                char cool[32] = "ready";
                if (p.claw_ms > 0) std::snprintf(cool, sizeof(cool), "%.1f s", seconds(p.claw_ms));
                const bool range = p.has(claw_range);
                std::snprintf(t, sizeof(t), "Claw: cooldown %s  |  range %s  |  arc %s  |  path %s%s", cool, range ? "ok" : "no",
                              p.has(claw_arc) ? "ok" : "no",
                              !range              ? "-"
                              : p.has(claw_trace) ? "ok"
                                                  : "no",
                              p.has(grabbable) ? "" : "  |  you cannot be grabbed now");
                add(Tone::dim, t);
            }
        }

        // Jump and distance.
        if (distance >= jump_distance)
            add(Tone::warn, "Over 2100 away: he walks to his nearest spawn spot, flies off and lands at the one nearest you");
        else if (p.fail_count > 0)
        {
            std::snprintf(t, sizeof(t), "No path to you: %d / %d failed checks, then he flies to the spawn spot nearest you", p.fail_count,
                          failed_paths);
            add(Tone::warn, t);
        }
        if (p.has(on_tank))
            add(Tone::warn, p.has(tank_sweep) ? "Flaming the tank: everyone on it burns" : "You are on the tank: he goes for it");
        return lines;
    }

    // v1::iinterface is the pinned SDK's plutonium::sdk::iinterface alias.
    bool startup(plutonium::sdk::v1::iinterface* api);
    void clear();
    View snapshot();
} // namespace panzer
