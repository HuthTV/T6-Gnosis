#pragma once
#include <Windows.h>
#include "jump_timing.hpp"
#include "strafe_model.hpp"
#include <vector>
#include <plutonium_sdk.hpp>

// Movement HUD data (stamina bar, speedometer, jump stats). A MinHook detour on the
// engine's player-move function (PM_Move, prologue-checked before hooking) samples the
// local player's state each move. Reverse-engineered engine access, not an SDK API.
namespace movement
{
    struct Hud
    {
        bool visible = false, longer_sprint = false;
        float speed = 0, remaining = 0, capacity = 0, threshold = 1000;
        float jump_speed = -1, cancel_delta = 0;
        bool has_cancel_delta = false;
        int steps = -1, milliseconds = 0;
        ULONGLONG updated = 0;
    };

    // Strafe trainer input: the latest local move, the model self-check and finished jumps or run-ups to grade.
    struct GradeJob
    {
        int id = 0;
        bool air = true;
        strafe::Velocity start;
        std::vector<strafe::Input> moves;
        float actual = 0;
        int strafing = 0; // moves with W+A or W+D held
        ULONGLONG finished = 0;
    };

    // A bunny hop: landing and jumping again within 200 ms without sprinting.
    struct Bhop
    {
        int id = 0, ground_ms = 0;
        float landing = 0, takeoff = 0; // speed just before landing and when leaving the ground again
        ULONGLONG finished = 0;
    };

    struct Trainer
    {
        bool valid = false;
        strafe::Velocity velocity; // after the latest move
        strafe::Input input;       // that move's keys and state, msec replaced by the usual msec
        float view_yaw = 0;
        int usual_msec = 0, usual_share = 100;  // most common msec of the last 120 moves and its share in %
        int model_checked = 0, model_exact = 0; // free air moves (no contact) in the last 300 checks
        ULONGLONG contact_until = 0;            // a wall or another surface changed the velocity
        strafe::Velocity before;                // before the latest move
        strafe::Input last;                     // the latest move as it ran (real msec, ground at its start)
        Bhop bhop;                              // latest bunny hop
        GradeJob jump, run_up;                  // latest finished strafe jump (air) and run-up (ground)
        ULONGLONG updated = 0;
    };

    // Latest sample, copied under the lock (render thread).
    Hud hud();
    Trainer trainer();
    // Installs the hook. Needs MinHook initialized (overlay::startup does that).
    void startup(plutonium::sdk::iinterface*);
    void shutdown();
} // namespace movement
