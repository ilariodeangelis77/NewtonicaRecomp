# Third-party components

| Component | Where | Licence |
|---|---|---|
| [SDL3](https://github.com/libsdl-org/SDL) | linked (not in this repository; `SDL3.dll` in release zips) | zlib |
| [stb_image, stb_image_write, stb_truetype](https://github.com/nothings/stb) | `port/third_party/` | MIT or public domain (your choice) |
| [nlohmann/json](https://github.com/nlohmann/json) | `port/third_party/json.hpp` | MIT |
| [Poiret One](https://fonts.google.com/specimen/Poiret+One) by Denis Masharov | `port/res/fonts/` | SIL Open Font License 1.1 (text included) |
| [Josefin Sans](https://fonts.google.com/specimen/Josefin+Sans) by Santiago Orozco | `port/res/fonts/` | SIL Open Font License 1.1 (text included) |
| MinGW-w64 runtime (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`) | release zips only | GPL with the GCC Runtime Library Exception / MIT-style |

The game's own font, images, sounds and data tables are never included: they are read at runtime
from the user's own copy of Newtonica.
