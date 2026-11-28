# Architecture

```
port/
  src/game/       the 18 original classes, reconstructed (one .cpp per original source file:
                  newtonica.cpp, core.cpp, meteo.cpp, hiyoko.cpp, button.cpp, gameover.cpp, title.cpp,
                  background.cpp, font.cpp, sound.cpp, Primitives.cpp) + mathlib (vec.c/mtx.c/quat.c)
                  Headers (<Class>.h, Types.h) were generated from the binary's ObjC metadata by
                  tools/gen_headers.py: same ivars in the same order with the same types.
  src/ios/        stand-ins for the iPhone OS APIs the game calls: NSObject/UITouch/NSSet/NSTimer,
                  Texture2D (Apple sample, as modified in the binary), SoundEngine (Apple sample with
                  Field System's multi-slot music), CgBI PNG decoder, libc random(), file helpers,
                  NTDATA (the original static data tables), gles1.h (GLES 1.1 on desktop GL)
  src/platform/   SDL3 window + OpenGL 2.1 compatibility context, off-screen 320x480 (xN) render target,
                  rotated presentation, mouse/touch/gamepad -> UITouch, virtual accelerometer
  src/core/       paths/portable mode, config.json, logs, zip reader, SHA-256, dump import
  src/main.cpp    UIApplication + app delegate + EAGLView: launch order and the 30 Hz run loop
tools/            Mach-O/ObjC parser, Ghidra scripts, decompile cleaner, header/data generators
re/               decompiler output (private, gitignored)
```

## Runtime
* **Run loop.** A virtual clock drives every `NSTimer` in fire-date order, like CFRunLoop: the 1/30 s
  display timer (`-[EAGLView drawView]`: calc, draw, present), the 0.1 s accelerometer, and the game's own
  one-shot timers (meteor launches, the space chick). Input events are delivered before the timers of
  each iteration. Missed repeating fires are skipped, so the game never fast-forwards after a hitch.
* **Rendering.** The game issues the same OpenGL ES 1.1 calls as on the iPhone; on a desktop GL 2.1
  compatibility context these are the same fixed-function pipeline. The frame goes into an off-screen
  framebuffer of the iPhone's size (320x480 points) times the render scale (HD mode, with MSAA), then
  `present()` draws it into the window rotated the way the phone was held. `glViewport`, `glScissor`,
  `glCopyTexImage2D`, line width and point size are scaled by the render scale.
* **Orientation.** The game reads the accelerometer and switches between landscape (default, 180°),
  portrait (90°) and the other landscape (0°). The port feeds a virtual accelerometer (Q/E keys) and
  rotates the window to follow the game's own orientation state.
* **Touches.** Each finger is one `UITouch` object for its whole life, so the game's pointer comparisons
  work. Pinch is a synthetic second finger moved around the screen centre.
* **Sound.** Uncompressed CAF files mixed by SDL3. Effects behave like OpenAL sources (restart on play),
  music slots loop.
* **Save.** `newtonica102.dat` is the raw 676-byte `mSaveData` struct, byte-compatible with the iPhone.

## Fidelity rules for `src/game/`
* Same class/method names; the selector and address are in a comment above each function.
* Same order of operations and constants; float vs double exactly as the original
  (Thumb-1 code calls a libgcc helper for every float operation, so the precision is explicit).
* Original bugs kept.
* Static tables are read from the original data (`NTDATA(address)`), never retyped: the 396 bytes of
  `__TEXT,__const` (lighting/material constants) are in `src/ios/NtConst.cpp`; the rest (`__DATA`) is read at
  runtime from the user's own executable, which is imported with the other game files. FairPlay encryption
  only covers `__TEXT`, so App Store (encrypted) copies work.
* Built with `-ffp-contract=off` and SSE2 math, so single-precision results match the ARM VFP.

## How the reconstruction was made
1. `tools/macho.py`: the binary keeps its STABS debug map, so all 409 functions have their real names,
   sizes and source files; the ObjC type encodings carry struct field names.
2. Ghidra 12.2 headless, imported as ARMv7 with the soft-float calling convention, the libgcc VFP helpers
   typed (`tools/ghidra/SoftfloatSigs.java`), exported per method (`NewtonicaExport.java`).
3. `tools/clean_decomp.py` resolves literal pools (selectors, ivar offsets, classes, strings, data
   symbols, float constants) and turns helper calls into operators.
4. Methods were rewritten into C++ against the generated headers, then compared with the
   original running in touchHLE.
