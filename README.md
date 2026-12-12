# T6 Gnosis

A Plutonium T6 (Black Ops II Zombies) plugin that shows what the game knows but does
not show you: zombies through walls, despawn timing, spawn points, collision, triggers,
the navigation graph, a movement HUD and puzzle aids for Origins and Mob of the Dead.

T6 Gnosis only observes. It never changes points, weapons, rounds or map state, so it
runs alongside practice tools such as O-Prac. It is made for **solo LAN** games.

## Install

1. Download `T6Gnosis-<date>.zip` from the [releases](../../releases) and extract `T6Gnosis.dll`.
2. Put it in `%LOCALAPPDATA%\Plutonium\plugins`.
3. Start Plutonium T6 Zombies and load a map. Press **F8** to open the menu.

Files T6 Gnosis creates:

- `plugins\T6Gnosis.cfg`: your settings and quick-control keys (delete it, or press
  **Reset** in the menu, to restore the defaults).
- `storage\t6\scripts\zm\t6gnosis_helper.gsc`: a small helper script the plugin
  writes at game start. It does nothing when the plugin is not installed.

To uninstall, delete `T6Gnosis.dll`, `T6Gnosis.cfg` and the helper script.

## Features

| Section | What it shows |
| --- | --- |
| Overlay | Master switch for everything T6 Gnosis draws. |
| Movement HUD | Sprint stamina bar, speedometer and jump stats (input timing, jump speed). Strafe trainer (off by default): a strip under the crosshair showing the aim that gains the most speed, the band where you still gain, which way to turn, a per-move aim score, jump and takeoff grades and a bunny hop readout. Gain rose (off by default): a circle beside the strip showing how much speed one move gains or loses in every direction at your frame rate, with and without the game's rounding of each world axis, the map's axes and your movement direction. Walls and slopes are not modelled yet. |
| Zombies | Wallhack arrows (diamonds for special enemies), or each zombie's collision box through walls. Health bars over living zombies, with their health in points. Despawn tracker: zombie counts, the time to the next cleanup check, despawned and prevented zombies, arrows coloured by cleanup status. Only on maps with despawn cleanup (TranZit, Die Rise, Mob of the Dead, Buried, Origins). |
| Spawns | Zombie and special spawn points (the Avogadro's included), which are active, labels. |
| Player collision | World collision surfaces (floors, walls, roofs, invisible clips) with models (zombies, props, the weapon) shown over them; the player bounding box, zombie collision boxes. |
| Triggers | Trigger volumes and the playable area. |
| NAV | The zombie navigation graph: nodes, links, traversals. |
| Origins | Wind and fire puzzle 2 aids: hitboxes and where the held staff's shot lands. Giant robot footsteps: for the wind staff robot, the floor is tinted where its next step sends Samantha's wind staff clue (the game's 1500-unit 3D test, playable floor only), the step after it faintly, and a red flash at each impact. An optional readout gives distances, whether each step sent the clue and the clue's 10 s wait. Tank clue range: the 500-unit floor circles around the tank's three drop nodes inside which a ride sends Samantha's lightning staff clue. |
| Origins Panzer | His state and next move above his head: health and when the next armor piece falls, faceplate and power core damage left, the melee lock, and every gate of the flamethrower and the claw (cooldown, range, arc, line of sight). At his feet, the flamethrower and claw ranges. The melee-lock rings, including the smaller unlock radius when you are in the mud. The flamethrower's damage box, the claw's grab sphere in flight, his critical spots, and optional approximate hitboxes per bone. Solo only. |
| Origins One Inch Punch | The game's punch is one delayed check, not a projectile: 0.10-0.15 s after the swing starts it hits zombies whose feet are within 100 units of yours (3D) and within 35 degrees of your view, full damage within 64 (air 90), half beyond. A radar beside the crosshair shows that cone and every nearby zombie as full damage, half damage, hit but survives, or missed, plus the spot where a game bug (the angle is not wrapped) cuts the cone when you face world yaw 180. After each swing the real check stays on screen for a moment: what happened to each zombie near it, why each miss missed (angle, height, distance, the yaw bug), and how far you turned before the check, with the checked slice drawn on the floor at your feet. There is no cooldown timer, but the game takes no new swing until the last melee has ended: a list above the radar shows when the next swing gets a check. A held shield means no check at all. Solo only. |
| Mob of the Dead | Blue skull aid: each skull's tomahawk catch zone and the predicted tomahawk check point. Afterlife shock boxes and their activation range, shown alive too so a setup can be planned before going down. |
| Grenade throws | Frag, EMP and G-strike: the predicted path whenever you carry one, the one held back first, else lethal or tactical by choice (bounces, where it rests or bursts, EMP radii, where the five G-strike shells land and whether it would be a dud), and the real path of the last throw. The prediction is not yet calibrated for these grenades. |
| TranZit | Avogadro aid: his state, hits, shield and next move above his head; the phase dashes he can pick, the bolt wedge and his planned route; where he can land from the storm. |

World overlays are drawn under the game's HUD; your weapon and zombies cover them.
Every top-level option can be bound to a key under **Quick controls** in the menu.

## Build

Clone with `git clone --recursive` (the Plutonium SDK is a submodule).
Requirements: Visual Studio 2022 or later with *Desktop development with C++*, and
[gsc-tool](https://github.com/xensik/gsc-tool) (`gsc-tool.exe` in `tools\`, or set
`GSC_TOOL`).

```bat
build.bat                 :: development build      -> build\T6Gnosis.dll
build.bat release         :: release, dated version -> dist\T6Gnosis.dll and dist\T6Gnosis-<date>.zip
powershell -ExecutionPolicy Bypass -File install.ps1   :: copy the newest build into Plutonium
```

Every build starts clean and runs the unit tests. Releases are versioned by build date
(`YYYY.MM.DD`); the version shows in the menu title and in the DLL's file properties. The DLL
itself is always named `T6Gnosis.dll`, so an update replaces the old file.

GitHub Actions builds and tests every push. Pushing a tag `vYYYY.MM.DD` builds that
version and publishes a release whose notes link to the exact workflow run, with SHA256
checksums and a build provenance attestation (`gh attestation verify T6Gnosis.dll --repo HuthTV/T6-Gnosis`).

## Third-party code

- [Dear ImGui](https://github.com/ocornut/imgui) 1.91.9b, MIT license (`vendor/imgui-1.91.9b/LICENSE.txt`).
- [MinHook](https://github.com/TsudaKageyu/minhook) 1.3.4, BSD 2-clause (`vendor/minhook-1.3.4/LICENSE.txt`).
- [Plutonium SDK](https://github.com/plutoniummod/plutonium-sdk) headers (`vendor/plutonium-sdk`).
