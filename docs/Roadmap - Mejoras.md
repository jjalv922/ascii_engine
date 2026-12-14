---
tags: [roadmap, analisis]
---
# Roadmap: análisis ambicioso de mejoras

Volver a [[00 Inicio]]

Leyenda: **Impacto** (★ a ★★★★★) · **Esfuerzo** (S < 1 semana, M 1–3 semanas, L 1–2 meses, XL > 2 meses).

## Top 10 recomendado (por orden)
| # | Mejora | Por qué | Impacto | Esfuerzo |
|---|---|---|---|---|
| 1 | ✅ **Estabilidad temporal de glifos** (histéresis) — **hecho** (2026‑12‑14): −50 % de parpadeo, ver [[Seleccion de glifos#Estabilidad temporal (histéresis)]] | un objeto en movimiento lento hacía "parpadear" letras vecinas | ★★★★★ | S |
| 2 | **Render multihilo** (raster por tiles + resolve/composición por bandas) | 3–6× más rendimiento → más sub‑muestras, más celdas, 4K | ★★★★★ | M |
| 3 | **Color óptimo por celda (fg + bg + glifo)** | elegir el par de colores y el glifo que minimizan el error → ASCII a color con fidelidad casi fotográfica | ★★★★★ | M |
| 4 | **Vector de forma ampliado** (3×4 o 4×6 + muestras externas de contexto) | elige mejor entre `( [ { <`, reconoce esquinas; el diseño actual 2×3 ya está parametrizado | ★★★★ | S |
| 5 | **Sombras** (shadow maps) + **SSAO** en sub‑muestras | profundidad y volumen: las sombras en ASCII se leen genial | ★★★★ | M |
| 6 | **Backend de terminal real** (VT/ConPTY, SSH) | el mismo juego en la consola o en un servidor remoto | ★★★★ | S |
| 7 | **glTF 2.0 + animación esquelética** | personajes animados, assets de Blender | ★★★★ | L |
| 8 | **Escena/ECS + culling por BVH** | escenas grandes sin dibujar lo invisible | ★★★ | M |
| 9 | **Unicode opcional** (bloques ▀▄█, braille ⠿ = 2×4 sub‑píxeles, líneas ─│┌) | resolución efectiva ×8 con braille; "ASCII" puro sigue por defecto | ★★★★ | M |
| 10 | **CI + tests golden de imagen** | evita regresiones visuales al tocar el selector | ★★★ | S |

## Selección de glifos
- ✅ **Histéresis temporal** (hecho). Siguiente paso: histéresis **espacio‑temporal** (reproyectar la historia con el movimiento de cámara/objeto, como TAA) para que la estabilidad no dependa de que el objeto quede en la misma celda; y suavizado temporal del color.
- **Matching consciente del color**: resolver por celda el problema `min ‖img − (bg + (fg−bg)·glifo)‖²` (cerrado por mínimos cuadrados por glifo) → cada celda elige glifo **y** dos colores.
- **Métrica perceptual**: SSIM / distancia ponderada por frecuencia en vez de euclídea pura; aprender pesos con un conjunto de imágenes (regresión offline sobre la fuente concreta).
- **Más orientaciones de arista**: usar `( ) < > v ^ ' , .` como medio‑bordes y esquinas; detección de esquinas por los dos autovalores de la PCA.
- **Glifos por material**: paletas (`madera = "=-_"`, `metal = "#H"`), texturas ASCII (patrones de caracteres en UV).
- **Ditherado ASCII** ordenado/difusión de error en la rampa de densidad para degradados suaves.
- **k‑d tree / SIMD** para búsquedas sin LUT cuando el vector crezca.
- **Fuentes múltiples y negrita por celda**: la negrita como "canal de brillo" extra.

## Render
- **Multihilo**: binning de triángulos en tiles 64×64, un hilo por tile (sin locks en z‑buffer). Resolve y composición son paralelos triviales por filas.
- **SIMD** (SSE4/AVX2/NEON): 4–8 sub‑muestras por iteración en las funciones de arista y en la composición.
- **Backend GPU opcional** (OpenGL/Vulkan compute; ya tienes el SDK de Vulkan): raster + matching de glifos en shader; el CPU queda como referencia de tests.
- **Iluminación**: PBR (metal/rugosidad), normal maps, luces focales, sombras con PCF, AO.
- **Transparencia** real (orden de dibujo + mezcla) además del alpha test.
- **Post‑proceso en espacio de celdas**: bloom ASCII (celdas brillantes "contaminan" vecinas con `.`), estela de movimiento, aberración cromática por canal, filtro CRT/scanlines y curvatura en la composición.
- **LOD automático** según el tamaño de celda: a 160 columnas un modelo de 50k triángulos es desperdicio.
- **Skybox procedural** y fondos con glifos animados (lluvia tipo "matrix", estrellas con paralaje).

## Plataforma e input
- **Linux** (X11/Wayland + ALSA/PipeWire) y **macOS** (Cocoa + CoreAudio), o **SDL3 opcional** como plataforma.
- **WebAssembly** + canvas: el motor en el navegador (el núcleo es C puro, ideal para Emscripten).
- **Terminal** (VT100 24 bits, ConPTY, ncurses): reutiliza resolve; el estiramiento lo hace la propia terminal.
- **WASAPI** (latencia ~10 ms), dispositivos de audio seleccionables.
- **Rebind de controles**, acciones abstractas ("saltar" → tecla/botón), DirectInput/HID para mandos no‑Xbox, giroscopio.
- **Grabación/reproducción determinista** de input (ya hay `ae_inject_*`): replays, demos, tests de juego.

## Audio
- DSP por bus: reverb (Freeverb), delay, filtros resonantes por voz, compresor, sidechain.
- **HRTF** y efecto Doppler para el audio 3D.
- Streaming OGG/MP3 (stb_vorbis / minimp3) para música larga.
- Tracker extendido: instrumentos con ADSR por pista, efectos (arpegio, slide, vibrato), patrones/orden, importar **MOD/XM**.

## Motor y herramientas
- **Escena / ECS** con jerarquía de transformaciones, prefabs, serialización (JSON).
- **Física**: colisiones AABB/OBB/esfera/malla, raycast (picking con el ratón sobre celdas), rigid bodies simples.
- **UI inmediata en ASCII**: botones, sliders, listas, ventanas arrastrables, foco de teclado/mando.
- **Consola de depuración in‑game** (`~`) con comandos y variables (cvars) para todos los `ae_set_*`.
- **Profiler visual** en ASCII (barras por etapa, gráfico de frame time).
- **Hot‑reload** de OBJ/BMP/WAV/canciones al cambiar en disco.
- **Grabación de vídeo ASCII**: secuencia `.txt`, asciinema (`.cast`), GIF/MP4 vía la composición.
- **Editor de escenas** hecho con el propio motor.
- **Scripting** (Lua o Wren) para lógica de juego recargable.
- **Red**: multijugador; además **streaming de celdas** (160×45 × 4 B ≈ 28 KB/frame sin comprimir, < 3 KB con delta+RLE) → juego remoto por muy poco ancho de banda.

## Calidad y herramientas
- CI (GitHub Actions): matriz MSVC/Clang/GCC, Windows/Linux, ASan + UBSan, `--smoke` del juego.
- Tests "golden": comparar `ae_frame_to_text` y BMP contra referencias con tolerancia.
- Fuzzing con libFuzzer de OBJ, WAV, BMP y tracker (hoy hay un fuzz ligero propio).
- Cobertura (`/fsanitize=fuzzer`, `llvm-cov`) y benchmarks de regresión con umbrales.
- Documentación de API generada (Doxygen) enlazada desde esta bóveda.

## Limitaciones actuales (honestas)
- Ventana/audio/mandos solo en Windows; el resto de plataformas solo headless.
- Render en un hilo; sin sombras ni transparencia con mezcla.
- Glifos de arista: 4 orientaciones (+ `_`); el resto cae al selector de forma.
- Los sprites 3D tienen resolución de celda (no de sub‑muestra).
- Lo que se dibuja en 3D después del primer `ae_print` del frame no aparece.
- Latencia de audio ~46 ms (waveOut).
