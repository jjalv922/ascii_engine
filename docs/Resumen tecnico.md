---
tags: [contexto, resumen]
---
# Resumen técnico (una página)

Leer esto en vez del código. Volver a [[00 Inicio]].

## Qué es
Librería C99 (`ascii_engine`; estática por defecto, DLL con `-DBUILD_SHARED_LIBS=ON`, que exporta solo las funciones `AE_API` de `ae.h`; con tests se exporta todo porque usan `ae__*`), API `ae_*` en `include/ae/ae.h`, math header‑only en `ae_math.h`. Windows real (Win32/GDI/waveOut/XInput); otras plataformas solo headless (`src/platform/ae_platform_null.c`). Compila con CMake (VS 2026 Build Tools detectado por defecto).

## Flujo de un frame
`ae_begin_frame` (tiempo, eventos, mandos, re‑layout si cambió ventana/fuente, intercambio de historia, vaciar capa de texto, limpiar raster) → `ae_draw_*` (raster a sub‑muestras, marcan `resolved = 0`) y HUD (`ae_print`…, escribe en la **capa de texto** `overlay`), en cualquier orden → `ae_end_frame` llama a `ae__finalize_cells`: **resolve** (sub‑muestras→celdas) si hace falta + texto encima → compone glifos estirados y presenta. `ae_get_cell` y las capturas también pasan por `ae__finalize_cells`.

## Ficheros clave
| Fichero | Responsabilidad |
|---|---|
| `src/ae_internal.h` | `struct ae_context`, `ae_font`, `ae__input`, interfaz de plataforma `ae__plat_*` |
| `src/ae_core.c` | config por defecto, create/destroy, bucle, `ae__compute_grid`, setters en caliente, cámara/luces |
| `src/ae_raster.c` | clipping 6 planos, edge functions, perspectiva correcta, Blinn‑Phong, niebla, líneas, sprites 3D |
| `src/ae_resolve.c` | celda: tono→aristas (laplaciano 1/z + pliegues de normal, PCA)→glifo material→forma/densidad→color |
| `src/ae_glyph.c` | medir fuente (vector 2×3, densidad, ángulo de tinta), charset, LUT 8⁶, matching |
| `src/ae_present.c` | mapas píxel→celda con escala fraccional (bilineal), composición, `ae_save_screenshot_bmp` |
| `src/ae_ui.c` | texto, cajas, `ae_print_big` (rasteriza fuente grande y la convierte a ASCII), capturas txt/ANSI |
| `src/ae_audio.c` | mezclador 32 voces, synth ADSR, WAV, 3D, tracker de texto, limitador |
| `src/platform/ae_platform_win32.c` | ventana, WM_*, raw input, GDI font raster, waveOut hilo, XInput dinámico |

## Invariantes (no romper)
- Mano derecha, cámara mira −Z, matrices column‑major `m[col*4+row]`, NDC z∈[−1,1], depth guardado 0..1 (1 = vacío).
- Caras frontales CCW vistas desde fuera. En pantalla (y abajo) frontal ⇔ área < 0.
- `ctx->lin` guarda **1/profundidad lineal** (afín en pantalla para planos → laplaciano 0).
- Cada píxel de ventana pertenece a una única celda; anchos de celda difieren ≤1 px (test `test_no_gaps`).
- La LUT de forma se evalúa en el **centro del cubo cuantizado** → determinista (test lo verifica).
- `ae_font` se normaliza sobre el charset activo; cambiar charset/fuente resetea LUT.
- Charset restringido también limita los glifos de arista; el glifo de material (`ae_material.glyph`) es explícito y no se filtra.
- `ctx->prev_glyph` (por celda, solo lectura en el frame) = glifo del frame anterior | bit 7 si salió de la ruta de aristas; el resolve escribe en `next_glyph` y `ae_begin_frame` los intercambia. Todo cambio que invalide las celdas (fuente, charset, modo de glifo, cols/rows) debe poner `ctx->history_reset = 1`.
- Todo lo que cambie el G‑buffer debe poner `ctx->resolved = 0`; todo lo que lea celdas finales debe llamar a `ae__finalize_cells` (no a `ae__ensure_resolved`).
- **NaN**: usar `ae__sat` / `ae__finite` (por bits), nunca `ae_clampf` ni `x != x` antes de convertir a índice: la librería compila con `/fp:fast`.
- Reservas del layout "todo o nada"; muestras del raster limitadas a `AE_MAX_RASTER_SAMPLES` (`ctx->sx/sy` efectivos pueden ser menores que `cfg.subsamples_*`).
- Audio: todo acceso a voces/música bajo mutex; `ae_audio_render` solo sin dispositivo (headless).
- Toda función nueva de `ae.h` lleva `AE_API` (si no, no entra en la DLL; el trabajo CI «dynamic library» lo detecta).
- Warnings = errores (/W4 /WX, ‑Wall ‑Wextra ‑Werror).

## Comandos
- Compilar: `cmake -S . -B build` y `cmake --build build --config Release`
- Tests: `build/tests/Release/ae_tests.exe [--no-perf]` (escribe `snapshot_*.txt/.bmp` en `build/tests`)
- Humo del juego: `build/game/Release/void_runner.exe --smoke` (juega solo ~4 s, guarda `smoke_void_runner.bmp/.txt`)
- CI: `.github/workflows/ci.yml` (Windows MSVC estática/DLL/ASan, Linux GCC/Clang/ASan+UBSan), ver [[Tests de calidad]]
- ASan: `cmake -S . -B build-asan -DAE_ASAN=ON` + `--config Debug` (necesita el bin de MSVC en PATH para la DLL de ASan)

## Trampas conocidas
- `wb` ya existe en resolve (acumulador de color): no reutilizar el nombre (C4456).
- Con `/fp:fast` (Release MSVC) `v - v == 0` y `v != v` no detectan NaN: los tests de NaN pasaban en Debug y fallaban en Release.
- Códigos de tecla: `'['`/`']'` en ASCII son VK_LWIN/VK_APPS; usar `0xDB`/`0xDD`.
- Los tests de render que comparan dos frames deben crear contexto nuevo o usar `ae_set_temporal_stability(ctx, 0)`: la histéresis hace que el 2.º frame dependa del 1.º.
- MSVC en C exige inicializar `static const` (C4132).
- Consolas 16 px → celda 8×16; `ae__compute_grid` redondea (no trunca).
- `XInputGetState` es lento con mandos desconectados → reintento cada 1 s.
- El juego busca `assets/ship.obj` relativo al cwd (CMake lo copia junto al exe).

Detalle: [[Arquitectura]], [[Pipeline de render]], [[Seleccion de glifos]].
