// Screen-space HUD drawings: the start-up hint and the movement HUD (stamina bar,
// speedometer, jump stats).
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "overlay_shared.hpp"
#include "fonts.hpp"
#include "movement.hpp"

namespace overlay
{
    namespace
    {
        // Start-up hint (user requests 2026-10-20): a few seconds after the overlay first draws,
        // a small top-left banner names the menu key for 10 s, its key cap brightening slowly
        // (4 s cycle), then fades out. Once per launch. Opening the menu ends it.
        constexpr std::uint64_t hint_delay_ms = 3000, hint_show_ms = 10000, hint_fade_ms = 1000;
        std::uint64_t first_frame_at = 0;
        bool hint_done = false;
    } // namespace

    void draw_hint(std::uint64_t now, float height)
    {
        if (!first_frame_at) first_frame_at = now;
        if (menu_open) hint_done = true;
        const auto age = now - first_frame_at;
        if (hint_done || age < hint_delay_ms) return;
        const auto shown = age - hint_delay_ms;
        if (shown > hint_show_ms)
        {
            hint_done = true;
            return;
        }
        const float fade_in = std::min(1.0f, static_cast<float>(shown) / 250.0f);
        const float fade_out = std::min(1.0f, static_cast<float>(hint_show_ms - shown) / static_cast<float>(hint_fade_ms));
        const float alpha = std::clamp(std::min(fade_in, fade_out), 0.0f, 1.0f);
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(shown) * 6.2831853f / 4000.0f); // one slow cycle per 4 s
        const float scale = height / 1080.0f, size = 22.0f * scale, pad = 8 * scale;
        auto* font = fonts::get(size);
        auto* list = ImGui::GetForegroundDrawList();
        const char* key = "F8";
        const char* message = "opens the T6 Gnosis menu";
        const auto key_size = font->CalcTextSizeA(size, 10000, 0, key), text_size = font->CalcTextSizeA(size, 10000, 0, message);
        const float cap_width = key_size.x + pad * 2, total = cap_width + pad + text_size.x;
        const ImVec2 top(24 * scale, 24 * scale);
        auto a = [&](float value) { return static_cast<int>(value * alpha); };
        // Banner plate, then the key cap (pulsing purple to light purple) and the message.
        list->AddRectFilled(ImVec2(top.x - pad * 1.5f, top.y - pad), ImVec2(top.x + total + pad * 1.5f, top.y + key_size.y + pad),
                            IM_COL32(19, 11, 29, a(230)), 6 * scale);
        list->AddRect(ImVec2(top.x - pad * 1.5f, top.y - pad), ImVec2(top.x + total + pad * 1.5f, top.y + key_size.y + pad),
                      IM_COL32(102, 64, 145, a(200)), 6 * scale, 0, 1.5f * scale);
        const int r = static_cast<int>(110 + 90 * pulse), g = static_cast<int>(60 + 80 * pulse), b = static_cast<int>(170 + 70 * pulse);
        list->AddRectFilled(ImVec2(top.x, top.y - pad * 0.5f), ImVec2(top.x + cap_width, top.y + key_size.y + pad * 0.5f),
                            IM_COL32(r, g, b, a(255)), 4 * scale);
        list->AddText(font, size, ImVec2(top.x + pad, top.y), IM_COL32(255, 255, 255, a(255)), key);
        list->AddText(font, size, ImVec2(top.x + cap_width + pad + scale, top.y + scale), IM_COL32(0, 0, 0, a(200)), message);
        list->AddText(font, size, ImVec2(top.x + cap_width + pad, top.y), IM_COL32(240, 236, 250, a(255)), message);
    }

    // Movement HUD under the crosshair area: stamina bar, speedometer and jump stats.
    void draw_movement_hud(float width, float height)
    {
        const auto s = movement::hud();
        if (!s.visible || GetTickCount64() - s.updated > 1000 || !std::isfinite(s.speed) || s.capacity <= 0) return;
        const float scale = height / 1080.0f;
        // Bar 206 units above the bottom (was 146): the bottom row, jump speed, now ends
        // near y 960 of 1080, clear of the power-up icons from about 1030 (user
        // screenshot 2026-10-13: the jump-speed row covered the Insta-Kill skull).
        const float cx = width * 0.5f, y = height - 206.0f * scale;
        const float half = 67.5f * scale, thick = 4.5f * scale, font_size = 29.25f * scale; // 39 until 2026-10-13 (user: 25% smaller)
        auto* list = ImGui::GetBackgroundDrawList();
        if (settings.stamina_bar)
        {
            list->AddRectFilled(ImVec2(cx - half, y - thick * 0.5f), ImVec2(cx + half, y + thick * 0.5f), IM_COL32(25, 25, 25, 210));
            const float fraction = std::clamp(s.remaining / s.capacity, 0.0f, 1.0f);
            const auto bar_color = s.remaining > s.threshold - 100 ? IM_COL32(64, 217, 115, 255) : IM_COL32(255, 140, 51, 255);
            if (fraction > 0)
                list->AddRectFilled(ImVec2(cx - half, y - thick * 0.5f), ImVec2(cx - half + 2 * half * fraction, y + thick * 0.5f),
                                    bar_color);
        }
        auto text = [&](const char* value, float top, ImU32 color, float font_scale = 1.0f) {
            const float actual_font_size = font_size * font_scale;
            const auto size = fonts::get(actual_font_size)->CalcTextSizeA(actual_font_size, 10000, 0, value);
            const ImVec2 at(cx - size.x * 0.5f, top);
            list->AddText(fonts::get(actual_font_size), actual_font_size, ImVec2(at.x + scale, at.y + scale), IM_COL32(0, 0, 0, 200),
                          value);
            list->AddText(fonts::get(actual_font_size), actual_font_size, at, color, value);
        };
        char label[96]{};
        if (settings.jump_stats && s.steps >= 0)
        {
            std::snprintf(label, sizeof(label), "%d frame %dms", s.steps, s.milliseconds);
            text(label, y - thick * 0.5f - 4 * scale - font_size, IM_COL32(240, 240, 240, 255));
        }
        if (settings.speedometer)
        {
            const float min_speed = s.longer_sprint ? 310.0f : 260.0f;
            const float max_speed = s.longer_sprint ? 390.0f : 350.0f;
            const float ratio = std::clamp((std::floor(s.speed) - min_speed) / (max_speed - min_speed), 0.0f, 1.0f);
            const float t = ratio < 0.5f ? ratio * 2 : (ratio - 0.5f) * 2;
            const ImVec4 color = ratio < 0.5f ? ImVec4(0.6f + 0.4f * t, 1, 0.6f, 1) : ImVec4(1, 1 - 0.8f * t, 0.6f - 0.6f * t, 1);
            std::snprintf(label, sizeof(label), "%d", static_cast<int>(s.speed));
            text(label, y + thick * 0.5f + 4 * scale, ImGui::ColorConvertFloat4ToU32(color));
        }
        if (settings.jump_stats && s.jump_speed >= 0)
        {
            if (s.has_cancel_delta)
                std::snprintf(label, sizeof(label), "%.0f (%+.0f)", std::floor(s.jump_speed), std::round(s.cancel_delta));
            else
                std::snprintf(label, sizeof(label), "%.0f", std::floor(s.jump_speed));
            text(label, y + thick * 0.5f + 8 * scale + font_size, IM_COL32(220, 225, 230, 255));
        }
    }
} // namespace overlay

namespace overlay
{
    namespace
    {
        struct GradeCache
        {
            int id = 0, grade = -1;
            float gain = 0, best_gain = 0;
            ULONGLONG finished = 0;
        };

        GradeCache jump_grade, run_up_grade;

        // Screen smoothing of the strip and the live number (render thread only).
        struct Smooth
        {
            bool valid = false, left_keys = false;
            float best = 0, low = 0, high = 0, axis = 0;
            int arrow = 0;
            float wide_low = 0, wide_high = 0;
        };

        Smooth smooth;
        float shown_quality = -1;

        void refresh(GradeCache& cache, const movement::GradeJob& job)
        {
            if (job.id == cache.id || job.moves.empty()) return;
            const float start = job.start.speed();
            const float best = strafe::ideal_speed(job.start, job.moves);
            cache = {job.id, strafe::grade(start, job.actual, best), job.actual - start, best - start, job.finished};
        }

        void shadow_text(ImDrawList* list, const char* value, float x, float top, float size, ImU32 color, float scale)
        {
            const auto extent = fonts::get(size)->CalcTextSizeA(size, 10000, 0, value);
            const ImVec2 at(x - extent.x * 0.5f, top);
            list->AddText(fonts::get(size), size, ImVec2(at.x + scale, at.y + scale), IM_COL32(0, 0, 0, 200), value);
            list->AddText(fonts::get(size), size, at, color, value);
        }
    } // namespace

    // Strafe trainer (prototype 2026-11-25, plan in notes/strafe_trainer.md). The strip shows, for the keys held,
    // where the crosshair must point: the band is every aim that still gains speed this move, the bright line the
    // best one, the white tick is the crosshair. Computed from the movement model (strafe_model.hpp) with the
    // real velocity, keys and usual frame length.
    void draw_strafe_trainer(float width, float height, const FrameInfo& frame)
    {
        const auto t = movement::trainer();
        const auto now = GetTickCount64();
        if (!t.valid || now - t.updated > 1000 || !frame.camera_valid || t.input.msec <= 0) return;
        const auto& cam = frame.camera;
        const float scale = height / 1080.0f;
        const float cx = width * 0.5f, y = height * 0.5f + 60.0f * scale;
        const float camera_yaw = std::atan2(cam.forward.y, cam.forward.x) * strafe::degrees;
        auto* list = ImGui::GetBackgroundDrawList();
        const float reach = 230.0f * scale, half = 6.0f * scale;
        auto to_x = [&](float yaw) {
            const float d = std::clamp(strafe::wrap(yaw - camera_yaw), -80.0f, 80.0f); // positive = left
            return std::clamp(cx - width * 0.5f * std::tan(d / strafe::degrees) / cam.tan_x, cx - reach, cx + reach);
        };
        const ImU32 green = IM_COL32(64, 217, 115, 255), yellow = IM_COL32(240, 200, 60, 255), red = IM_COL32(235, 80, 70, 255),
                    grey = IM_COL32(150, 150, 150, 200), orange = IM_COL32(255, 150, 50, 255);
        auto alpha = [](ImU32 c, int a) { return (c & 0x00FFFFFFu) | (static_cast<ImU32>(a) << 24); };
        const bool model_ok = t.model_checked < 50 || t.model_exact * 100 >= t.model_checked * 90;

        list->AddRectFilled(ImVec2(cx - reach, y - scale), ImVec2(cx + reach, y + scale), IM_COL32(20, 20, 20, 140));
        const auto& in = t.input;
        float off_line = 0;
        bool have_line = false;
        const float frame_seconds = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f);
        const float follow = 1.0f - std::exp(-frame_seconds / 0.08f); // smoothing, about 80 ms
        ImU32 tick = IM_COL32(255, 255, 255, 220);
        if (in.strafing() && model_ok && t.velocity.speed() > 20)
        {
            // The strip uses the smooth (untruncated) aim: the truncated best jumps between whole-number speeds
            // every move and is unreadable. Truncation shows only as the orange stripes.
            const auto b = strafe::band(t.velocity, in);
            const float offset = strafe::key_offset(in);
            const float best = b.ideal_best - offset, low = b.zone_low - offset, high = b.zone_high - offset;
            if (!smooth.valid || std::abs(strafe::wrap(best - smooth.best)) > 40 || (offset > 0) != smooth.left_keys)
                smooth = {true, offset > 0, best, low, high, 0, 0, b.wide_low - offset, b.wide_high - offset};
            smooth.best += strafe::wrap(best - smooth.best) * follow;
            smooth.low += strafe::wrap(low - smooth.low) * follow;
            smooth.high += strafe::wrap(high - smooth.high) * follow;
            smooth.wide_low += strafe::wrap(b.wide_low - offset - smooth.wide_low) * follow;
            smooth.wide_high += strafe::wrap(b.wide_high - offset - smooth.wide_high) * follow;
            const bool axis_now = !in.ground && b.ideal_gains && (!b.gains || strafe::wrap(b.high - b.low) < 0.35f * b.ideal_width);
            smooth.axis += ((axis_now ? 1.0f : 0.0f) - smooth.axis) * follow * 0.5f;

            off_line = strafe::wrap(camera_yaw - smooth.best); // positive: crosshair left of the best line
            have_line = true;
            const float half_width = std::max(0.5f, strafe::wrap(smooth.high - smooth.low) * 0.5f);
            const float tolerance = std::max(0.6f, half_width * 0.15f);
            const bool inside = strafe::wrap(camera_yaw - smooth.wide_low) >= 0 && strafe::wrap(smooth.wide_high - camera_yaw) >= 0;
            const bool in_zone = strafe::wrap(camera_yaw - smooth.low) >= 0 && strafe::wrap(smooth.high - camera_yaw) >= 0;
            ImU32 state = (in_zone || std::abs(off_line) <= tolerance) ? green : (inside ? yellow : red);
            if (b.ideal_best_speed - b.baseline < 0.01f) state = grey; // nothing to push: already at the limit
            tick = state;

            float lx = to_x(smooth.low), hx = to_x(smooth.high);
            if (lx > hx) std::swap(lx, hx);
            float wlx = to_x(smooth.wide_low), whx = to_x(smooth.wide_high);
            if (wlx > whx) std::swap(wlx, whx);
            list->AddRectFilled(ImVec2(wlx, y - half * 0.6f), ImVec2(whx, y + half * 0.6f), IM_COL32(240, 200, 60, 45), 2 * scale);
            list->AddRectFilled(ImVec2(lx, y - half), ImVec2(hx, y + half), IM_COL32(64, 217, 115, 85), 2 * scale);
            if (smooth.axis > 0.6f)
            {
                // Orange stripes: near a world axis (or with very short frames) the truncation eats the gain.
                for (float x = lx; x < hx; x += 6 * scale)
                    list->AddLine(ImVec2(x, y + half), ImVec2(std::min(x + 6 * scale, hx), y - half), alpha(orange, 200), 1.5f * scale);
            }
            const float bx = to_x(smooth.best);
            list->AddRectFilled(ImVec2(bx - 1.5f * scale, y - half - 5 * scale), ImVec2(bx + 1.5f * scale, y + half + 5 * scale),
                                IM_COL32(235, 255, 240, 255));
            // Arrow toward the line with a dead zone (hysteresis), so it does not flip side on small movements.
            if (!smooth.arrow && !in_zone && std::abs(off_line) > tolerance * 2) smooth.arrow = off_line > 0 ? 1 : -1;
            if (smooth.arrow && (in_zone || off_line * smooth.arrow < -tolerance)) smooth.arrow = 0;
            if (smooth.arrow)
            {
                const float dir = static_cast<float>(smooth.arrow);
                const float strength = std::clamp(std::abs(off_line) / 8.0f, 0.35f, 1.0f);
                const float ax = cx + dir * 22 * scale, ay = y + half + 16 * scale, s = 7 * scale;
                list->AddTriangleFilled(ImVec2(ax + dir * s, ay), ImVec2(ax - dir * s * 0.6f, ay - s), ImVec2(ax - dir * s * 0.6f, ay + s),
                                        alpha(state == green ? yellow : state, static_cast<int>(255 * strength)));
            }
        }
        else
        {
            smooth.valid = false;
            smooth.arrow = 0;
        }
        // The tick marking the crosshair, coloured by how close it is to the line.
        list->AddRectFilled(ImVec2(cx - 1.5f * scale, y - half - 3 * scale), ImVec2(cx + 1.5f * scale, y + half + 3 * scale), tick);
        if (now < t.contact_until)
        {
            // Wall glyph: a surface changed the move, the guide is approximate there.
            for (int i = 0; i < 2; ++i)
                list->AddRectFilled(ImVec2(cx + reach + (6 + i * 5) * scale, y - half), ImVec2(cx + reach + (8 + i * 5) * scale, y + half),
                                    IM_COL32(200, 200, 210, 230));
        }
        if (t.usual_share < 85) list->AddCircleFilled(ImVec2(cx - reach - 9 * scale, y), 3.5f * scale, IM_COL32(255, 176, 40, 230));

        // Live number: how well the latest move was aimed (0-100 % of the most any aim could add), every move.
        const float font = 26.0f * scale, note_font = 18.0f * scale;
        float row = y + half + 26 * scale;
        char label[96]{};
        const auto color_for = [&](int value) { return value >= 90 ? green : (value >= 70 ? yellow : red); };
        if (t.last.strafing() && model_ok && t.before.speed() > 20)
        {
            const int quality = strafe::aim_quality(t.before, t.last, strafe::wish_yaw_for_view(t.view_yaw, t.last));
            // Lightly smoothed (about 0.15 s) so it can be read, it still follows every move.
            const float k = 1.0f - std::exp(-std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f) / 0.15f);
            shown_quality =
                shown_quality < 0 ? static_cast<float>(quality) : shown_quality + (static_cast<float>(quality) - shown_quality) * k;
            std::snprintf(label, sizeof(label), "%d%%", static_cast<int>(std::round(shown_quality)));
            shadow_text(list, label, cx, row, font, color_for(static_cast<int>(std::round(shown_quality))), scale);
            row += font;
        }
        // Per jump (graded on landing) and per takeoff strafe (graded as you leave the ground), labelled, each held for 3 s.
        refresh(jump_grade, t.jump);
        refresh(run_up_grade, t.run_up);
        if (jump_grade.grade >= 0 && now - jump_grade.finished < 3000)
        {
            std::snprintf(label, sizeof(label), "jump %d", jump_grade.grade);
            shadow_text(list, label, cx, row, note_font * 1.15f, color_for(jump_grade.grade), scale);
            row += note_font * 1.15f;
        }
        if (run_up_grade.grade >= 0 && now - run_up_grade.finished < 3000)
        {
            std::snprintf(label, sizeof(label), "takeoff %d", run_up_grade.grade);
            shadow_text(list, label, cx, row, note_font * 1.15f, color_for(run_up_grade.grade), scale);
            row += note_font * 1.15f;
        }
        // Bunny hop: time on the ground between landing and the next jump (one or two frames is best).
        if (t.bhop.id && now - t.bhop.finished < 3000)
        {
            const int frames = t.usual_msec > 0 ? (t.bhop.ground_ms + t.usual_msec - 1) / t.usual_msec : 99;
            std::snprintf(label, sizeof(label), "bhop %d ms", t.bhop.ground_ms);
            shadow_text(list, label, cx, row, note_font * 1.15f, frames <= 2 ? green : (frames <= 4 ? yellow : red), scale);
            row += note_font * 1.15f;
        }
        if (settings.strafe_numbers)
        {
            const auto line = [&](const char* text) {
                shadow_text(list, text, cx, row, note_font, IM_COL32(225, 230, 235, 255), scale);
                row += note_font;
            };
            if (have_line)
            {
                std::snprintf(label, sizeof(label), "off line %+.1f deg", off_line);
                line(label);
            }
            if (jump_grade.grade >= 0)
            {
                std::snprintf(label, sizeof(label), "jump gain %+.0f of %+.0f", jump_grade.gain, jump_grade.best_gain);
                line(label);
            }
            if (run_up_grade.grade >= 0)
            {
                std::snprintf(label, sizeof(label), "takeoff gain %+.0f of %+.0f", run_up_grade.gain, run_up_grade.best_gain);
                line(label);
            }
            if (t.model_checked > 0)
            {
                std::snprintf(label, sizeof(label), "model %d%% of %d", t.model_exact * 100 / t.model_checked, t.model_checked);
                line(label);
            }
            if (t.bhop.id)
            {
                std::snprintf(label, sizeof(label), "bhop kept %.0f of %.0f", t.bhop.takeoff, t.bhop.landing);
                line(label);
            }
            std::snprintf(label, sizeof(label), "frames %d ms %d%%", t.usual_msec, t.usual_share);
            line(label);
        }
    }
} // namespace overlay

namespace overlay
{
    namespace
    {
        // The gain rose is computed once per move: a new trainer stamp, velocity, state or view yaw recomputes it.
        struct RoseCache
        {
            bool valid = false;
            ULONGLONG updated = 0;
            strafe::Velocity velocity;
            strafe::Input input;
            float view_yaw = 0;
            strafe::Rose rose;
        };

        RoseCache rose_cache;

        bool same_input(const strafe::Input& a, const strafe::Input& b)
        {
            return a.msec == b.msec && a.forward == b.forward && a.right == b.right && a.ground == b.ground && a.sprint == b.sprint &&
                   a.ads == b.ads && a.speed == b.speed && a.ground_scale == b.ground_scale;
        }

        const strafe::Rose& cached_rose(const movement::Trainer& t)
        {
            auto& c = rose_cache;
            if (!c.valid || c.updated != t.updated || c.velocity.x != t.velocity.x || c.velocity.y != t.velocity.y ||
                c.view_yaw != t.view_yaw || !same_input(c.input, t.input))
            {
                c = {true, t.updated, t.velocity, t.input, t.view_yaw, strafe::gain_rose(t.velocity, t.input, t.view_yaw, 360)};
            }
            return c.rose;
        }
    } // namespace

    // Gain rose (2026-12-11): for each wish direction, the speed change of one move from the current velocity at the
    // usual frame length, with and without the per-axis truncation. Up is the view. Shows why frame length and the
    // heading against the world axes change what strafing gains. Model only (strafe_model.hpp), walls and slopes
    // are not modelled.
    void draw_gain_rose(float width, float height, const FrameInfo& frame)
    {
        const auto t = movement::trainer();
        const auto now = GetTickCount64();
        if (!t.valid || now - t.updated > 1000 || !frame.camera_valid || t.input.msec <= 0) return;
        const auto& rose = cached_rose(t);
        if (rose.steps <= 0) return;
        const auto& cam = frame.camera;
        const float scale = height / 1080.0f;
        const float camera_yaw = std::atan2(cam.forward.y, cam.forward.x) * strafe::degrees;
        // Right of the strafe trainer strip (which spans 230 units each side of the centre, plus its wall glyph).
        const ImVec2 center(width * 0.5f + 360.0f * scale, height * 0.5f + 60.0f * scale);
        // Fixed signed square-root scale: radius = base + k * sign(d) * sqrt(|d|), |d| capped at 64 u/s. A 0.5 u/s gain
        // still moves the curve about 4 units at 1080p while a 30 u/s ground loss stays inside the circle.
        const float base = 55.0f * scale, cap = 64.0f, k = base * 0.8f / std::sqrt(cap);
        const float rim = base + k * std::sqrt(cap);
        auto radius = [&](float d) {
            const float m = std::sqrt(std::min(std::abs(d), cap));
            return base + (d < 0 ? -k * m : k * m);
        };
        // Screen point at absolute yaw `yaw` (degrees) and distance `r`: up = camera view, positive yaw offset = left.
        auto at = [&](float yaw, float r) {
            const float a = strafe::wrap(yaw - camera_yaw) / strafe::degrees;
            return ImVec2(center.x - r * std::sin(a), center.y - r * std::cos(a));
        };
        const ImU32 green = IM_COL32(64, 217, 115, 255), red = IM_COL32(235, 80, 70, 255), grey = IM_COL32(150, 150, 150, 200),
                    zero = IM_COL32(200, 200, 200, 90), yellow = IM_COL32(240, 200, 60, 255), axis = IM_COL32(120, 190, 255, 230);
        auto* list = ImGui::GetBackgroundDrawList();

        list->AddCircleFilled(center, rim + 4 * scale, IM_COL32(20, 20, 20, 90), 64);
        list->AddCircle(center, base, zero, 64, 1.0f * scale);

        const int n = rose.steps;
        static std::vector<ImVec2> ideal, cut, ring; // reused every frame (render thread only)
        ideal.resize(n);
        cut.resize(n);
        ring.resize(n);
        for (int i = 0; i < n; ++i)
        {
            const float yaw = t.view_yaw + rose.offset(i);
            ideal[i] = at(yaw, radius(rose.ideal[i]));
            cut[i] = at(yaw, radius(rose.gain[i]));
            ring[i] = at(yaw, base);
        }
        // Without truncation: thin gray line under the real curve.
        list->AddPolyline(ideal.data(), n, grey, ImDrawFlags_Closed, 1.0f * scale);
        // After truncation: gain outward in green, loss inward in red, the area to the zero circle lightly filled.
        // The fill is one thin quad per bin (about 1 px wide at the zero circle). Anti-aliased fills need clockwise
        // winding, and gain and loss quads wind opposite ways, so their fringes would overlap the neighbours and
        // stripe the fill. Plain fills share exact edges, and the 2 px curve on top gives the smooth edge.
        const ImDrawListFlags flags = list->Flags;
        list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        for (int i = 0; i < n; ++i)
        {
            const int j = (i + 1) % n;
            const float a = rose.gain[i], b = rose.gain[j];
            if (a > 0 && b > 0) list->AddQuadFilled(ring[i], cut[i], cut[j], ring[j], IM_COL32(64, 217, 115, 60));
            if (a < 0 && b < 0) list->AddQuadFilled(ring[i], cut[i], cut[j], ring[j], IM_COL32(235, 80, 70, 50));
        }
        list->Flags = flags;
        for (int i = 0; i < n; ++i)
        {
            const int j = (i + 1) % n;
            const float a = rose.gain[i], b = rose.gain[j];
            const float mid = (a + b) * 0.5f;
            const ImU32 color = mid > 0 ? green : (mid < 0 ? red : IM_COL32(220, 220, 220, 160));
            list->AddLine(cut[i], cut[j], color, 2.0f * scale);
        }
        // World X and Y axes: four ticks on the rim, the +X one longer.
        for (int q = 0; q < 4; ++q)
        {
            const float yaw = 90.0f * static_cast<float>(q);
            list->AddLine(at(yaw, rim - 3 * scale), at(yaw, rim + (q == 0 ? 10.0f : 6.0f) * scale), axis, 2.0f * scale);
        }
        // Best direction after truncation (only when some direction gains).
        if (rose.best_gain > 0)
            list->AddCircleFilled(at(t.view_yaw + rose.best_offset, radius(rose.best_gain)), 3.0f * scale, IM_COL32(235, 255, 240, 255));
        // Current velocity direction: a short white line from the centre.
        const float speed = t.velocity.speed();
        const float heading = speed >= 1.0f ? std::atan2(t.velocity.y, t.velocity.x) * strafe::degrees : t.view_yaw;
        if (speed >= 1.0f) list->AddLine(center, at(heading, base * 0.55f), IM_COL32(245, 245, 245, 230), 2.0f * scale);
        // Where the held keys push now: a yellow triangle on the rim pointing outward.
        if (t.input.moving())
        {
            const float wish = strafe::wish_yaw_for_view(t.view_yaw, t.input);
            const float s = 6.0f * scale;
            list->AddTriangleFilled(at(wish, rim + 2 * s), at(wish - 5.0f, rim), at(wish + 5.0f, rim), yellow);
        }

        // One line under it: frame length, the com_maxfps band, the best gain per move and per second, angle off the axis.
        char label[160]{};
        const int msec = t.input.msec;
        std::snprintf(label, sizeof(label), "%d ms (com_maxfps %s) best %+.2f u/s per move, %+.0f u/s per s, %.0f deg off axis", msec,
                      strafe::maxfps_band(msec).c_str(), rose.best_gain, rose.best_gain * 1000.0f / static_cast<float>(msec),
                      strafe::off_axis(heading));
        const float size = 17.0f * scale;
        const auto extent = fonts::get(size)->CalcTextSizeA(size, 10000, 0, label);
        // Left-aligned with the rose, pulled in so it never leaves the screen.
        const float x = std::max(8 * scale, std::min(center.x - rim, width - 8 * scale - extent.x));
        const ImVec2 text_at(x, center.y + rim + 12 * scale);
        list->AddText(fonts::get(size), size, ImVec2(text_at.x + scale, text_at.y + scale), IM_COL32(0, 0, 0, 200), label);
        list->AddText(fonts::get(size), size, text_at, IM_COL32(225, 230, 235, 255), label);
    }
} // namespace overlay
