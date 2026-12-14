# Changelog

Todas las versiones siguen [Versionado Semántico](https://semver.org/lang/es/).
Mientras la versión sea `0.x`, el API puede cambiar entre versiones menores.
Política completa: [docs/Versiones.md](docs/Versiones.md).

## [Sin publicar]

## [0.1.2] - 2026-12-15
### Añadido
- CI en GitHub Actions: Windows (MSVC Release y AddressSanitizer, humo del juego) y Linux sin ventana (GCC, Clang y ASan + UBSan).
- Librería dinámica: `-DBUILD_SHARED_LIBS=ON` genera `ascii_engine.dll` (la estática sigue siendo la opción por defecto).
- Releases en GitHub con paquetes Windows x64 estático y dinámico (`tools/package.ps1`), también para 0.1.0 y 0.1.1.

### Corregido
- La librería no compilaba con GCC 15 y warnings como errores (`-Warray-parameter` en `ae__shape_distance`).

## [0.1.1] - 2026-12-14
Pulido y auditoría completa del código. Detalle en [docs/Auditoria 0.1.1.md](docs/Auditoria%200.1.1.md).

### Cambiado
- El texto (HUD) vive en una **capa propia** que se pone encima del 3D al final del frame: el 3D dibujado después de `ae_print` ya se ve, y `ae_get_cell` se puede usar a mitad de frame.
- `stats.raster_ms` mide solo el tiempo dentro de `ae_draw_*` (antes incluía la lógica del juego).
- El primer frame usa `dt = 1/60` en vez del tiempo de carga.
- Rejillas enormes reducen las sub-muestras efectivas (límite de 16 M muestras) en vez de reservar gigabytes.

### Corregido
- NaN en vértices, materiales, luces, matrices o UV provocaba lecturas fuera de memoria en la selección de glifos.
- `ae_mesh_recompute_normals` escribía fuera de memoria con índices fuera de rango.
- El cargador BMP desbordaba enteros con dimensiones enormes o alto `INT_MIN`.
- Triángulos recortados con un vértice sobre un plano de recorte se descartaban por error (orientación calculada con 3 vértices).
- `ae_mat4_look_at` devolvía NaN con la cámara mirando en vertical o `up` nulo.
- Cámaras con `near <= 0`, `far <= near` o `fov` inválido dejaban la pantalla vacía.
- Volumen negativo invertía la fase del sonido; pan/pitch NaN.
- Reservas de memoria del layout sin comprobar; ahora son "todo o nada".
- Win32: el repintado durante el redimensionado podía leer un framebuffer liberado.
- Void Runner: la vibración no se apagaba tras perder o pausar; el motor sonaba en pausa.
- `model_viewer`: `[`/`]` reaccionaban a las teclas Windows/Menú; el zoom podía invertirse.

### Añadido
- 10 tests de regresión de la auditoría (398 comprobaciones en total).

## [0.1.0] - 2026-12-14
Primera versión pública (alfa).

### Añadido
- Librería estática C99 `ascii_engine` con API `extern "C"` (usable desde C++) y matemáticas header-only (`ae_math.h`).
- Rasterizador por software: recorte homogéneo, perspectiva correcta, Blinn-Phong con hasta 8 luces, niebla, texturas (BMP, tablero), alpha test, líneas, glifos y texto anclados en 3D.
- Selección de glifos por **forma medida en la fuente real** (vector 2×3 + densidad + ángulo de trazo), realce de contraste, LUT determinista, modo densidad, charset restringible.
- Aristas orientadas `| / - \ _` comparando el ángulo del borde con el ángulo medido de cada letra a la escala actual de la celda.
- **Estabilidad temporal** (histéresis) de glifos: −50 % de parpadeo en movimiento lento (`ae_set_temporal_stability`).
- Modos de color HUE / FULL / MONO y fondo tintado.
- Ventana Win32 que estira la rejilla al tamaño de la ventana **sin huecos** (también durante el arrastre), 3 modos de rejilla, pantalla completa.
- Input: teclado, ratón raw (modo FPS), mandos XInput con vibración, inyección de eventos para tests.
- Audio: mezclador estéreo de 32 voces con limitador, sintetizador tipo sfxr, WAV, sonido 3D y tracker de texto.
- Capturas en texto, texto ANSI y BMP.
- Mallas primitivas y cargador OBJ.
- Plataforma nula (sin ventana) para servidores, tests y sistemas no Windows.
- Juego de prueba **Void Runner** (C++17) con panel de ajustes del motor en caliente y modo `--smoke`.
- 356 comprobaciones de calidad (MSVC /W4 /WX, AddressSanitizer, GCC `-pedantic`), benchmark y documentación en `docs/` (bóveda de Obsidian).

[Sin publicar]: https://github.com/jjalv922/ascii_engine/compare/v0.1.2...HEAD
[0.1.2]: https://github.com/jjalv922/ascii_engine/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/jjalv922/ascii_engine/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/jjalv922/ascii_engine/releases/tag/v0.1.0
