#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <plutonium_sdk.hpp>
#include "tank_aid.hpp"
#include <atomic>
#include <mutex>
#include "gsc_args.hpp"

namespace tank
{
    namespace
    {
        std::mutex guard;
        std::atomic<bool> ready{false};
        View current;

        void tank_impl()
        {
            gsc_args::Arguments args;
            int moving = 0, aboard = 0, counted = 0;
            View view;
            if (!args.capture(7) || !args.vector(0, view.nodes[0]) || !args.vector(1, view.nodes[1]) || !args.vector(2, view.nodes[2]) ||
                !args.vector(3, view.tank) || !args.integer(4, moving) || !args.integer(5, aboard) || !args.integer(6, counted) ||
                !args.unchanged())
                return;
            if (moving < 0 || moving > 1 || aboard < 0 || aboard > 1 || counted < 0 || counted > 1) return;
            view.moving = moving == 1;
            view.aboard = aboard == 1;
            view.counted = counted == 1;
            view.updated = GetTickCount64();
            std::lock_guard lock(guard);
            current = view;
        }

        void PLUTONIUM_CALLBACK tank_callback() noexcept
        {
            if (!ready.load()) return;
            try
            {
                tank_impl();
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
        api->gsc()->register_function("GnosisTank", tank_callback);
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
} // namespace tank
