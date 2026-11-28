# Testing and verification

## Test hooks (CMake `NEWTONICA_TEST_HOOKS=ON`, the default for dev builds; OFF in release packages)
| Variable | Meaning |
|---|---|
| `NEWTONICA_FIXED_DT=1` | virtual clock advances exactly one display tick per loop (unpaced, deterministic) |
| `NEWTONICA_SEED=n` | `srandom(n)` instead of `mach_absolute_time()` |
| `NEWTONICA_RNG=touchhle` | use touchHLE's `random()` (xorshift32) instead of Apple's, for comparisons with the emulator |
| `NEWTONICA_TAPS="ms:x:y[:dur[:x1:y1]];..."` | scripted touches in device points (portrait 320×480, top-left origin); with x1/y1 a swipe. Same format as the touchHLE patch's `TOUCHHLE_TAPS`. |
| `NEWTONICA_WINCLICKS="ms:x:y;..."` | mouse clicks in window pixels pushed through SDL (tests the window → device mapping) |
| `NEWTONICA_DUMP_EVERY=n`, `NEWTONICA_DUMP_DIR=d` | write every n-th frame as `frame_NNNNN.png` (portrait, native 320×480) |
| `NEWTONICA_MAX_FRAMES=n` | quit after n frames; `NEWTONICA_FINAL_SHOT=file.png` saves the last frame at full resolution |
| `NEWTONICA_WINDOW_SHOT=file.png` | with `NEWTONICA_MAX_FRAMES`: the whole window as presented (borders, overlays) |
| `NEWTONICA_ACCEL="x,y,z"` | fixed accelerometer vector |
| `NEWTONICA_LOG_TOUCHES=1` | log every delivered touch |
| `NEWTONICA_PAD="ms:rx=1;ms:rx=0;ms:hold:a;..."` | drive a virtual SDL gamepad (replaces a connected real one), so the full SDL → InputMapper → game path is tested |
| `NEWTONICA_LOG_SPIN=1` | log the core's spin speed, axis and quadrant rotation matrix every frame |
| `NEWTONICA_DOCS=dir` | save-file folder |
| `NT_DEBUG_CHECK=1` | log every meteor hit test (type, pole distances, result, life) |

## Reference: the original in touchHLE
For side-by-side checks the original game was run in touchHLE v0.3.0 with small local patches (not part of this repository):
invalid `glEnable` caps ignored, `TOUCHHLE_SRANDOM_SEED`, `TOUCHHLE_DUMP_EVERY` frame dumps,
`TOUCHHLE_TAPS` (taps and swipes). Frame dumps are PPM; `tools/ppm2png.py <dir> --rot none` converts them.

Example side-by-side run (same script for both):
```sh
# original
cd _ext/touchHLE && TOUCHHLE_SRANDOM_SEED=777 TOUCHHLE_DUMP_EVERY=30 TOUCHHLE_TAPS="3000:60:240" \
  timeout 34 ./touchHLE_nt.exe ../../extracted/Payload/newtonica.app
# port
cd port/build && NEWTONICA_FIXED_DT=1 NEWTONICA_RNG=touchhle NEWTONICA_SEED=777 NEWTONICA_DUMP_EVERY=30 \
  NEWTONICA_DUMP_DIR=frames NEWTONICA_MAX_FRAMES=960 NEWTONICA_TAPS="3000:60:240" \
  ./newtonica.exe --portable --render original
python -I tools/sheet.py sheet.png port/build/frames 8
```

## Results so far (2026-11-20)
* Title, buttons, the START transition and the first seconds of play are pixel-identical or nearly so
  (0–0.7 % of pixels differ at frames 0–150).
* Meteors spawn at the same places and times in both (same RNG stream).
* Later frames drift apart: touchHLE runs on the wall clock (its tap times and timers jitter), and the
  title screen consumes `random()` every frame, so the meteor colours diverge after a few seconds.
  Exact lock-step would need a virtual clock inside touchHLE.
* No-input runs: good/bad hits are about 50/50 over 20 seeds, as the code implies (colour is a coin flip,
  the core does not turn). Survival varies from a few hits to more than 40.
* Checked with scripted runs: game over → death animation → tally → RESTART, and QUIT → title showing the new high score; quitting mid-game writes
  the 676-byte save and the next start offers CONTINUE, which restores the game (same core orientation
  and level); portrait and landscape gameplay layouts; HD rendering with MSAA; window → device input
  mapping; first-start import from the IPA; a 12,000-frame unattended run without errors.
* Not automated: the focus-loss pause / "PAUSED" overlay, WEB, audio output.

## Still needs a human
* Audio by ear (all 18 effects, the 7 music slots and their cross-fades).
* Feel: swipe sensitivity, pinch range, rotation animation, difficulty over long sessions.
* A real gamepad and a real touchscreen.
