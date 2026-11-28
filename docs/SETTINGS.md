# Settings (`config.json`, version 2)

Normally edited through the launcher (`NewtonicaLauncher.exe`); the game reads the same file at start.
Location: `%APPDATA%\NewtonicaRecomp\config.json` (or `data\` next to the exes with `portable.txt`).
Unknown keys are kept; a version-1 (flat) file from port 0.1 is migrated automatically.
The full schema with defaults is in `port/src/core/Config.h` (and LAUNCHER_PLAN.md §9). Sections:

| Section | Keys |
|---|---|
| `game` | `dump_source`, `dump_version`, `dump_verified`, `assets_dir`, `override_dir`, `orientation` (landscape / portrait / landscape_flipped), `pause_in_background`, `web_button` (archive / original / off) |
| `display` | `mode` (windowed / borderless / exclusive), `monitor`, `window_scale`, `custom_width/height`, `fullscreen_resolution` ("desktop" or "WxH[@Hz]"), `render` (hd / original), `render_scale`, `msaa`, `filter`, `integer_scaling`, `borders` (black / stars / blur), `vsync`, `show_fps` |
| `audio` | `master`, `music`, `sfx`, `device`, `mute_in_background` |
| `input` | `mouse_as_touch`, `wheel_pinch_step`; `gamepad`: `enabled`, `guid`, `glyphs`, `spin` (right_stick / off), `spin_sensitivity`, `pointer_speed`, `deadzone_inner/outer`, `curve`, `invert_x/y`, `motion_tilt`, `motion_sensitivity`, `rumble`, `bindings`; `keyboard.keys` |
| `enhancements` | `preset`, `reduce_flashing`, `high_contrast_meteors`, `infinite_life`, `start_level`, `slow_motion` (practice: high scores not saved), `fix_button_hitbox`, `fix_star_twinkle`, developer: `dev_options`, `show_touches`, `fixed_seed` |
| `launcher` | `on_play` (minimize / close / stay), `music`, `text_scale`, `static_background`, `shortcut_target`, window size/position |
| `extras` | `update_check` (off), `update_feed`, `touchhle_path` (reference mode) |

All defaults reproduce the original game.

## Command line
Game: `--import <path>`, `--reimport`, `--assets <dir>`, `--config <file>`, `--portable`, `--fullscreen`,
`--windowed`, `--scale N`, `--render hd|original`, `--orientation ...`, `--no-background-pause`,
`--preview <seconds>`, `--from-launcher`. Exit codes: 0 ok, 1 window/GL failure, 2 missing game files,
3 invalid config (with `--from-launcher`).
Launcher: `--fullscreen`, `--play`, `--reimport`, `--portable`, `--gallery`.
