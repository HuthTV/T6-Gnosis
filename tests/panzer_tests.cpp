#include "panzer_aid.hpp"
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

    bool near(nav::Vec3 a, nav::Vec3 b, float tolerance = 1e-3f)
    {
        return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance && std::abs(a.z - b.z) <= tolerance;
    }

    bool has(const std::vector<panzer::Line>& lines, const char* text, panzer::Tone tone)
    {
        for (const auto& l : lines)
            if (l.tone == tone && l.text.find(text) != std::string::npos) return true;
        return false;
    }

    bool mentions(const std::vector<panzer::Line>& lines, const char* text)
    {
        for (const auto& l : lines)
            if (l.text.find(text) != std::string::npos) return true;
        return false;
    }

    panzer::Panzer chasing()
    {
        panzer::Panzer p;
        p.number = 40;
        p.state = panzer::find_flesh;
        p.flags = panzer::helmet | panzer::cap | panzer::core | panzer::target | panzer::grabbable | panzer::unlock;
        p.health = 9000;
        p.maxhealth = 9000;
        p.helmet_need = 900;
        p.cap_need = 450;
        p.core_need = 225;
        p.updated = 1;
        return p;
    }
} // namespace

int main()
{
    using panzer::Tone;

    // Engine AngleVectors: yaw 0 looks along +x with right -y, yaw 90 along +y with right +x.
    auto a = panzer::axes({0, 0, 0});
    check(near(a.forward, {1, 0, 0}) && near(a.right, {0, -1, 0}) && near(a.up, {0, 0, 1}), "axes at zero");
    a = panzer::axes({0, 90, 0});
    check(near(a.forward, {0, 1, 0}) && near(a.right, {1, 0, 0}), "axes at yaw 90");
    a = panzer::axes({-30, 0, 0});
    check(near(a.forward, {0.8660254f, 0, 0.5f}), "negative pitch looks up");

    // Boxes: local x forward, y left, z up.
    const auto c = panzer::box_corners({100, 0, 0}, {0, 90, 0}, {-1, -2, -3}, {4, 5, 6});
    check(near(c[0], {102, -1, -3}) && near(c[7], {95, 4, 6}), "box corners turned with the bone");

    // Flame arc from 26 units to his right, at yaw 0 that is (0, -26).
    const nav::Vec3 o{0, 0, 0}, facing{0, 0, 0};
    check(panzer::in_arc(o, facing, {200, 0, 0}, panzer::flame_offset), "straight ahead is in the flame arc");
    check(!panzer::in_arc(o, facing, {0, 200, 0}, panzer::flame_offset), "to his left is outside");
    check(panzer::in_arc(o, facing, {100, 70, 0}, panzer::flame_offset), "43.8 degrees from the flame side is inside");
    check(!panzer::in_arc(o, facing, {100, 80, 0}, panzer::flame_offset), "46.7 degrees from the flame side is outside");
    check(panzer::in_arc(o, facing, {100, 80, 0}, 0), "the claw arc has no offset (38.7 degrees)");
    check(!panzer::in_arc(o, facing, {100, -26, 200}, panzer::flame_offset), "pitch over 60 is outside");
    check(panzer::in_arc(o, facing, {200, -26, 100}, panzer::flame_offset), "pitch 26.6 is inside");
    check(panzer::in_arc(o, {0, 180, 0}, {-200, 0, 0}, 0), "arc turns with his yaw");

    // Armor: pieces fall at 6/7 .. 1/7 of his maximum.
    check(std::abs(panzer::next_armor_health(7000, 7000) - 6000) < 0.01f, "full health: first piece at 6/7");
    check(std::abs(panzer::next_armor_health(5000, 7000) - 5000) < 0.01f, "exactly 5/7 is still tier 5");
    check(std::abs(panzer::next_armor_health(4999, 7000) - 4000) < 0.01f, "below 5/7 the next is 4/7");
    check(panzer::next_armor_health(900, 7000) < 0, "below 1/7 no piece is left");
    check(panzer::next_armor_health(100, 0) < 0, "no maximum");

    // Unlock radius and mud.
    auto p = chasing();
    check(panzer::unlock_radius(p) == panzer::unlock_firm, "unlock 256 on firm ground");
    p.flags |= panzer::mud;
    check(panzer::unlock_radius(p) == panzer::unlock_mud, "unlock 181 in the mud");
    check(std::abs(panzer::unlock_mud * panzer::unlock_mud - 32768) < 2 && std::abs(panzer::flame_max * panzer::flame_max - 50000) < 2,
          "radii match vanilla's squared distances");

    // Decision order.
    p = chasing();
    p.flags |= panzer::flame_arc | panzer::flame_range | panzer::flame_sight;
    check(panzer::next(p, 180) == panzer::Next::flame, "flame when every flame gate passes");
    p.flags |= panzer::claw_arc | panzer::claw_range | panzer::claw_trace;
    check(panzer::next(p, 180) == panzer::Next::claw, "the claw is tested before the flame");
    p.claw_ms = 3000;
    check(panzer::next(p, 180) == panzer::Next::flame, "claw cooldown falls through to the flame");
    check(panzer::next(p, 100) == panzer::Next::melee_lock, "within 128 he locks to melee");
    p.flags |= panzer::melee_lock;
    check(panzer::next(p, 180) == panzer::Next::melee_lock, "the lock holds until it is cleared");
    p.flags |= panzer::jump;
    check(panzer::next(p, 180) == panzer::Next::jump, "a jump request goes before the lock");
    p.flags |= panzer::on_tank;
    check(panzer::next(p, 180) == panzer::Next::tank, "the tank goes first");
    p.flags |= panzer::busy;
    check(panzer::next(p, 180) == panzer::Next::busy, "no thinking while busy");
    p = chasing();
    p.flags = (p.flags & ~panzer::core) | panzer::claw_arc | panzer::claw_range | panzer::claw_trace;
    check(!panzer::claw_ready(p), "no claw without the core");
    p.flags |= panzer::core | panzer::claw_zone;
    check(!panzer::claw_ready(p), "no claw from ug_bottom_zone");

    // Lines.
    p = chasing();
    p.helmet = 320;
    auto lines = panzer::describe(p, 600, true);
    check(lines[0].text == "PANZER  Chasing", "title");
    check(has(lines, "next armor piece falls at 7714", Tone::plain), "armor threshold");
    check(has(lines, "Faceplate 320 / 900", Tone::plain), "faceplate progress");
    check(has(lines, "Power core cap 0 / 450", Tone::plain), "cap progress");
    check(has(lines, "Flame: cooldown ready  |  range no  |  arc no  |  sight -", Tone::dim), "flame gates");
    check(!panzer::describe(p, 600, false).empty() && !mentions(panzer::describe(p, 600, false), "Faceplate"), "stale parts are left out");
    p.flags &= ~(panzer::helmet | panzer::cap);
    p.core_damage = 100;
    lines = panzer::describe(p, 600, true);
    check(has(lines, "FACEPLATE OFF", Tone::good) && has(lines, "CORE EXPOSED 100 / 225", Tone::good), "parts off");
    p.flags &= ~panzer::core;
    lines = panzer::describe(p, 600, true);
    check(has(lines, "Power core destroyed", Tone::dim) && !mentions(lines, "Claw:"), "no claw line without the core");

    p = chasing();
    p.flags = (p.flags & ~panzer::unlock) | panzer::melee_lock;
    check(has(panzer::describe(p, 200, true), "until you are beyond 256", Tone::warn), "lock on firm ground");
    p.flags |= panzer::mud;
    check(has(panzer::describe(p, 200, true), "until you are beyond 181 (mud)", Tone::warn), "lock in the mud");
    p.flags |= panzer::unlock;
    check(has(panzer::describe(p, 200, true), "lifts at his next check", Tone::warn), "lock about to lift");
    p.flags &= ~panzer::melee_lock;
    check(has(panzer::describe(p, 200, true), "181 instead of 256", Tone::dim), "mud note without the lock");

    p = chasing();
    p.flags |= panzer::flame_arc | panzer::flame_range | panzer::flame_sight;
    check(has(panzer::describe(p, 200, true), "FLAME READY", Tone::bad), "flame ready");
    p.flame_ms = 2300;
    check(has(panzer::describe(p, 200, true), "Flame: cooldown 2.3 s  |  range ok  |  arc ok  |  sight ok", Tone::dim), "flame cooldown");
    p.flags |= panzer::firing;
    lines = panzer::describe(p, 200, true);
    check(lines[0].text == "PANZER  Flaming" && has(lines, "FLAMING", Tone::bad), "firing");

    p = chasing();
    p.flags |= panzer::claw_out | panzer::grabbing | panzer::grabbed_you;
    p.explosive = 120;
    p.cancel = 900;
    lines = panzer::describe(p, 400, true);
    check(lines[0].text == "PANZER  Holding" && has(lines, "explosives 120 / 900", Tone::bad), "grabbed");
    check(!mentions(lines, "Claw: cooldown"), "no claw gates while the claw is out");

    // Without a target (zombie blood) he idles: no flame or claw, whatever the gates say.
    p = chasing();
    p.flags = (p.flags & ~panzer::target) | panzer::flame_arc | panzer::flame_range | panzer::flame_sight | panzer::claw_arc |
              panzer::claw_range | panzer::claw_trace;
    check(!panzer::flame_ready(p) && !panzer::claw_ready(p) && panzer::next(p, 180) == panzer::Next::idle, "no target: idle");
    lines = panzer::describe(p, 180, true);
    check(has(lines, "Not targeting you", Tone::good) && !mentions(lines, "FLAME READY"), "no target line");

    // Flame wind-up and the returning claw.
    p = chasing();
    p.state = panzer::flamethrower;
    check(panzer::describe(p, 180, true)[0].text == "PANZER  Starting or ending a flame", "flame state without firing");
    p = chasing();
    p.flags |= panzer::claw_return;
    lines = panzer::describe(p, 600, true);
    check(lines[0].text == "PANZER  Claw returning" && has(lines, "can no longer grab", Tone::plain) && !mentions(lines, "Claw: cooldown"),
          "returning claw");

    p = chasing();
    p.fail_count = 2;
    check(has(panzer::describe(p, 600, true), "2 / 3 failed checks", Tone::warn), "path failures");
    check(has(panzer::describe(p, 2500, true), "Over 2100 away", Tone::warn), "far jump");

    p = chasing();
    p.state = 99;
    check(panzer::describe(p, -1, true)[0].text == "PANZER  ", "unknown state is not indexed out of range");

    // Slots.
    panzer::View view;
    check(panzer::slot_for(view, 40, 5000) == 0 && panzer::find(view, 40, 5000) == -1, "empty view");
    view.panzers[0].number = 40;
    view.panzers[0].updated = 4900;
    view.panzers[1].number = 41;
    view.panzers[1].updated = 4950;
    check(panzer::slot_for(view, 41, 5000) == 1 && panzer::find(view, 40, 5000) == 0, "own slot");
    check(panzer::slot_for(view, 42, 5000) == 2, "new Panzer takes a free slot");
    check(panzer::find(view, 40, 6000) == -1 && panzer::slot_for(view, 42, 6000) == 0, "stale slots are reused");
    check(panzer::zone(panzer::jaw) == panzer::Zone::head && panzer::zone(panzer::elbow_le) == panzer::Zone::claw_arm &&
              panzer::zone(panzer::elbow_ri) == panzer::Zone::body && panzer::zone(panzer::powersupply) == panzer::Zone::core,
          "hit zones");

    std::printf("Panzer aid checks: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
