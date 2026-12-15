# ASCII Engine

**A software 3D engine in C99 where every pixel is an ASCII character**, chosen by the **actual shape of the glyph in the font** rather than by brightness alone.

Static or dynamic library with no dependencies and an `extern "C"` API usable from both C and C++. It includes graphics, input, audio, a sample game and a quality test suite.

![Void Runner, the sample game, with the engine settings panel open](docs/media/void_runner.png)

> **Status: alpha (v0.1.3).** It works and is tested, but the API may still change between `0.x` releases, and the window, audio and gamepad backends are Windows-only. See [Limitations](#limitations).

---

## What makes it different

Most ASCII renderers map brightness to characters through a fixed ramp (` .:-=+*#%@`). ASCII Engine **measures the font you are actually using**, at its real size, and picks the glyph whose ink best matches what is inside each cell:

![Cube, sphere and torus rendered in ASCII](docs/media/escena.png)

```
     ||---------\_        ;a--@@--g,       ;jQ&%TTTT%by_
     |\\@@@@@@@@@@\     ./UQQ@@@@@@@\_   /yQ&l^---_ '!TQ\
     |:\\@@@@@____-\    /SIQQQQ@@@@@Q\   |SQG/      \ !IQ\
     |::|----^:::::/    |!IIIOD&&&&&&|-  |!QQ|       \:SQ&|
      \:|::::::::::|    \-!!!IXIIIIII/   \!IQ\\      /}Q@G|
```

- **Shape, not just brightness.** Each cell is rendered with several sub-samples (4×8 by default) and compared against the measured ink of every glyph in 6 regions. A cell lit only on its left side becomes `[`, not just some grey character.
- **Edges at the exact angle.** Object outlines are drawn with `| / - \ _` by comparing the edge angle with the measured angle of each glyph (in Consolas, `/` measures 66°). When you stretch the window, the slope of `/` changes and the engine accounts for it.
- **Less flicker.** A cell keeps its glyph when the new candidate is only marginally better: half as many glyph changes in slow motion.
- **No gaps.** The character grid stretches to cover the whole window at any size, even while you drag its border.

## Features

| Area | Includes |
|---|---|
| **Graphics** | Software rasterizer with clipping, perspective-correct interpolation, Blinn-Phong with up to 8 lights, fog, textures, alpha test, lines, 3D-anchored glyphs and text, primitive meshes and OBJ models |
| **ASCII** | Font (including your own `.ttf`), size, grid density, allowed characters, sub-samples, shape contrast, temporal stability, color (hue, true color, monochrome) and tinted background. All adjustable at runtime |
| **Window** | 3 grid modes (font-driven, fixed columns, fixed cells), fullscreen, captures as plain text, ANSI-colored text and BMP images |
| **Input** | Keyboard, raw mouse with first-person camera mode, Xbox gamepads (XInput) with rumble, event injection for tests |
| **Audio** | 32-voice stereo mixer with limiter, sound effect synthesizer, WAV, positional 3D audio and music written as text |
| **Quality** | 398 checks (MSVC `/W4 /WX`, AddressSanitizer, GCC `-pedantic`), fuzzing, benchmark and a pixel-by-pixel "no gaps" test |

## Getting started

Requirements: Windows 10/11, CMake ≥ 3.16 and Visual Studio or its Build Tools (MSVC).

```powershell
git clone https://github.com/jjalv922/ascii_engine.git
cd ascii_engine
cmake -S . -B build
cmake --build build --config Release
.\build\game\Release\void_runner.exe
```

Other executables:

```powershell
.\build\examples\Release\hello_cube.exe
.\build\examples\Release\model_viewer.exe game\assets\ship.obj
.\build\tests\Release\ae_tests.exe
```

## Prebuilt libraries

Each [release](https://github.com/jjalv922/ascii_engine/releases) has two Windows x64 packages (MSVC, `/MD`) with the headers:

- `...-static.zip`: link `ascii_engine.lib` plus `user32`, `gdi32` and `winmm`.
- `...-dynamic.zip`: link the import library `ascii_engine.lib` and ship `ascii_engine.dll` with your program.

To build the DLL yourself, configure with `-DBUILD_SHARED_LIBS=ON`. The DLL exports only the public API (`AE_API` in `ae.h`); define `AE_SHARED` before including `ae.h` to use `dllimport` (optional). Packages need the Microsoft Visual C++ Redistributable (x64).

## Minimal example

```c
#include <ae/ae.h>

int main(void) {
    ae_config cfg = ae_default_config();
    ae_context* ctx = ae_create(&cfg);
    ae_mesh* cube = ae_mesh_cube(1.5f);
    ae_material mat = ae_default_material();
    ae_camera cam = ae_default_camera();

    while (ae_running(ctx)) {
        ae_begin_frame(ctx);
        ae_set_camera(ctx, &cam);
        ae_draw_mesh(ctx, cube, ae_mat4_rotate_y((float)ae_time(ctx)), &mat);
        ae_print(ctx, 1, 1, ae_rgb(1, 1, 1), "Hello ASCII");  /* text layer, always on top of 3D */
        ae_end_frame(ctx);
    }
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
    return 0;
}
```

C++ works the same way; `ae_math.h` also adds operators (`+ - *`) for vectors, matrices and quaternions.

## Using it in your project

With CMake, as a subdirectory or git submodule:

```cmake
add_subdirectory(ascii_engine)
target_link_libraries(my_game PRIVATE ascii_engine)
```

Or fetching a specific release:

```cmake
include(FetchContent)
FetchContent_Declare(ascii_engine
    GIT_REPOSITORY https://github.com/jjalv922/ascii_engine.git
    GIT_TAG v0.1.3)
FetchContent_MakeAvailable(ascii_engine)
target_link_libraries(my_game PRIVATE ascii_engine)
```

As a subproject only the library is built: examples, game and tests are turned off.

## Void Runner

The sample game (C++17), in [`game/`](game/). You fly a ship down an endless corridor: dodge blocks, slip through gaps and under beams, collect gold rings (points) and blue orbs (shield). The speed keeps rising. It uses almost every part of the engine.

| Action | Keyboard | Gamepad |
|---|---|---|
| Move | `WASD` / arrow keys | left stick |
| Boost (more speed, double score) | `Space` | A |
| Pause | `P` | Start |
| Engine panel | `Tab` | — |
| Fullscreen / capture | `F11` / `F12` | — |

With the panel open, `F1`–`F9`, `T` and `PgUp/PgDn` change the glyph mode, edges, color, font, grid, sub-samples, background and stability while you play.

`void_runner.exe --smoke` plays by itself for a few seconds, saves a capture and exits (automated test).

## Documentation

The [`docs/`](docs/00%20Inicio.md) folder is an [Obsidian](https://obsidian.md) vault, also readable on GitHub. It is written in Spanish:

- [Home](docs/00%20Inicio.md): index.
- [Technical summary](docs/Resumen%20tecnico.md): the whole engine on one page.
- [Glyph selection](docs/Seleccion%20de%20glifos.md): how each character is chosen.
- [Render pipeline](docs/Pipeline%20de%20render.md) and [Window and scaling](docs/Ventana%20y%20escalado.md).
- [API quick reference](docs/API%20rapida.md) and [Building and using](docs/Compilar%20y%20usar.md).
- [Quality tests](docs/Tests%20de%20calidad.md): what is checked and measured performance.
- [Roadmap](docs/Roadmap%20-%20Mejoras.md): improvement analysis ranked by impact.

## Performance

Single CPU core, 60 cubes plus a torus (~1400 visible triangles):

| Window | Font | Sub-samples | Cells | FPS |
|---|---|---|---|---|
| 1280×720 | 16 px | 4×8 | 160×45 | ~177 |
| 1280×720 | 16 px | 2×4 | 160×45 | ~347 |
| 1920×1080 | 12 px | 3×6 | 320×90 | ~79 |

Measured on a single machine; results vary. The benchmark ships with `ae_tests.exe`.

## Limitations

- Window, audio and gamepads work on **Windows only**. Other systems get a headless mode (tests, servers); porting means implementing about 20 functions in `src/platform/`.
- Rendering runs on **a single core**. Multithreading is the next major planned improvement.
- No shadows or character animation yet. See the [roadmap](docs/Roadmap%20-%20Mejoras.md).

## Versioning

[Semantic Versioning](https://semver.org/). Changes for each release are listed in [`CHANGELOG.md`](CHANGELOG.md). In code, the version is available through `ae_version_string()` and the `AE_VERSION_*` macros in `ae.h`.

## License

[Apache License 2.0](LICENSE). Copyright 2026 jjalv922.

In short (the legal text in [`LICENSE`](LICENSE) is what counts): **you may use, modify and distribute the engine**, including in commercial projects, **provided that you**:

- include the license and the [`NOTICE`](NOTICE) file with the original attribution,
- keep the copyright notices in the files,
- clearly mark any files you modified,
- and do not use the author's or the project's name to present your version as the original.
