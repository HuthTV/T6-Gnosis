#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <plutonium_sdk.hpp>
#include "panzer_aid.hpp"
#include <atomic>
#include <mutex>
#include "gsc_args.hpp"

namespace panzer
{
    namespace
    {
        std::mutex guard;
        std::atomic<bool> ready{false};
        View current;

        bool angles_ok(nav::Vec3 a) { return std::abs(a.x) <= 720 && std::abs(a.y) <= 720 && std::abs(a.z) <= 720; }

        void state_impl()
        {
            gsc_args::Arguments args;
            Panzer s;
            if (!args.capture(8) || !args.integer(0, s.number) || !args.integer(1, s.state) || !args.integer(2, s.flags) ||
                !args.number(3, s.health) || !args.number(4, s.maxhealth) || !args.integer(5, s.claw_ms) || !args.integer(6, s.flame_ms) ||
                !args.integer(7, s.fail_count) || !args.unchanged())
                return;
            if (s.number < 0 || s.number >= 1024 || s.state < unknown || s.state >= state_count || s.flags < 0 || (s.flags & ~flag_mask) ||
                s.health < -100000 || s.health > 1000000 || s.maxhealth < 0 || s.maxhealth > 1000000 || s.fail_count < 0 ||
                s.fail_count > 1000)
                return;
            // last_*_time start undefined (0 here) and grow stale, so clamp the cooldowns.
            s.claw_ms = std::clamp(s.claw_ms, -100000, claw_cooldown);
            s.flame_ms = std::clamp(s.flame_ms, -100000, flame_cooldown);
            const auto now = GetTickCount64();
            std::lock_guard lock(guard);
            const int slot = slot_for(current, s.number, now);
            if (slot < 0) return;
            auto& p = current.panzers[static_cast<std::size_t>(slot)];
            if (p.number != s.number) p = Panzer{};
            p.number = s.number;
            p.state = s.state;
            p.flags = s.flags;
            p.health = s.health;
            p.maxhealth = s.maxhealth;
            p.claw_ms = s.claw_ms;
            p.flame_ms = s.flame_ms;
            p.fail_count = s.fail_count;
            p.updated = now;
        }

        void parts_impl()
        {
            gsc_args::Arguments args;
            int number = 0, armor = 0;
            float v[8]{};
            if (!args.capture(10) || !args.integer(0, number)) return;
            for (unsigned i = 0; i < 8; ++i)
                if (!args.number(i + 1, v[i])) return;
            if (!args.integer(9, armor) || !args.unchanged()) return;
            for (unsigned i = 0; i < 8; ++i)
                if (v[i] < -1 || v[i] > 1000000) return;
            if (armor < 0 || armor > 6 * 64 + 63) return;
            const auto now = GetTickCount64();
            std::lock_guard lock(guard);
            const int slot = find(current, number, now);
            if (slot < 0) return;
            auto& p = current.panzers[static_cast<std::size_t>(slot)];
            p.helmet = v[0];
            p.helmet_need = v[1];
            p.cap_damage = v[2];
            p.cap_need = v[3];
            p.core_damage = v[4];
            p.core_need = v[5];
            p.explosive = v[6];
            p.cancel = v[7];
            p.armor = armor;
            p.parts_updated = now;
        }

        void aim_impl()
        {
            gsc_args::Arguments args;
            int number = 0;
            nav::Vec3 v[8]{};
            if (!args.capture(9) || !args.integer(0, number)) return;
            for (unsigned i = 0; i < 8; ++i)
                if (!args.vector(i + 1, v[i])) return;
            if (!args.unchanged() || !angles_ok(v[1]) || !angles_ok(v[4]) || !angles_ok(v[7])) return;
            const auto now = GetTickCount64();
            std::lock_guard lock(guard);
            const int slot = find(current, number, now);
            if (slot < 0) return;
            auto& p = current.panzers[static_cast<std::size_t>(slot)];
            p.origin = v[0];
            p.angles = v[1];
            p.target = v[2];
            p.flame_tag = v[3];
            p.flame_angles = v[4];
            p.claw = v[5];
            p.trigger_origin = v[6];
            p.trigger_angles = v[7];
            p.aim_updated = now;
        }

        void goal_impl()
        {
            gsc_args::Arguments args;
            int number = 0, has_jump = 0;
            nav::Vec3 jump, wrist;
            if (!args.capture(4) || !args.integer(0, number) || !args.vector(1, jump) || !args.integer(2, has_jump) ||
                !args.vector(3, wrist) || !args.unchanged() || has_jump < 0 || has_jump > 1)
                return;
            const auto now = GetTickCount64();
            std::lock_guard lock(guard);
            const int slot = find(current, number, now);
            if (slot < 0) return;
            auto& p = current.panzers[static_cast<std::size_t>(slot)];
            p.jump = jump;
            p.has_jump = has_jump == 1;
            p.wrist = wrist;
            p.goal_updated = now;
        }

        void bones_impl()
        {
            gsc_args::Arguments args;
            int number = 0, first = 0;
            nav::Vec3 v[8]{};
            if (!args.capture(10) || !args.integer(0, number) || !args.integer(1, first)) return;
            for (unsigned i = 0; i < 8; ++i)
                if (!args.vector(i + 2, v[i])) return;
            if (!args.unchanged() || first < 0 || first >= bone_count || first % 4) return;
            for (unsigned k = 0; k < 4; ++k)
                if (!angles_ok(v[k * 2 + 1])) return;
            const auto now = GetTickCount64();
            std::lock_guard lock(guard);
            const int slot = find(current, number, now);
            if (slot < 0) return;
            auto& p = current.panzers[static_cast<std::size_t>(slot)];
            for (unsigned k = 0; k < 4 && first + static_cast<int>(k) < bone_count; ++k)
            {
                p.bone_origin[static_cast<std::size_t>(first) + k] = v[k * 2];
                p.bone_angles[static_cast<std::size_t>(first) + k] = v[k * 2 + 1];
            }
            p.bones_updated[static_cast<std::size_t>(first / 4)] = now;
        }

        void trigger_impl()
        {
            gsc_args::Arguments args;
            nav::Vec3 mins, maxs;
            if (!args.capture(2) || !args.vector(0, mins) || !args.vector(1, maxs) || !args.unchanged()) return;
            // A brush trigger around its own origin, at most a few hundred units across.
            if (!(mins.x < maxs.x && mins.y < maxs.y && mins.z < maxs.z) || maxs.x - mins.x > 1024 || maxs.y - mins.y > 1024 ||
                maxs.z - mins.z > 1024)
                return;
            std::lock_guard lock(guard);
            current.trigger_mins = mins;
            current.trigger_maxs = maxs;
            current.trigger_updated = GetTickCount64();
        }

        template<void (*Callback)()> void invoke() noexcept
        {
            if (!ready.load()) return;
            try
            {
                Callback();
            }
            catch (...)
            {
                clear();
            }
        }

        void PLUTONIUM_CALLBACK state_callback() { invoke<state_impl>(); }

        void PLUTONIUM_CALLBACK parts_callback() { invoke<parts_impl>(); }

        void PLUTONIUM_CALLBACK aim_callback() { invoke<aim_impl>(); }

        void PLUTONIUM_CALLBACK goal_callback() { invoke<goal_impl>(); }

        void PLUTONIUM_CALLBACK bones_callback() { invoke<bones_impl>(); }

        void PLUTONIUM_CALLBACK trigger_callback() { invoke<trigger_impl>(); }
    } // namespace

    bool startup(plutonium::sdk::v1::iinterface* api)
    {
        ready = false;
        clear();
        if (!api) return false;
        // Registered before the check, as in mob_aid. Mismatched builds ignore the calls.
        api->gsc()->register_function("GnosisPanzerState", state_callback);
        api->gsc()->register_function("GnosisPanzerParts", parts_callback);
        api->gsc()->register_function("GnosisPanzerAim", aim_callback);
        api->gsc()->register_function("GnosisPanzerGoal", goal_callback);
        api->gsc()->register_function("GnosisPanzerBones", bones_callback);
        api->gsc()->register_function("GnosisPanzerTrigger", trigger_callback);
        ready = gsc_args::bindings_match();
        return ready;
    }

    void clear()
    {
        std::lock_guard lock(guard);
        current = View{};
    }

    View snapshot()
    {
        std::lock_guard lock(guard);
        return current;
    }
} // namespace panzer
