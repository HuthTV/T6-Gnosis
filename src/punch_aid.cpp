#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <plutonium_sdk.hpp>
#include "punch_aid.hpp"
#include <atomic>
#include <mutex>
#include "gsc_args.hpp"

namespace punch
{
    namespace
    {
        std::mutex guard;
        std::atomic<bool> ready{false};
        View current;

        bool plausible(nav::Vec3 v) { return nav::finite(v) && std::abs(v.x) < 100000 && std::abs(v.y) < 100000 && std::abs(v.z) < 100000; }

        void state_impl()
        {
            gsc_args::Arguments args;
            int element = 0, gate = 0;
            if (!args.capture(2) || !args.integer(0, element) || !args.integer(1, gate) || !args.unchanged()) return;
            if (element < none || element >= element_count || gate < gate_ready || gate >= gate_count) return;
            std::lock_guard lock(guard);
            current.element = element;
            current.gate = gate;
            current.state_updated = GetTickCount64();
        }

        void punch_impl()
        {
            gsc_args::Arguments args;
            Event e;
            int flags = 0;
            if (!args.capture(5) || !args.vector(0, e.origin) || !args.number(1, e.yaw) || !args.number(2, e.press_yaw) ||
                !args.integer(3, e.element) || !args.integer(4, flags) || !args.unchanged())
                return;
            if (!plausible(e.origin) || !std::isfinite(e.yaw) || !std::isfinite(e.press_yaw) || std::abs(e.yaw) > 360 ||
                std::abs(e.press_yaw) > 360 || e.element < none || e.element >= element_count || flags < 0 || flags > 1)
                return;
            e.shield = flags == 1;
            e.at = GetTickCount64();
            flat_floor(e);
            std::lock_guard lock(guard);
            e.seq = current.event.seq + 1;
            current.event = e;
        }

        void floor_impl()
        {
            gsc_args::Arguments args;
            int index = 0;
            nav::Vec3 at;
            if (!args.capture(2) || !args.integer(0, index) || !args.vector(1, at) || !args.unchanged()) return;
            if (index < 0 || index >= 2 * floor_steps || !plausible(at)) return;
            std::lock_guard lock(guard);
            auto& e = current.event;
            if (!e.seq || e.shield) return;
            const auto& o = e.origin;
            // A traced point must stay near the arc it belongs to (a stray hit far below stays flat).
            if (std::abs(at.z - o.z) > 120) return;
            e.floor[static_cast<std::size_t>(index)] = at;
        }

        void zombie_impl()
        {
            gsc_args::Arguments args;
            int index = 0, outcome = 0;
            nav::Vec3 origin;
            if (!args.capture(3) || !args.integer(0, index) || !args.vector(1, origin) || !args.integer(2, outcome) || !args.unchanged())
                return;
            if (index < 0 || index >= max_zombies || !plausible(origin) || outcome < unhurt || outcome > killed) return;
            std::lock_guard lock(guard);
            auto& e = current.event;
            if (!e.seq || e.shield) return;
            e.zombies[static_cast<std::size_t>(index)] = Zombie{origin, outcome};
            if (index + 1 > e.count) e.count = index + 1;
        }

        template<void (*impl)()> void PLUTONIUM_CALLBACK callback() noexcept
        {
            if (!ready.load()) return;
            try
            {
                impl();
            }
            catch (...)
            {
                clear();
            }
        }
    } // namespace

    bool startup(plutonium::sdk::v1::iinterface* api)
    {
        ready = false;
        clear();
        if (!api) return false;
        // Registered before the check, as in staff_aid. Mismatched builds ignore the calls.
        api->gsc()->register_function("GnosisPunchState", callback<state_impl>);
        api->gsc()->register_function("GnosisPunch", callback<punch_impl>);
        api->gsc()->register_function("GnosisPunchZombie", callback<zombie_impl>);
        api->gsc()->register_function("GnosisPunchFloor", callback<floor_impl>);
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
} // namespace punch
