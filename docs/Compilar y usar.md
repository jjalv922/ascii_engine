---
tags: [build]
---
# Compilar y usar

Volver a [[00 Inicio]]

## Requisitos
- Windows 10/11, CMake ≥ 3.16, Visual Studio Build Tools (MSVC). También compila con Clang/GCC.
- Sin dependencias externas: enlaza `user32 gdi32 winmm` (ya declarado en CMake y con `#pragma comment`). XInput se carga en ejecución.

## Compilar todo (PowerShell)
```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\tests\Release\ae_tests.exe
.\build\examples\Release\hello_cube.exe
.\build\game\Release\void_runner.exe
```

## Opciones de CMake
| Opción | Defecto | Efecto |
|---|---|---|
| `AE_BUILD_EXAMPLES` | ON* | `hello_cube`, `model_viewer` |
| `AE_BUILD_GAME` | ON* | `void_runner` |
| `AE_BUILD_TESTS` | ON* | `ae_tests` + `ctest` |
| `AE_WARNINGS_AS_ERRORS` | ON* | /WX o -Werror |

\* ON cuando el motor es el proyecto principal; OFF cuando se incluye como subproyecto (solo se compila la librería).
| `AE_ASAN` | OFF | AddressSanitizer (y UBSan en GCC/Clang) |

## Usarlo en tu proyecto
**Con CMake** (copia o submódulo de git):
```cmake
add_subdirectory(ascii_engine)
target_link_libraries(mi_juego PRIVATE ascii_engine)
```
**Con FetchContent** (descarga una versión etiquetada):
```cmake
include(FetchContent)
FetchContent_Declare(ascii_engine GIT_REPOSITORY https://github.com/jjalv922/ascii_engine.git GIT_TAG v0.1.0)
FetchContent_MakeAvailable(ascii_engine)
target_link_libraries(mi_juego PRIVATE ascii_engine)
```
**Sin CMake**: añade `include/` a las rutas, enlaza `build/Release/ascii_engine.lib` (las libs de sistema vienen por `#pragma comment`).

## Ejecutables de ejemplo
- `hello_cube`: cubo + toro. `1/2` modo de glifo, `E` aristas, `C` color, `+/-` fuente, `F11`.
- `model_viewer [ruta.obj]`: órbita con ratón, rueda zoom, `W` alambre con líneas 3D, `B` fondo tintado, `PgUp/PgDn` densidad, `[ ]` sub‑muestras, `S` guarda `captura.txt` y `captura_ansi.txt` (ábrela con `type` en una terminal con color).
- `void_runner`: ver [[Juego - Void Runner]].

## Portar a otra plataforma
Implementar las funciones `ae__plat_*` de `src/ae_internal.h` (≈20). `ae_platform_null.c` es la plantilla (ya compila y pasa los tests en modo headless con GCC). Ver [[Roadmap - Mejoras#Plataforma e input]].
