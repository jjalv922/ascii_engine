---
tags: [moc, ascii-engine]
---
# ASCII Engine — Inicio

Motor 3D **por software** en C99 (usable desde C++) donde el único "píxel" es un **carácter ASCII**. El 3D se rasteriza a un buffer de sub‑muestras y cada celda elige el carácter cuya **forma real en la fuente** más se parece a lo renderizado.

> [!tip] Si vuelves tras un tiempo
> Lee primero [[Resumen tecnico]]: resume todo en una página y evita leer el código.

## Mapa de notas
| Tema | Nota |
|---|---|
| Visión general y módulos | [[Arquitectura]] |
| Del triángulo al carácter | [[Pipeline de render]] |
| Cómo se elige cada letra (lo más importante) | [[Seleccion de glifos]] |
| Fuente, tamaño, densidad, redimensionado sin huecos | [[Ventana y escalado]] |
| Teclado, ratón, mandos | [[Input]] |
| Mezclador, sintetizador, tracker, 3D | [[Audio]] |
| Chuleta del API | [[API rapida]] |
| Compilar y enlazar en tu proyecto | [[Compilar y usar]] |
| Juego de prueba | [[Juego - Void Runner]] |
| Tests, ASan, GCC, rendimiento | [[Tests de calidad]] |
| Auditoría de la 0.1.1 (fallos y correcciones) | [[Auditoria 0.1.1]] |
| Versiones, CHANGELOG, cómo publicar | [[Versiones]] |
| Análisis ambicioso de mejoras | [[Roadmap - Mejoras]] |

## Estado (2026‑12‑15)
- Librería `ascii_engine` (estática; DLL con `-DBUILD_SHARED_LIBS=ON`) + ejemplos `hello_cube`, `model_viewer` + juego `void_runner` (C++).
- Versión **0.1.3** (alfa, último parche de la 0.1): pulido y auditoría en 0.1.1 (ver [[Auditoria 0.1.1]]), CI y DLL en 0.1.2/0.1.3.
- **398 comprobaciones de calidad, 0 fallos** (MSVC /W4 /WX, AddressSanitizer, GCC ‑pedantic). Ver [[Tests de calidad]].
- ~177 fps a 1280×720 con 1400 triángulos (CPU, un hilo).

## Estructura de carpetas
```
include/ae/ae.h        API público (todo extern "C")
include/ae/ae_math.h   vectores, matrices, cuaterniones (header-only, operadores C++)
src/                   núcleo portable (core, raster, resolve, glyph, present, ui, input, mesh, texture, audio)
src/platform/          win32 (ventana GDI, fuentes GDI, waveOut, XInput) | null (POSIX headless)
examples/              hello_cube.c, model_viewer.c
game/                  void_runner.cpp + assets/ship.obj
tests/                 batería de calidad (ae_tests)
docs/                  esta bóveda
```
