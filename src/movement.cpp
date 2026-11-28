#define WIN32_LEAN_AND_MEAN
#include "movement.hpp"
#include "jump_timing.hpp"
#include <MinHook.h>
#include <array>
#include <cmath>
#include <cstring>

namespace movement
{
    namespace
    {
        using Move = void(__cdecl*)(unsigned char*);
        Move original = nullptr;

        constexpr uintptr_t address = 0x944B30;
        SRWLOCK lock = SRWLOCK_INIT;

        bool installed = false;
        Hud display;
        const unsigned char* player = nullptr;
        int newest = -1;
        timing::Tracker tracker;

        // Strafe trainer state (game thread, under the lock).
        Trainer coach;
        std::array<int, 120> recent_msec{};
        std::array<signed char, 300> checks{}; // 1 exact, -1 off by one, 0 none
        unsigned msec_slot = 0, check_slot = 0;
        int job_id = 0;
        GradeJob building;
        bool building_air = false, building_active = false;
        int ground_since = 0;       // command time of the last landing
        bool ground_sprint = false; // sprinted since that landing
        float landing_speed = 0;    // speed just before the last landing

        struct Input
        {
            unsigned char* ps;
            int time, ground, flags, forward, old_forward, right, command_time;
            float speed, vx, vy;
            unsigned long long buttons, old_buttons;
        };

        int integer(const unsigned char* p, int offset) { return *reinterpret_cast<const int*>(p + offset); }

        int stamina(const unsigned char* ps) { return reinterpret_cast<int(__cdecl*)(const void*, int)>(0x468770)(ps, integer(ps, 0)); }

        bool read(unsigned char* pm, Input& s)
        {
            __try
            {
                const auto cg = *reinterpret_cast<const unsigned char* const*>(0x1113F9C);
                s.ps = *reinterpret_cast<unsigned char**>(pm);
                if (!cg || s.ps != cg + 0x480A8) return false;
                s.time = integer(pm, 4);
                s.buttons = *reinterpret_cast<const unsigned long long*>(pm + 8);
                s.old_buttons = *reinterpret_cast<const unsigned long long*>(pm + 0x44);
                // Local t6zm.exe: PM_Move 0x944E34 compares signed cmd/oldcmd axes at +0x28/+0x64.
                s.forward = *reinterpret_cast<const signed char*>(pm + 0x28);
                s.old_forward = *reinterpret_cast<const signed char*>(pm + 0x64);
                s.right = *reinterpret_cast<const signed char*>(pm + 0x29);
                s.command_time = integer(s.ps, 0);
                s.vx = *reinterpret_cast<const float*>(s.ps + 0x34);
                s.vy = *reinterpret_cast<const float*>(s.ps + 0x38);
                s.ground = integer(s.ps, 0xA4);
                s.flags = integer(s.ps, 0xC);
                s.speed = std::hypot(*reinterpret_cast<const float*>(s.ps + 0x34), *reinterpret_cast<const float*>(s.ps + 0x38));
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return false;
            }
        }

        void reset(int)
        {
            AcquireSRWLockExclusive(&lock);
            player = nullptr;
            newest = -1;
            tracker.reset();
            display = {};
            coach = {};
            checks = {};
            recent_msec = {};
            building_active = false;
            landing_speed = 0;
            ReleaseSRWLockExclusive(&lock);
        }

        // Strafe trainer bookkeeping for one new move (lock held). Player state offsets live 2026-11-25:
        // yaw +0x1FC, speed int +0x94, pm_flags +0xC (sprint 0x8000, ADS 0x40), see research/CLAUDE.md.
        void coach_move(const Input& in)
        {
            const unsigned char* ps = in.ps;
            const int msec = in.time - in.command_time;
            if (msec <= 0 || msec > 200) return;
            const int flags = integer(ps, 0xC);
            strafe::Input move{};
            move.msec = msec;
            move.forward = in.forward;
            move.right = in.right;
            move.ground = in.ground != 1023;
            move.sprint = (flags & 0x8000) != 0;
            move.ads = (flags & 0x40) != 0;
            move.speed = static_cast<float>(integer(ps, 0x94));
            const float yaw = *reinterpret_cast<const float*>(ps + 0x1FC);
            const strafe::Velocity before{in.vx, in.vy};
            const strafe::Velocity after{*reinterpret_cast<const float*>(ps + 0x34), *reinterpret_cast<const float*>(ps + 0x38)};
            const bool ground_after = integer(ps, 0xA4) != 1023;
            const auto now = GetTickCount64();

            // Self-check on free air moves: the model must give the engine's result. A larger difference means a
            // wall or another surface took part, which is contact, not a model error.
            if (move.ground == ground_after && move.moving())
            {
                const auto predicted = strafe::step(before, strafe::wish_yaw_for_view(yaw, move), move);
                const float dx = std::abs(predicted.x - after.x), dy = std::abs(predicted.y - after.y);
                if (dx > 3 || dy > 3)
                    coach.contact_until = now + 300;
                else if (!move.ground)
                    checks[check_slot++ % checks.size()] = (dx == 0 && dy == 0) ? 1 : (dx <= 1 && dy <= 1 ? -1 : 0);
            }
            coach.model_checked = coach.model_exact = 0;
            for (const auto value : checks)
            {
                coach.model_checked += value != 0;
                coach.model_exact += value == 1;
            }

            // Usual msec over the last 120 moves.
            recent_msec[msec_slot++ % recent_msec.size()] = msec;
            int best = msec, best_count = 0, total = 0;
            for (const int candidate : recent_msec)
            {
                if (!candidate) continue;
                ++total;
                int count = 0;
                for (const int other : recent_msec)
                    count += other == candidate;
                if (count > best_count)
                {
                    best_count = count;
                    best = candidate;
                }
            }
            coach.usual_msec = best;
            coach.usual_share = total ? best_count * 100 / total : 100;

            // Grade jobs: a jump runs from leaving the ground to landing (at least 8 moves, half of them strafing).
            // A takeoff is the ground strafe right before the jump: only the unbroken strafing moves at the end of
            // the ground run count (at least 4), so a sprint or sprint cancel before it does not hide the grade.
            // A bunny hop: back in the air within 200 ms of landing without sprinting. It gets its own readout (time on
            // the ground and the speed kept) and is not graded as a takeoff.
            if (move.ground && building_active && !building_air) ground_sprint |= move.sprint;
            if (move.ground != ground_after || !building_active || building_air == move.ground)
            {
                const bool leaving_ground = building_active && !building.air && !ground_after;
                const bool bhop = leaving_ground && in.time - ground_since <= 200 && !ground_sprint && landing_speed > 0;
                if (bhop)
                {
                    coach.bhop = {++job_id, in.time - ground_since, landing_speed, before.speed(), now};
                }
                const std::size_t needed = building.air ? 8 : 4;
                if (!bhop && building_active && building.moves.size() >= needed &&
                    building.strafing * 2 >= static_cast<int>(building.moves.size()))
                {
                    building.actual = before.speed();
                    building.finished = now;
                    building.id = ++job_id;
                    (building.air ? coach.jump : coach.run_up) = building;
                }
                if (building_active && building.air && ground_after) landing_speed = before.speed();
                if (ground_after)
                {
                    ground_since = in.time;
                    ground_sprint = false;
                }
                building = {};
                building.air = !ground_after;
                building.start = after;
                building_air = !ground_after;
                building_active = true;
            }
            else if (!building.air && !move.strafing())
            {
                // Not strafing on the ground: the takeoff strafe starts again after this move.
                building.moves.clear();
                building.strafing = 0;
                building.start = after;
            }
            else if (building.moves.size() < 600)
            {
                building.moves.push_back(move);
                building.strafing += move.strafing();
            }

            coach.valid = true;
            coach.before = before;
            coach.last = move;
            coach.velocity = after;
            coach.input = move;
            coach.input.ground = ground_after;
            coach.input.msec = coach.usual_msec;
            coach.view_yaw = yaw;
            coach.updated = now;
        }

        void __cdecl hook(unsigned char* pm)
        {
            Input input{};
            const bool local = read(pm, input);
            original(pm);
            if (!local) return;
            AcquireSRWLockExclusive(&lock);
            if (player != input.ps)
            {
                player = input.ps;
                newest = -1;
                tracker.reset();
                display = {};
            }
            if (input.time >= newest)
            {
                display.visible = integer(input.ps, 4) == 0;
                display.speed =
                    std::hypot(*reinterpret_cast<const float*>(input.ps + 0x34), *reinterpret_cast<const float*>(input.ps + 0x38));
                display.capacity = static_cast<float>(reinterpret_cast<int(__cdecl*)(const void*)>(0x48C440)(input.ps));
                display.remaining = static_cast<float>(stamina(input.ps));
                display.threshold = reinterpret_cast<float(__cdecl*)()>(0x7306C0)() * 1000.0f;
                display.longer_sprint = (integer(input.ps, 0x54C) & 32) != 0;
                display.updated = GetTickCount64();
            }
            if (input.time <= newest)
            {
                ReleaseSRWLockExclusive(&lock);
                return;
            }
            newest = input.time;
            coach_move(input);
            const int ground_after = integer(input.ps, 0xA4);
            const float vz = *reinterpret_cast<const float*>(input.ps + 0x3C);
            const bool jumped = input.ground != 1023 && ground_after == 1023 && vz > 0 && (input.buttons & (1ull << 21));
            if (jumped)
            {
                display.jump_speed = display.speed;
                display.has_cancel_delta = false;
            }
            // Melee command bit 29: local meleebuttonpressed builtin 0x4316C6-0x4316DD.
            // ADS command bit 20: local adsbuttonpressed builtin 0x5F6436-0x5F644D.
            timing::Sample sample{input.time,    input.buttons,     input.old_buttons,
                                  input.forward, input.old_forward, (input.flags & 0x8000) != 0,
                                  jumped,        input.speed};
            if (tracker.update(sample)) display.cancel_delta = display.speed - tracker.action_speed;
            display.has_cancel_delta = tracker.has_cancel_delta;
            display.steps = tracker.steps;
            display.milliseconds = tracker.milliseconds;
            ReleaseSRWLockExclusive(&lock);
        }
    } // namespace

    Hud hud()
    {
        AcquireSRWLockShared(&lock);
        const auto value = display;
        ReleaseSRWLockShared(&lock);
        return value;
    }

    Trainer trainer()
    {
        AcquireSRWLockShared(&lock);
        const auto value = coach;
        ReleaseSRWLockShared(&lock);
        return value;
    }

    void startup(plutonium::sdk::iinterface* api)
    {
        api->callbacks()->on_game_shutdown(reset);
        if (std::memcmp(reinterpret_cast<void*>(address), "\x55\x8B\xEC\x83\xE4\xF0", 6)) return;
        installed = MH_CreateHook(reinterpret_cast<void*>(address), hook, reinterpret_cast<void**>(&original)) == MH_OK;
        if (installed) installed = MH_EnableHook(reinterpret_cast<void*>(address)) == MH_OK;
        if (!installed) api->logging()->info("[T6 Gnosis] Movement HUD unavailable on this game build.");
    }

    void shutdown()
    {
        if (installed)
        {
            MH_DisableHook(reinterpret_cast<void*>(address));
            MH_RemoveHook(reinterpret_cast<void*>(address));
        }
        reset(0);
    }
} // namespace movement
