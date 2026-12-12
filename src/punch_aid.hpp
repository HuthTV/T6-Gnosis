#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include "navigation.hpp"

namespace plutonium::sdk::v1
{
    class iinterface;
}

// Origins One Inch Punch, base and upgraded (vanilla _zm_weap_one_inch_punch monitor_melee_swipe).
// The punch weapons deal 1 melee damage themselves (meleeDamage 1 in every one_inch_punch_*_zm
// weapon file). All real damage comes from one script check per melee:
//   1. A thread polls ismeleeing every 0.05 s. When it turns true it sets a client field (the
//      swing effect) and waits one network frame (0.1 s in solo: wait_network_frame with no
//      remote clients). So the check runs 0.10-0.15 s after the punch starts, with the player's
//      position and view at that moment, not at the button press.
//   2. Holding the Zombie Shield skips the check (only the shield bash happens).
//   3. Candidates: every zombie-team AI whose origin (its feet) is within 100 units of the
//      player's origin (the feet), measured in 3D, so height counts.
//   4. A candidate is hit when the flat yaw from the player to it is within 35 degrees of the
//      view yaw (get2dyaw, range -180..180). The difference is not wrapped: facing within 35
//      degrees of world yaw 180 (the -X direction) loses the part of the cone across the
//      seam. Facing exactly 180 loses half of it.
//   5. A hit within 64 units (3D, the upgraded air punch: 64 * sqrt 2) takes the full damage, a
//      hit beyond that half of it: base 2250 / 1125, upgraded 11275 / 5637. A zombie whose
//      health exceeds that survives (fire, ice and lightning add their element effect either way).
// The upgraded flourish swaps the melee weapon, the check stays the same.
//
// The GSC helper (gnosis_punch_aid) mirrors the poll and the network-frame wait, so its check runs
// on the same server frame as vanilla's, and publishes:
//   GnosisPunchState( element )                          every frame, 0 = no punch
//   GnosisPunch( origin, yaw, press_yaw, element, flags ) at each check (flags: shield)
//   GnosisPunchZombie( index, origin, outcome )           one frame later, for every zombie
//                                                         near the check (origin at the check)
namespace punch
{
    inline constexpr float candidate_radius = 100;
    inline constexpr float full_radius = 64;
    inline constexpr float half_angle = 35;
    // Zombies the helper reports around a check (flat distance), for the misses just outside.
    inline constexpr float report_radius = 160;
    inline constexpr int max_zombies = 24;
    inline constexpr std::uint64_t state_live_ms = 500;
    // How long a check stays on screen.
    inline constexpr std::uint64_t event_ms = 1200;

    enum Element
    {
        none = 0,
        base = 1,
        upgraded = 2,
        air = 3,
        fire = 4,
        ice = 5,
        lightning = 6,
        element_count
    };

    inline bool upgraded_element(int e) { return e >= upgraded && e < element_count; }

    inline float full_radius_for(int element) { return element == air ? full_radius * std::sqrt(2.0f) : full_radius; }

    inline int damage(int element, bool full)
    {
        const int n = upgraded_element(element) ? 11275 : 2250;
        return full ? n : static_cast<int>(n * 0.5);
    }

    // Vanilla get2dyaw / vectoangles (maps/mp/_utility.gsc): degrees in -180..180, 0 for a zero
    // vector, the y component nudged to 0.001 near zero.
    inline float vanilla_yaw(float dx, float dy)
    {
        if (dx == 0 && dy == 0) return 0;
        double y = dy;
        if (y < 0.001 && y > -0.001) y = 0.001;
        double yaw = std::atan(dx / y) * 57.29577951308232;
        if (y < 0) yaw += 180;
        return static_cast<float>(90 - yaw);
    }

    inline float wrap(float a)
    {
        while (a > 180) a -= 360;
        while (a <= -180) a += 360;
        return a;
    }

    enum class Result
    {
        full,         // inside the cone and the full-damage range
        half,         // inside the cone, beyond the full-damage range
        out_of_range, // farther than 100 units (3D) on the flat too
        height,       // within 100 on the flat, but the height difference puts it past 100 in 3D
        out_of_angle, // more than 35 degrees off the view yaw
        seam          // within 35 degrees, but across the yaw seam (vanilla's unwrapped difference)
    };

    inline bool hit(Result r) { return r == Result::full || r == Result::half; }

    struct Check
    {
        Result result = Result::out_of_range;
        float distance = 0; // 3D, feet to feet
        float flat = 0;
        float off = 0; // wrapped yaw from the punch direction to the zombie, positive = left
    };

    // The vanilla test for one zombie: player and zombie origins, the punch yaw from vanilla_yaw.
    inline Check check(nav::Vec3 player, float punch_yaw, nav::Vec3 zombie, int element)
    {
        Check c;
        const float dx = zombie.x - player.x, dy = zombie.y - player.y, dz = zombie.z - player.z;
        const float flat2 = dx * dx + dy * dy, d2 = flat2 + dz * dz;
        c.flat = std::sqrt(flat2);
        c.distance = std::sqrt(d2);
        const float to = vanilla_yaw(dx, dy);
        c.off = wrap(to - punch_yaw);
        if (d2 > candidate_radius * candidate_radius)
        {
            c.result = flat2 <= candidate_radius * candidate_radius ? Result::height : Result::out_of_range;
            return c;
        }
        const float raw = std::abs(to - punch_yaw);
        if (raw >= half_angle)
        {
            c.result = std::abs(c.off) < half_angle ? Result::seam : Result::out_of_angle;
            return c;
        }
        const float full = full_radius_for(element);
        // Vanilla compares squares: distancesquared <= 4096 * range_mod.
        c.result = d2 <= full * full + 0.01f ? Result::full : Result::half;
        return c;
    }

    // The part of the cone the seam removes, as offsets from the punch yaw (positive = left).
    // Returns false when the whole cone works. Facing yaw f above 145: offsets above 180 - f
    // are lost (left side). Below -145: offsets below -180 - f (right side).
    inline bool seam_gap(float punch_yaw, float& from, float& to)
    {
        if (punch_yaw > 180 - half_angle)
        {
            from = 180 - punch_yaw;
            to = half_angle;
            return from < to;
        }
        if (punch_yaw < -180 + half_angle)
        {
            from = -half_angle;
            to = -180 - punch_yaw;
            return from < to;
        }
        return false;
    }

    // What a reported zombie went through, one frame after the check.
    enum Outcome
    {
        unhurt = 0,
        damaged = 1,
        killed = 2
    };

    struct Zombie
    {
        nav::Vec3 origin;
        int outcome = -1; // -1 until reported
    };

    // Floor points of the checked slice: floor_steps across the 70 degrees on the full-damage arc
    // (indexes 0..), then the same on the 100 arc (floor_steps..). The helper traces each down to the
    // ground at the check, so the outline lies on the real floor.
    inline constexpr int floor_steps = 13;

    struct Event
    {
        std::uint32_t seq = 0; // 0: no check yet
        nav::Vec3 origin;
        float yaw = 0, press_yaw = 0;
        int element = none;
        bool shield = false;
        int count = 0;
        std::array<Zombie, max_zombies> zombies{};
        std::array<nav::Vec3, 2 * floor_steps> floor{};
        std::uint64_t at = 0;
    };

    // Offset from the punch yaw (degrees, positive left) of floor point column i.
    inline float floor_offset(int i) { return -half_angle + 2 * half_angle * static_cast<float>(i) / (floor_steps - 1); }

    // Flat fallback at feet height until the traced points arrive.
    inline void flat_floor(Event& e)
    {
        for (int i = 0; i < 2 * floor_steps; ++i)
        {
            const float r = i < floor_steps ? full_radius_for(e.element) : candidate_radius;
            const float a = (e.yaw + floor_offset(i % floor_steps)) / 57.2957795f;
            e.floor[static_cast<std::size_t>(i)] = e.origin + nav::Vec3{r * std::cos(a), r * std::sin(a), 0};
        }
    }

    // The swing gate as the helper mirrors vanilla's loop. After a check, vanilla looks for no new swing
    // until the melee ends plus 0.05 s, so a melee started while checking or locked gets no damage check.
    enum Gate
    {
        gate_ready = 0,
        gate_checking = 1,
        gate_locked = 2,
        gate_settling = 3,
        gate_shield = 4,
        gate_count = 5,
    };

    struct View
    {
        int element = none;
        int gate = gate_ready;
        std::uint64_t state_updated = 0;
        Event event;
    };

    inline bool has_punch(const View& v, std::uint64_t now)
    {
        return v.element != none && v.state_updated && now >= v.state_updated && now - v.state_updated <= state_live_ms;
    }

    inline bool event_fresh(const View& v, std::uint64_t now)
    {
        return v.event.seq && now >= v.event.at && now - v.event.at <= event_ms;
    }

    bool startup(plutonium::sdk::v1::iinterface* api);
    void clear();
    View snapshot();
} // namespace punch
