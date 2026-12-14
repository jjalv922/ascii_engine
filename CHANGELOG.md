# Changelog

Todas las versiones siguen [Versionado Semántico](https://semver.org/lang/es/).
Mientras la versión sea `0.x`, el API puede cambiar entre versiones menores.
Política completa: [docs/Versiones.md](docs/Versiones.md).

## [Sin publicar]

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

[Sin publicar]: https://github.com/jjalv922/ascii_engine/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/jjalv922/ascii_engine/releases/tag/v0.1.0
