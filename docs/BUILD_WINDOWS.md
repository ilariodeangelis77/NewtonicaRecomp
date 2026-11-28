# Building on Windows (MSYS2 / MinGW-w64)

1. Install [MSYS2](https://www.msys2.org/) and the toolchain:
   ```sh
   pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja \
                      mingw-w64-x86_64-sdl3 mingw-w64-x86_64-python
   ```
2. Configure and build (no game files are needed to build):
   ```sh
   cmake -S port -B port/build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build port/build
   ```

| Option | Default | Meaning |
|---|---|---|
| `NEWTONICA_FETCH_SDL3` | OFF | fetch and build SDL3 `release-3.2.20` instead of the system package |
| `NEWTONICA_TEST_HOOKS` | ON | compile the `NEWTONICA_*` environment-variable test hooks (see TESTING.md) |

Run from the build folder with `SDL3.dll` and `libwinpthread-1.dll`, `libstdc++-6.dll`,
`libgcc_s_seh-1.dll` from `mingw64/bin` next to the exe (or on `PATH`, as `PlayNewtonicaPort.bat` does).
`python -I tools/package.py` builds a self-contained zip in `dist/` (no game data inside).

Requirements at runtime: OpenGL 2.1 with framebuffer objects (any GPU from the last 15 years), and your
own copy of Newtonica 1.0 (.ipa or newtonica.app; App Store encrypted copies are fine), imported on first start.

## Re-running the reverse-engineering pipeline
Only needed to regenerate the decompiled reference in `re/` (Ghidra 12.2, Java 21):
```sh
analyzeHeadless re/ghidra_proj newtonica -import extracted/Payload/newtonica.app/newtonica \
    -processor ARM:LE:32:v7 -cspec default \
    -postScript SetSoftfp.java -postScript SoftfloatSigs.java -postScript NewtonicaExport.java re/decomp \
    -scriptPath tools/ghidra
python -I tools/clean_decomp.py extracted/Payload/newtonica.app/newtonica re/decomp re/clean
python -I tools/dump_data.py extracted/Payload/newtonica.app/newtonica re/data_tables.txt
python -I tools/gen_headers.py extracted/Payload/newtonica.app/newtonica <out dir>   # class headers
```
