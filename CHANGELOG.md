# Changelog

All versions follow [Semantic Versioning](https://semver.org/).
While the version is `0.x`, the API may change between minor versions.
Full policy: [docs/Versiones.md](docs/Versiones.md) (in Spanish).

## [Unreleased]

### Fixed
- CI: the new dynamic-library job had a corrupted smoke-test path that made the whole `ci.yml` workflow invalid (no CI ran for the 0.1.3 commit).

## [0.1.3] - 2026-12-15
Last patch of the 0.1 series: packaging, CI and documentation changes only (engine behaviour is unchanged).

### Changed
- The DLL exports only the public API: every function in `ae.h` is marked `AE_API` (`dllexport` when building the DLL, `dllimport` if `AE_SHARED` is defined). Internal `ae__*` functions used to be exported too. When the tests are built (they call internal functions) the development shared build still exports everything.
- `tools/package.ps1` requires PowerShell 7 (`#requires`) and `USAGE.txt` warns that the Visual C++ Redistributable is needed.

### Fixed
- With `-DBUILD_SHARED_LIBS=ON`, `ascii_engine.dll` is now copied next to the tests, examples and game on every build (it used to be missing or stale, so the executables failed to start or ran against an old version).
- The release workflow fails when `CHANGELOG.md` has no section for the tag, instead of publishing empty notes.

### Added
- CI: "Windows (MSVC dynamic library)" job that builds the DLL, runs the tests and the game smoke test, and checks that the public API alone is enough to link.

## [0.1.2] - 2026-12-15
### Added
- GitHub Actions CI: Windows (MSVC Release and AddressSanitizer, game smoke test) and headless Linux (GCC, Clang and ASan + UBSan).
- Shared library: `-DBUILD_SHARED_LIBS=ON` builds `ascii_engine.dll` (static remains the default).
- GitHub releases with static and dynamic Windows x64 packages (`tools/package.ps1`), also for 0.1.0 and 0.1.1.

### Fixed
- The library did not build with GCC 15 and warnings as errors (`-Warray-parameter` in `ae__shape_distance`).

## [0.1.1] - 2026-12-14
Polish and full code audit. Details in [docs/Auditoria 0.1.1.md](docs/Auditoria%200.1.1.md) (in Spanish).

### Changed
- Text (HUD) lives in its **own layer** that is put on top of the 3D at the end of the frame: 3D drawn after `ae_print` is now visible, and `ae_get_cell` can be used mid-frame.
- `stats.raster_ms` measures only the time spent inside `ae_draw_*` (it used to include game logic).
- The first frame uses `dt = 1/60` instead of the load time.
- Huge grids reduce the effective sub-samples (16 M sample limit) instead of reserving gigabytes.

### Fixed
- NaN in vertices, materials, lights, matrices or UVs caused out-of-bounds reads in glyph selection.
- `ae_mesh_recompute_normals` wrote out of bounds with out-of-range indices.
- The BMP loader overflowed integers with huge dimensions or a height of `INT_MIN`.
- Triangles clipped with one vertex lying on a clip plane were wrongly discarded (orientation computed from 3 vertices).
- `ae_mat4_look_at` returned NaN with the camera looking straight up/down or a zero `up`.
- Cameras with `near <= 0`, `far <= near` or an invalid `fov` left the screen empty.
- Negative volume inverted the sound phase; NaN pan/pitch.
- Layout memory reservations were unchecked; they are now all-or-nothing.
- Win32: repainting during a resize could read a freed framebuffer.
- Void Runner: rumble was not switched off after losing or pausing; the engine sound kept playing while paused.
- `model_viewer`: `[`/`]` reacted to the Windows/Menu keys; zoom could invert.

### Added
- 10 audit regression tests (398 checks in total).

## [0.1.0] - 2026-12-14
First public version (alpha).

### Added
- C99 static library `ascii_engine` with an `extern "C"` API (usable from C++) and header-only math (`ae_math.h`).
- Software rasterizer: homogeneous clipping, perspective-correct interpolation, Blinn-Phong with up to 8 lights, fog, textures (BMP, checkerboard), alpha test, lines, glyphs and text anchored in 3D.
- Glyph selection by **shape measured on the real font** (2×3 vector + density + stroke angle), contrast enhancement, deterministic LUT, density mode, restrictable charset.
- Oriented edges `| / - \ _` comparing the edge angle with each letter's measured angle at the current cell scale.
- Glyph **temporal stability** (hysteresis): -50 % flicker in slow motion (`ae_set_temporal_stability`).
- HUE / FULL / MONO colour modes and tinted background.
- Win32 window that stretches the grid to the window size **with no gaps** (also while dragging), 3 grid modes, fullscreen.
- Input: keyboard, raw mouse (FPS mode), XInput gamepads with rumble, event injection for tests.
- Audio: 32-voice stereo mixer with limiter, sfxr-style synthesizer, WAV, 3D sound and text tracker.
- Text, ANSI text and BMP captures.

[Unreleased]: https://github.com/jjalv922/ascii_engine/compare/v0.1.3...HEAD
[0.1.3]: https://github.com/jjalv922/ascii_engine/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/jjalv922/ascii_engine/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/jjalv922/ascii_engine/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/jjalv922/ascii_engine/releases/tag/v0.1.0
