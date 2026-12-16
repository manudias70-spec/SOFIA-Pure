# SOFI OS/2 Warp 4 Skin: Foundation

## Goal

Build OS/2 Warp 4 as an independent SOFIA-Pure skin. The desktop, window chrome, controls, typography, icons, backgrounds, and persistent desktop preferences must have their own identity and state. Win3x is a source of reusable functionality, not an inheritance base for OS/2 presentation.

## Working branch

`fix/zip-commander-1541`

## Verified starting points in main.cpp

- Skin IDs currently used: 0 Neon Blue, 1 None, 2 Neon Blue ENG, 3 SOFI Win3x, 4 Win3x ENG.
- `interface_skin` currently persists those identities as `neon_blue`, `none`, `neon_blue_eng`, `sofi_win3x`, and `sofi_win3x_eng`.
- `SofiIsWin3xSkin()` is used as a broad presentation and lifecycle switch, not merely as a label. It selects the Win3x ImGui context, and gates Win3x session loading, splash behavior, scaling, backgrounds, and other rendering paths.
- Win3x session persistence uses many `win3x_*` keys, plus `sofi_win3x_zoom`. Win3x language is stored separately as `sofi_win3x_language`.
- Win3x currently has a dedicated ImGui context and INI path `.sofi-win3x.imgui.ini`; the legacy skins use the legacy context and `.imgui.ini`.
- Several functional panel open flags are currently global (VIDEO, AUDIO, OSD, INPUT, CORE). They are not, by themselves, proof of a reusable independent panel module.

## Architectural decisions

1. OS/2 must not be added to `SofiIsWin3xSkin()`. That helper represents Win3x-specific behavior and state.
2. OS/2 receives a new skin identity (proposed ID 5) and persisted value `os2_warp4`.
3. OS/2 desktop preferences must use a separate `os2warp4_*` namespace. They must never read or write `win3x_*` keys.
4. OS/2 must own its desktop session state, ImGui context/INI state, typography, assets, background selection, and window geometry.
5. Functional emulator settings may be shared only through carefully separated panel logic. The visual shell and panel state must not be copied wholesale from Win3x, and the underlying emulator options must not be duplicated or changed.
6. Existing Win3x Spanish and English behavior must remain unchanged.
7. Do not modify DOSBox Pure core or ZillaLib.

## Implementation sequence

1. Map every Win3x-specific branch and every persistent key used by Win3x. Identify which pieces are presentation, desktop state, and emulator functionality.
2. Introduce explicit skin-family predicates and an OS/2-owned session/context boundary without changing Win3x behavior.
3. Register OS/2 as an independent selectable skin and persist `interface_skin=os2_warp4`.
4. Port functional panels behind a shared functional layer, keeping OS/2 presentation independent.
5. Build the Warp 4 desktop only after visual references from the user's OS/2 Warp 4 installation in 86Box are available.

## Safety checks for each implementation step

- Confirm Win3x Spanish and Win3x ENG retain their existing IDs, settings, context, and INI path.
- Confirm OS/2 never loads Win3x session data or writes Win3x preference keys.
- Confirm emulator settings continue to use their existing authoritative settings and are not shadow-copied into skin preferences.
- Run static searches for accidental `win3x_` key reuse in OS/2 code.
- Do not claim a build or runtime validation unless a real build/test result is available.

## Current status

This commit records the agreed architecture and verified starting points only. It does not yet register the OS/2 skin or change runtime behavior. The next code change must implement the isolated OS/2 session/context boundary after the remaining Win3x state and preference accesses have been inventoried.


## Confirmed feature scope from the current main.cpp review

The OS/2 port must include the complete existing SOFIA-Pure user-facing feature set, not only the five primary emulator panels:

- All Main configuration panels and their live connections to the existing emulator/frontend settings: AUDIO, VIDEO, CORE, INPUT, SOFI OSD, and the additional Main panels for fonts, themes, backgrounds, icons, and related configuration.
- The Games Hub, including its existing game profiles, profile creation/edit/delete flows, setup/executable paths, filtering, and launch/exit handling.
- Solitaire, including its game logic and both existing deck/resource families as reusable source material. OS/2 gets its own visual deck/table presentation and must not overwrite Win3x assets or preferences.
- Existing controller/input connector support and binding types.

### Input connector and binding inventory verified in main.cpp

The current INPUT implementation exposes four controller ports (Port 1 through Port 4), checks controller availability through `DBPS_HaveJoy()`, reads existing assignments through `DBPS_GetJoyBind()`, and starts assignment capture through `DBPS_StartCaptureJoyBind()`.

The binding table currently includes:
- Digital joypad controls: D-Pad directions, A/B/X/Y, Select, Start, L1/R1/L2/R2, L3/R3.
- Analog controls: left and right stick directions, with axis index, axis ID, and direction polarity represented separately.

The implementation uses the libretro device types `RETRO_DEVICE_JOYPAD` and `RETRO_DEVICE_ANALOG`. These device types, all four ports, assignment/capture behavior, and the existing frontend binding API are part of the required OS/2 feature carry-over. Preserve the full set; do not replace it with a simplified visual-only selector.

The INPUT panel also exposes mouse enablement and modes (Auto, Virtual, Direct, Touchpad), mouse sensitivity and axis disabling, keyboard layout, joystick analog deadzone, and timed joystick intervals. These existing option mappings must remain intact when the panel receives an OS/2 visual shell.

### Reuse boundary

- Reuse the authoritative emulator/frontend option and binding APIs. Do not create parallel OS/2-only copies of emulator configuration.
- Separate only desktop presentation state: panel/window geometry, open/minimized/maximized state, selected visual resources, typography, and skin-specific preferences.
- For the Games Hub, distinguish game/profile data and launch behavior from the skin-specific hub layout and visual state. Preserve existing user data and avoid silently changing its storage format.
- For Solitaire, separate gameplay rules/state from skin-specific cards, backs, table art, and presentation settings.
