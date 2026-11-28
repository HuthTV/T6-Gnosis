#pragma once
#include <array>
#include <cstdint>
#include "navigation.hpp"

namespace plutonium::sdk::v1
{
    class iinterface;
}

// Origins tank and Samantha's lightning staff clue. Vanilla (zm_tomb_tank tank_drop_powerups):
// every 2 s while the tank moves, for each of its three powerup drop nodes (vehicle nodes
// tank_powerup_drop_1..3) within 500 units of the tank in 2D, with a rider zombies may target
// (get_players_on_tank(1): a player in zombie blood has ignoreme set and does not count), it
// sends sam_clue_tank, unless every lightning staff part is found and a drop is due (then it
// drops a powerup instead). zm_tomb_vo watch_one_shot_samantha_clue takes the notify, waits
// 10 s and plays the lightning clue if a player is in zombie blood.
// The GSC helper (gnosis_tank_aid) publishes at 20 Hz:
//   GnosisTank( node1, node2, node3, tank, moving, aboard, counted )
// aboard: the player rides the tank (b_already_on_tank and is_player_valid). counted: aboard
// and not ignoreme, the rider the clue check accepts.
namespace tank
{
    inline constexpr float clue_radius = 500;
    inline constexpr int node_count = 3;
    inline constexpr std::uint64_t live_ms = 250;

    struct View
    {
        std::array<nav::Vec3, node_count> nodes{};
        nav::Vec3 tank;
        bool moving = false, aboard = false, counted = false;
        std::uint64_t updated = 0;
    };

    inline bool fresh(const View& view, std::uint64_t now)
    {
        return view.updated && now >= view.updated && now - view.updated <= live_ms;
    }

    inline bool inside(const View& view, int node)
    {
        const auto d = view.tank - view.nodes[static_cast<std::size_t>(node)];
        return d.x * d.x + d.y * d.y < clue_radius * clue_radius;
    }

    // What the clue check would do for this node right now: idle (tank outside), held (tank
    // inside but not moving or no rider that counts), sending (the next 2 s tick sends the clue).
    enum class State
    {
        idle,
        held,
        sending
    };

    inline State state(const View& view, int node)
    {
        if (!inside(view, node)) return State::idle;
        return view.moving && view.counted ? State::sending : State::held;
    }

    bool startup(plutonium::sdk::v1::iinterface* api);
    void clear();
    View snapshot();
} // namespace tank
