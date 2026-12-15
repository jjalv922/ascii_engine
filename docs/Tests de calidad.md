---
tags: [tests, calidad]
---
# Tests de calidad

Volver a [[00 Inicio]] · Código: `tests/` (micro‑framework propio, sin dependencias)

## Cómo ejecutar
```powershell
.\build\tests\Release\ae_tests.exe            # todo + benchmark
.\build\tests\Release\ae_tests.exe --no-perf  # sin benchmark
ctest --test-dir build -C Release
```
Las capturas (`snapshot_*.txt`, `snapshot_escena.bmp`) quedan en `build/tests/` para inspección visual.

## Qué se comprueba (43 tests, 398 comprobaciones)
| Área | Tests |
|---|---|
| Matemáticas | versión (macros = cadena = librería), inversa (50 TRS), cuaternión vs matriz, slerp, look‑at, perspectiva near→−1 far→+1 |
| Mallas | todas las primitivas: índices válidos, normales unitarias, **winding coherente al 100 %**, **volumen por teorema de la divergencia** vs analítico (cubo, caja, esfera, cilindro, cono, toro); OBJ (quads, índices negativos, `v//vn`, CRLF, normales calculadas, inválidos); texturas (repeat, bilineal) |
| Glifos | fuente sintética (vacío→espacio, lleno→`#`, mitades→`L R T _`); fuente real: blanco→glifo denso, izquierda→tinta a la izquierda, arriba→tinta arriba, **LUT = búsqueda exacta en 2000 vectores**, rampa monótona, ángulos `| - / \`, charset respetado; realce de contraste |
| Rejilla | fórmulas de los 3 modos, acotado; **sin huecos**: 6 tamaños × 3 modos, celdas contiguas, ±1 px, cada píxel escrito (centinela); cambios en caliente de fuente/rejilla/sub‑muestras |
| Render | escena vacía, cubo centrado, **orden de profundidad** independiente del orden de dibujo, recorte (detrás de cámara, cruza plano cercano, coords 1e6, sin NaN), culling y doble cara, glifo de material, sprites 3D ocultos/visibles, proyección, **aristas presentes y determinismo** (2 renders idénticos), charset limitado, **sin falsas aristas en suelo rasante**, capa de texto, texto gigante, 3 modos de color + fondo |
| Estabilidad temporal | 60 frames de giro lento: **≥ 40 % menos cambios de glifo** que sin histéresis y **≤ 8 % de celdas** distintas de la elección sin historia (15 % con la fuente sintética, con muchos empates); escena estática → 0 cambios e idéntica; cambiar charset o rejilla borra la historia (ningún glifo prohibido sobrevive) |
| Audio | silencio, synth (duración exacta), fin de voz, pan, **40 voces saturando → limitador en [−1,1]**, robo de voces, destruir sonido sonando, ids inválidos, 3D (derecha más fuerte, fuera de rango mudo), WAV 8/16/float, truncado/cabecera/6 canales rechazados, tracker (suena, termina, errores de sintaxis) |
| Input | down/pressed/released, flanco de un frame, pulsación sub‑frame, celda de ratón, desborde de texto, soltar todo |
| Robustez | **fuzz** 3000 iteraciones de OBJ/tracker/WAV aleatorios, punteros NULL, 300 frames con redimensiones, cambios de fuente y sub‑muestras |
| Auditoría 0.1.1 | 3D dibujado después del texto, NaN en todas las entradas (forma y densidad), orientación de polígonos recortados, cámara vertical, cámara degenerada, normales con índices malos, BMP gigante, `dt` del primer frame, volumen negativo, rejilla enorme limitada. Ver [[Auditoria 0.1.1]] |
| C++ | `unique_ptr` con deleters, operadores, `ae_printf` con `std::string` |
| Rendimiento | benchmark 3 configuraciones + A/B con y sin histéresis |

## Resultados (2026‑12‑14)
| Configuración | Resultado |
|---|---|
| MSVC (VS Build Tools, toolset 14.51) Release, /W4 /WX | **398/398 OK** (406 con benchmark), 0 warnings |
| MSVC Debug + **AddressSanitizer** | **398/398 OK**, sin errores de memoria |
| GCC 4.9 `-std=c99 -pedantic -Wall -Wextra -Wshadow` + G++ C++14, plataforma nula | **394/394 OK**, 0 warnings (ángulos omitidos: fuente sintética) |
| `void_runner --smoke` (ventana, audio, input inyectado reales) | sale con 0, captura correcta |

## Rendimiento
CPU un hilo, 60 cubos + toro de 2304 triángulos (~1400 tras culling):

| Ventana | Fuente | Muestras | Celdas | Raster | ms/frame | FPS | raster / ascii / composición |
|---|---|---|---|---|---|---|---|
| 1280×720 | 16 px | 4×8 | 160×45 | 640×360 | 5.65 | 177 | 2.72 / 1.43 / 1.50 |
| 1280×720 | 16 px | 2×4 | 160×45 | 320×180 | 2.88 | 347 | 0.88 / 0.51 / 1.49 |
| 1920×1080 | 12 px | 3×6 | 320×90 | 960×540 | 12.67 | 79 | 5.89 / 3.52 / 3.26 |

Fila A/B en la misma ejecución (1280×720, 4×8): **5.70 ms con histéresis frente a 5.66 ms sin ella** (176 vs 177 fps) → coste despreciable.

0.1.1 frente a 0.1.0 en la misma máquina (con carga, 3 rondas alternas): 15.96/16.09/11.47 ms frente a 15.25/16.12/11.15 ms → sin diferencia medible. Desde 0.1.1 `raster_ms` mide solo el tiempo dentro de `ae_draw_*` (antes incluía la lógica del juego).

## Errores encontrados y corregidos gracias a las pruebas
- Triángulos degenerados en los polos de la esfera (condición invertida).
- Falsas aristas en suelos rasantes → cambio a laplaciano de 1/z (+ test de regresión).
- Aristas de pliegue de 2 muestras de grosor → solo vecinos derecha/abajo.
- Puntuación del juego truncada a 0 cada frame; llama apuntando hacia la nave.
- `ae_sound_synth(NULL, NULL)` desreferenciaba NULL.
- `ae_set_font` sin rasterizador fallaba → fuente sintética como respaldo completo.
- Primera versión de la histéresis rompía el determinismo de aristas: una celda de forma que daba `-` se trataba como arista en el frame siguiente → la historia guarda ahora un bit "vino de aristas".
- Auditoría 0.1.1: 13 fallos del motor (lectura y escritura fuera de memoria con NaN, índices malos y BMP gigantes, 3D tras el texto invisible…) → ver [[Auditoria 0.1.1]].
- El test de NaN pasaba en Debug y fallaba en Release: con `/fp:fast` la comprobación `v - v == 0` se optimiza → detección de NaN por bits.

## CI (GitHub Actions)
`.github/workflows/ci.yml`, en cada push a `main`, en cada pull request y a mano. Ejecuta `ae_tests --no-perf` (sin benchmark: las máquinas de CI no dan tiempos fiables).

| Trabajo | Configuración |
|---|---|
| Windows | MSVC Release + `void_runner --smoke` (sube las capturas como artefacto) |
| Windows DLL | `-DBUILD_SHARED_LIBS=ON`: tests + humo del juego; segunda build sin tests que comprueba que el API público (`AE_API`) basta para enlazar ejemplos y juego |
| Windows ASan | MSVC Debug con AddressSanitizer |
| Linux | GCC Release, Clang Release y GCC Debug con ASan + UBSan (plataforma nula) |

## Pendiente
Tests de imagen "golden" con tolerancia, fuzzing con libFuzzer, cobertura. Ver [[Roadmap - Mejoras#Calidad y herramientas]].
