// The F8 menu: one section per feature, map-specific sections only on their map.
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include "overlay_shared.hpp"
#include "movement.hpp"
#include "version.hpp"

namespace overlay
{
    namespace
    {
        // Hover help for the item just drawn.
        void tip(const char* text)
        {
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::BeginTooltip();
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
                ImGui::TextUnformatted(text);
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
        }

        // Full-width radius slider. The label lives in the format, with the derived height.
        void radius_slider(const char* id, float* value, float lo, float hi, float share = vertical_share)
        {
            char format[64]{};
            std::snprintf(format, sizeof(format), "Radius %%.0f  (+/- %.0f height)", *value * share);
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderFloat(id, value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
        }

        // Section header. status, when given, is drawn right-aligned on the bar in the
        // disabled-text colour.
        bool section(const char* name, bool open = true, const char* status = nullptr)
        {
            const bool shown = ImGui::CollapsingHeader(name, open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            if (status && *status)
            {
                const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
                const auto size = ImGui::CalcTextSize(status);
                ImGui::GetWindowDrawList()->AddText(
                    ImVec2(hi.x - size.x - ImGui::GetStyle().FramePadding.x * 2, lo.y + (hi.y - lo.y - size.y) * 0.5f),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), status);
            }
            return shown;
        }
    } // namespace

    // Menu layout (user request 2026-10-13): master switch, map-specific aids, Movement
    // HUD, Zombies (wallhack + despawn), Spawns, Collision, Triggers, then NAV and quick
    // controls. Long explanations are tooltips. Finer options in the sections themselves.
    void menu(const FrameInfo& frame)
    {
        const auto display = ImGui::GetIO().DisplaySize;
        const ImVec2 size(std::max(300.0f, std::min(560.0f, display.x - 40)), std::max(280.0f, std::min(900.0f, display.y - 80)));
        // Position and size persist in T6Gnosis.cfg (menu_x/y/w/h). Reset restores the defaults.
        const bool reset = take_window_reset();
        const ImGuiCond placement = reset ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
        const bool saved_place = !reset && settings.menu_w > 0 && settings.menu_h > 0;
        ImGui::SetNextWindowSize(saved_place ? ImVec2(settings.menu_w, settings.menu_h) : size, placement);
        ImGui::SetNextWindowPos(saved_place ? ImVec2(settings.menu_x, settings.menu_y)
                                            : ImVec2(50, std::max(25.0f, std::min(120.0f, display.y - size.y - 25))),
                                placement);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
        if (ImGui::Begin("T6 Gnosis " GNOSIS_VERSION "###T6 Gnosis", &menu_open, ImGuiWindowFlags_NoCollapse))
        {
            const auto place = ImGui::GetWindowPos(), extent = ImGui::GetWindowSize();
            settings.menu_x = place.x;
            settings.menu_y = place.y;
            settings.menu_w = extent.x;
            settings.menu_h = extent.y;
            // Master switch: everything below draws only while it is on.
            ImGui::PushStyleColor(ImGuiCol_Button, settings.visible ? ImVec4(0.16f, 0.55f, 0.30f, 1) : ImVec4(0.35f, 0.30f, 0.40f, 1));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  settings.visible ? ImVec4(0.22f, 0.66f, 0.38f, 1) : ImVec4(0.45f, 0.38f, 0.52f, 1));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                                  settings.visible ? ImVec4(0.27f, 0.75f, 0.44f, 1) : ImVec4(0.52f, 0.44f, 0.60f, 1));
            const float reset_width = ImGui::CalcTextSize("Reset").x + ImGui::GetStyle().FramePadding.x * 4;
            if (ImGui::Button(settings.visible ? "OVERLAY ON" : "OVERLAY OFF",
                              ImVec2(-(reset_width + ImGui::GetStyle().ItemSpacing.x), 34)))
                settings.visible = !settings.visible;
            ImGui::PopStyleColor(3);
            tip("Master switch for everything T6 Gnosis draws. The settings below are kept while it is off.");
            ImGui::SameLine();
            if (ImGui::Button("Reset", ImVec2(reset_width, 34))) ImGui::OpenPopup("Reset settings");
            tip("Restore every setting, quick-control key and the menu's size and position to the defaults.");
            if (ImGui::BeginPopup("Reset settings"))
            {
                ImGui::TextUnformatted("Reset all settings to defaults?");
                if (ImGui::Button("Reset", ImVec2(90, 0)))
                {
                    reset_settings();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel", ImVec2(90, 0))) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            ImGui::Spacing();
            ImGui::BeginDisabled(!settings.visible);

            // Avogadro section first on TranZit (user request 2026-10-30).
            const bool transit = frame.graph && frame.graph->map == "maps/mp/zm_transit.d3dbsp";
            if (transit && section("Avogadro (TranZit)"))
            {
                ImGui::Checkbox("Avogadro aid", &settings.avogadro_aid);
                tip("His state, hits and shield, and what he does next (phase dash cooldown, the three bolt conditions, when he leaves), over his head when he is near, else at the top of the screen. In the storm cloud the spots he can land on are marked. The bolt wedge at his feet: he can only fire with you 120-600 units away inside it. Classic TranZit only; he waits in the power station chamber until the power is on.");
                ImGui::SameLine();
                ImGui::Checkbox("Spawn locations", &settings.avogadro_spawns);
                tip("Every avogadro_location, his own landing spots (not zombie spawns), through walls. Bright with a beam: where he can land from the storm right now.");
                if (settings.avogadro_aid)
                {
                    ImGui::Checkbox("Dashes", &settings.avogadro_dashes);
                    tip("The 12 phase dashes his next roll picks from (forward, left, right, back; 3 lengths each), where the game's own check puts them from his current facing: yellow fits, red cross does not. Bright once the 2 s cooldown is over; then each 0.1 s he picks one at random and dashes only if it fits. He turns toward you as a dash starts, so the real dash can swing toward you.");
                    ImGui::SameLine();
                    ImGui::Checkbox("Route", &settings.avogadro_route);
                    tip("The route the engine planned for him over the NAV graph: the same pathing as ordinary zombies. A hollow ring marks where a long route is cut; the rest is planned as he walks.");
                    ImGui::SameLine();
                    ImGui::Checkbox("Keep text at top", &settings.avogadro_locked);
                    tip("Always show his lines at the top of the screen, never over his head.");
                    if (!settings.avogadro_locked)
                    {
                        ImGui::SetNextItemWidth(-1);
                        ImGui::SliderFloat("##avogadro_radius", &settings.avogadro_range, 200, 8000, "Over his head within %.0f units",
                                           ImGuiSliderFlags_AlwaysClamp);
                    }
                }
            }

            const bool origins = frame.graph && frame.graph->map == "maps/mp/zm_tomb.d3dbsp";
            if (origins && section("Origins puzzle aids"))
            {
                ImGui::Checkbox("Wind puzzle aid", &settings.wind_aid);
                tip("Wind puzzle 2 only. Boxes: green solved, red unsolved, yellow ignoring hits; arrow toward the destination. Ring: where the held wind staff's shot would land; green solves, red fails, yellow uncertain, gray miss.");
                if (settings.wind_aid)
                {
                    ImGui::SameLine();
                    ImGui::Checkbox("Details##wind", &settings.wind_details);
                    tip("Verdict and live numbers.");
                }
                ImGui::Checkbox("Fire puzzle aid", &settings.fire_aid);
                tip("Rings: where the fire staff's main shot and two side shots explode, whenever the fire staff is held (also upgraded, uncharged). During fire puzzle 2 only, spheres: the 64-unit torch hitboxes; green correct lit, orange correct unlit, red wrong lit, gray wrong unlit, and the rings turn green when a shot lights a correct torch, red a wrong torch, yellow ignored, gray nothing.");
                if (settings.fire_aid)
                {
                    ImGui::SameLine();
                    ImGui::Checkbox("Details##fire", &settings.fire_details);
                    tip("Summary line and live numbers.");
                }
                ImGui::Checkbox("Robot footstep clue radius", &settings.robot_steps);
                tip("For the walking robot with the hatch (the wind staff robot): the floor is tinted where its next big step tags you. Standing there 0.2 s after that step lands, alive and outside every robot head, sends Samantha's wind staff clue (the game tests 1500 units in 3D from the foot to your feet, so the tint follows trenches, bridges and slopes, and only floor inside the playable area is tinted). Amber: the next step, filling in as it nears, with a bright edge. Faint amber: the step after it. Red flash: a step landing. Steps that cannot reach walkable ground are left out, and the intro walk at game start shows none (no clue can play then). Needs the in-frame drawing (the scene depth).");
                if (settings.robot_steps)
                {
                    ImGui::SameLine();
                    ImGui::Checkbox("Details##robot", &settings.robot_details);
                    tip("Distance to the nearest foot, the route's step count and how far the last step landed from its recorded spot, each step's distance and whether the game sent the clue, and the clue's 10 s wait before it checks for zombie blood (the helper's copy of that wait).");
                }
                ImGui::Checkbox("Tank clue range", &settings.tank_clue);
                tip("The floor within 500 units (flat distance, height ignored) of each of the tank's three powerup drop nodes. Every 2 s while the tank moves with its centre inside one of these circles and you ride it, the game sends Samantha's lightning staff clue, which checks for zombie blood 10 s later. A rider in zombie blood does not count (zombie blood makes zombies ignore you, and the tank's check skips ignored riders), so the ride has to come before the blood. Faint amber: the range. Brighter amber: the tank is inside but not sending (stopped, or no counted rider). Green: the tank is sending the clue. Needs the in-frame drawing (the scene depth).");
            }
            if (origins && section("Panzer (Origins)"))
            {
                ImGui::Checkbox("Panzer aid", &settings.panzer_aid);
                tip("Over his head (near), else at the top of the screen: what he is doing, health and when the next armor piece falls, the faceplate and power core damage left, the melee lock, and each gate of the flamethrower and the claw (cooldown, range, arc, line of sight) as his next think would test them. He thinks every 0.5 s: you on the tank first, then a requested jump, then the melee lock, then the claw, then the flamethrower, else he walks at you. Solo only.");
                if (settings.panzer_aid)
                {
                    ImGui::Checkbox("Flamethrower##panzer", &settings.panzer_flame);
                    tip("At his feet: the band where he can start a flame, 128-224 units from him (3D) inside 45 degrees of his facing measured from his flamethrower side (26 units to his right). The game allows 100, but within 128 his melee lock is tested first. Once burning, only leaving the arc or getting beyond 224 stops it. Red: every gate passes and he is targeting you (zombie blood makes him ignore you). Faint: cooldown (5 s from the start of the last flame). The red ring is 128: come that close and he goes melee only, with no flame or claw until you are beyond 256, which is outside his flame range. In the mud that limit is 181 instead (blue dashed ring), inside his flame range, so in the mud he can flame you again as soon as you are beyond 181 (checked every 0.5 s, after the 5 s cooldown). The thin line is his sight check (feet +36 to yours). The box is the flamethrower's damage trigger on his gun, bright while it burns (30 damage, 45 with Jugger-Nog, about twice a second).");
                    ImGui::SameLine();
                    ImGui::Checkbox("Claw##panzer", &settings.panzer_claw);
                    tip("The band where he can fire the claw: 300-1000 units inside 45 degrees of his facing, 7 s cooldown, a clear 30x30x60 box path from his chest to yours, and only while his power core works. On its way out the sphere is the grab range: it catches you when your feet +36 come within 48 units of it, unless you hold the shield out (the shield takes the hit) or he ignores you. Reeling back in, it can no longer grab.");
                    ImGui::SameLine();
                    ImGui::Checkbox("Critical spots##panzer", &settings.panzer_spots);
                    tip("Faceplate (yellow) with the damage it still needs: head and faceplate hits both wear it down. Once it is off, bullets to the head (green) do full damage, ten times body damage. Power core (blue) with its cap's damage, then the exposed core (green): destroying it ends the claw and stuns him for about 4 s (no stun while he is busy, for example knocked down or jumping). Only bullets count on the cap and core: explosives and staffs do at least 50 % wherever they hit (staffs 100 % once the faceplate is off) and wear the faceplate, never the core. Insta-kill: body 100 %, head 2x. While he holds someone, the left arm is marked: any bullet on it drops them (the claw itself counts only once they are pulled in).");
                    ImGui::Checkbox("Hitboxes##panzer", &settings.panzer_hitboxes);
                    tip("A box per bone from the model's geometry, following his animation (20 Hz). Approximate: the game's own hit volumes were not read. Yellow: faceplate and head (green once the faceplate is off), blue: power core, purple: claw arm and claw (green while he holds someone), white: body (bullets do 10 %, 15 % with a shotgun).");
                    ImGui::SameLine();
                    ImGui::Checkbox("Keep text at top##panzer", &settings.panzer_locked);
                    tip("Always show his lines at the top of the screen, never over his head.");
                    if (!settings.panzer_locked)
                    {
                        ImGui::SetNextItemWidth(-1);
                        ImGui::SliderFloat("##panzer_radius", &settings.panzer_range, 200, 8000, "Over his head within %.0f units",
                                           ImGuiSliderFlags_AlwaysClamp);
                    }
                }
            }
            if (origins && section("One Inch Punch (Origins)"))
            {
                ImGui::Checkbox("Punch aid", &settings.punch_aid);
                tip("The punch is no projectile and no sphere. Each swing runs one check, 0.10-0.15 s after it starts (the game polls the swing, then waits a network frame), with your position and view at that later moment: turning or moving right after the press moves the check. It hits every zombie whose feet are within 100 units of yours (3D, so height counts: jumping or a step can put a zombie out) and within 35 degrees of your view, measured flat from your feet to its feet, so a zombie at your side is missed even when it touches you. Within 64 units (air punch: 90) it takes the full damage, beyond that half: upgraded 11275 / 5637, base 2250 / 1125. Holding the Zombie Shield there is no check at all. Game bug: the angle is not wrapped, so facing within 35 degrees of world yaw 180 (red tick on the radar) loses the part of the cone across it. Radar left of the crosshair, view up, 100 units out: green full damage, yellow half, orange hit but it survives, red missed (hollow: missed by height). After a swing the radar and the zombie marks freeze on the real check for a moment: filled killed, ring damaged, cross unhurt, with the reason under each miss. The thin white line is where you looked when the swing started. Each check also draws its slice on the floor at your feet, traced down to the ground. No cooldown timer, but a gate: after a check the game looks for no new swing until the melee ends plus 0.05 s, so a swing started during the check or the old melee gets no check at all. The list above the radar shows the gate, the current state lit. Solo only.");
            }
            const bool mob_map = frame.graph && frame.graph->map == "maps/mp/zm_prison.d3dbsp";
            if (mob_map && section("Mob of the Dead"))
            {
                ImGui::Checkbox("Blue skull aid", &settings.mob_skulls);
                tip("Blundergat quest skulls (after the Hell's Retriever): each skull's 100-unit catch sphere, green when the predicted throw catches it and cyan while a lightning-hands hit reveals it. The predicted tomahawk arc ends at the game's single check point: the first impact, or 0.55 s after the throw. The last real throw stays drawn for a few seconds. Prediction fitted from standing throws; running throws are approximate.");
                ImGui::SameLine();
                ImGui::Checkbox("Shock boxes", &settings.mob_shock_boxes);
                tip("Alive and in Afterlife: for each shock box within 1800 units that is not shocked yet, a ring at box height showing its 256-unit range in which Afterlife hands damage counts, measured from you (the ghost starts where you stand). Door boxes count flat distance, so the ring holds at any height. The others count full 3D distance, so the ring is the widest slice of a sphere and the range shrinks above and below it. Green when you are in range. A ring goes once its box is shocked and comes back if the box resets.");
                ImGui::Checkbox("Afterlife spawn spots", &settings.mob_afterlife_spawns);
                tip("Every spot an Afterlife ghost can spawn at. Green: where you would spawn if you went down now (zone rule). Gold: a spot the game locked to you; once a random spot is picked in a group it is reused for the rest of the game. Orange: the free spots one of which would be picked at random (and then locked). Blue: other spots.");
                if (settings.mob_afterlife_spawns)
                {
                    ImGui::SetNextItemWidth(220);
                    ImGui::SliderFloat("##mob_afterlife_radius", &settings.mob_afterlife_range, 300, 8000, "Spots within %.0f units",
                                       ImGuiSliderFlags_AlwaysClamp);
                    tip("Only spots this close to you are drawn; the ones you would spawn at are always drawn.");
                    ImGui::SameLine();
                    ImGui::Checkbox("Only where I would spawn", &settings.mob_afterlife_only);
                    tip("Hide every spot except the one (or the random candidates) you would spawn at right now.");
                }
            }
            if (section("Grenade throws"))
            {
                ImGui::Checkbox("Throw paths", &settings.grenade_arcs);
                tip("Frag, EMP and G-strike: the predicted path whenever you carry one, with the bounces and where it rests or bursts in the air (red ring). While one is held back, that one, with the cooking counted. EMP: the zombie-stun radius (blue) and the perk and power radius (yellow). G-strike: where the five shells land with their 200-unit kill radius, gray when it would be a dud outside an active zone (approximate at zone edges). The last real throw stays drawn in yellow for a few seconds, with the prediction made just before it in gray. The throw model is not measured for these grenades yet: trust the yellow path, not the prediction.");
                ImGui::SameLine();
                if (ImGui::RadioButton("Lethal first", !settings.grenade_tactical_first)) settings.grenade_tactical_first = false;
                ImGui::SameLine();
                if (ImGui::RadioButton("Tactical first", settings.grenade_tactical_first)) settings.grenade_tactical_first = true;
                tip("Which path shows when you carry both and hold neither back: the lethal (frag) or the tactical (EMP, G-strike). The other one shows when the preferred one is out of ammo.");
            }
            if (section("Movement HUD"))
            {
                ImGui::Checkbox("Stamina bar", &settings.stamina_bar);
                ImGui::SameLine();
                ImGui::Checkbox("Speedometer", &settings.speedometer);
                ImGui::SameLine();
                ImGui::Checkbox("Jump stats", &settings.jump_stats);
                ImGui::Checkbox("Strafe trainer", &settings.strafe_trainer);
                tip("While you strafe (W or S with A or D), a strip under the crosshair. Keep the crosshair on the bright line: the green band is where you still gain speed, red means you are losing it, and an arrow shows which way to turn. The big number under it updates every move: how well that move was aimed, in % of the most any aim could add. \"jump\" (after landing) grades the whole air strafe, \"takeoff\" (as you leave the ground) the ground strafe right before the jump, 0 to 100 of the possible speed gain. \"bhop\": you jumped again within 200 ms of landing without sprinting, with the time you spent on the ground (shorter keeps more speed). Orange stripes: you are moving close to a world axis, angle off it. Amber dot: your frame lengths are mixing (steady frames make the line steadier). Walls and slopes are not modelled yet.");
                ImGui::SameLine();
                ImGui::Checkbox("Strafe numbers", &settings.strafe_numbers);
                tip("Numbers under the strip: angle off the best line, the speed gained in the last jump and takeoff against the best possible, how often the model matched the game, and your frame lengths.");
                ImGui::SameLine();
                ImGui::Checkbox("Gain rose", &settings.gain_rose);
                tip("Speed one move adds in every direction you could move, at your current frame length (FPS). Up is where you look. The faint circle is zero: the curve bulges out in green where a move would gain speed and dents in red where it would lose. The thin gray line is the same without the game cutting each world axis down to whole numbers: where the green is smaller than the gray, that cut eats your gain. Gains after the cut often come in windows narrower than a degree, so each degree shows the best move inside it. High FPS adds less per move, so near a world axis the cut can erase all of it. Ticks on the rim: the map's X and Y axes. Short white line: where you are moving. Yellow mark: where your keys push now. White dot: the direction that gains the most. The line under it: frame length and the com_maxfps values that give it, the best gain per move and per second, and how far your movement is from the nearest world axis. With no key held it shows W.");
                if (settings.strafe_trainer)
                {
                    const auto t = movement::trainer();
                    if (t.model_checked >= 50)
                        ImGui::Text("Model check: %d %% of %d air moves exact", t.model_exact * 100 / t.model_checked, t.model_checked);
                    else
                        ImGui::TextDisabled("Model check: jump around a little to start it");
                }
            }

            if (section("Zombies"))
            {
                ImGui::Checkbox("Wallhack", &settings.wallhack);
                tip("Arrows above living zombies, through walls; diamonds for special enemies. With the despawn tracker on, arrows are coloured by cleanup category.");
                ImGui::SameLine();
                ImGui::BeginDisabled(!settings.wallhack);
                ImGui::Checkbox("Boxes##wallhack", &settings.wallhack_boxes);
                ImGui::EndDisabled();
                tip("Each zombie's collision box (its entity bounds, the same box as Zombie hitboxes) drawn through walls instead of the arrow, coloured like the arrows.");
                ImGui::Checkbox("Health bars", &settings.health_bars);
                tip("A bar over each living zombie, through walls: its health against the health the game last set for it. That is the round's zombie health at spawn, or what was left when a zombie removed by the despawn cleanup comes back, so a respawned zombie starts with a full bar.");
                ImGui::SameLine();
                ImGui::BeginDisabled(!settings.health_bars);
                ImGui::Checkbox("HP##health_numbers", &settings.health_numbers);
                ImGui::EndDisabled();
                tip("Its health in points above the bar.");
                despawn::ui::menu(frame.despawn_view, settings.wallhack);
            }

            // Site counts ride on the Spawns bar while spawn points are drawn.
            char sites[96]{};
            if (settings.spawn_points && frame.spawn_valid)
            {
                const auto& s = *frame.spawn_snapshot;
                std::snprintf(sites, sizeof(sites), "Sites: %u total / %u active / %u drawn", static_cast<unsigned>(s.sites.size()),
                              s.active_count, frame.spawn_count);
            }
            if (section("Spawns", true, sites))
            {
                ImGui::Checkbox("Spawn points", &settings.spawn_points);
                ImGui::SameLine();
                ImGui::Checkbox("Labels##spawns", &settings.spawn_labels);
                ImGui::Checkbox("Special spawn locations", &settings.special_spawns);
                ImGui::SameLine();
                ImGui::Checkbox("Only active", &settings.active_spawns_only);
                radius_slider("##spawn_radius", &settings.spawn_range, 400, 8000);
            }

            if (section("Player collision"))
            {
                ImGui::Checkbox("World collision", &settings.world_collision);
                tip("Solid faces, darker edges; only the nearest collision surface shows. World brushes with solid or player-clip contents, plus collision triangles (two-sided, coloured by their stored facing). Moving brush-model entities (doors, elevators, bus clips) and model collision (props, the bus body, the Origins tank, a placed shield) are not drawn. The player collides as a rounded body about 15 units in radius, so it stops short of brush corners. Drawn under the game HUD.");
                ImGui::SameLine();
                ImGui::Checkbox("Zombie hitboxes", &settings.zombie_boxes);
                tip("Each living zombie's entity bounds, the box the game uses for its collision. Works with or without world collision.");
                ImGui::SameLine();
                ImGui::Checkbox("bbox", &settings.player_bounds);
                tip("The player entity's axis-aligned bounds (30 x 30 x 70). Movement collides as a round body of radius 15, so the corners reach further than you do.");
                if (settings.world_collision)
                {
                    // Colour key for the collision surfaces, all always drawn.
                    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.47f, 1), "Floors");
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.3f, 0.78f, 1, 1), "Walls");
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1, 0.63f, 0.24f, 1), "Roofs");
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1, 0.31f, 1, 1), "Invisible");
                    tip("Clip-only brushes: they block the player but have no visible surface.");
                    radius_slider("##collision_radius", &settings.collision_range, 100, 3000, 1.0f);
                    ImGui::SetNextItemWidth(-1);
                    ImGui::SliderFloat("##collision_opacity", &settings.collision_opacity, 0.2f, 1.0f, "Opacity %.2f",
                                       ImGuiSliderFlags_AlwaysClamp);
                    ImGui::Checkbox("Models on top", &settings.collision_in_frame);
                    tip("Props, corpses, zombies and the weapon show over the collision when they are in front of it; where the collision is clearly in front of a model (a clip wall, a model inside a clip), the model shows through a light tint. Each model draw is replayed into a mask inside the game's frame. Off: boxes decide what covers the collision.");
                }
            }

            if (section("Triggers"))
            {
                ImGui::Checkbox("Trigger geometry", &settings.trigger_geometry);
                tip("Native boxes, vertical cylinders and decoded brush hulls; red shapes draw through walls. A shape is drawn whole when any part overlaps the radius. Unsupported geometry is skipped.");
                ImGui::SameLine();
                ImGui::Checkbox("Labels##triggers", &settings.trigger_labels);
                ImGui::SameLine();
                ImGui::Checkbox("Playable area", &settings.playable_area);
                tip("Green: enabled player volumes; bright green: life brushes; red: kill brushes; gray: other enabled overlays. Life brushes override kill regions. Decoded base monitor volumes only; zone state updates once per second.");
                radius_slider("##trigger_radius", &settings.trigger_range, 400, 8000);
            }

            if (section("NAV", false))
            {
                ImGui::Checkbox("Nodes", &settings.nav_nodes);
                ImGui::SameLine();
                ImGui::Checkbox("Links", &settings.nav_links);
                ImGui::SameLine();
                ImGui::Checkbox("IDs", &settings.nav_ids);
                ImGui::SameLine();
                ImGui::Checkbox("Directions", &settings.nav_directions);
                radius_slider("##nav_radius", &settings.nav_range, 400, 8000);
                ImGui::TextDisabled("Graph: %u nodes | %u links", frame.graph ? frame.graph->count : 0,
                                    frame.graph ? frame.graph->directed_links : 0);
            }
            ImGui::EndDisabled();

            if (ImGui::CollapsingHeader("Quick controls"))
            {
                ImGui::TextWrapped(
                    "One key per top-level option: click a button, then press a key. Escape cancels, Backspace clears. Keys are saved with the settings.");
                for (std::size_t i = 0; i < quick.size(); ++i)
                {
                    ImGui::PushID(static_cast<int>(i));
                    char name[64]{};
                    key_label(quick[i].key, name, sizeof(name));
                    if (ImGui::Button(key_capture() == static_cast<int>(i) ? "Press key..." : name, ImVec2(110, 0)))
                        start_key_capture(static_cast<int>(i));
                    ImGui::SameLine();
                    ImGui::TextUnformatted(quick[i].label);
                    ImGui::PopID();
                }
            }
            ImGui::Spacing();
            if (ImGui::Button("Close menu", ImVec2(-1, 30))) menu_open = false;
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }
} // namespace overlay
