---
tags: [arquitectura]
---
# Arquitectura

Volver a [[00 Inicio]] · Resumen compacto en [[Resumen tecnico]]

## Capas
```mermaid
flowchart TB
    APP[Juego / aplicación<br/>C o C++] --> API[ae.h API público]
    API --> CORE[ae_core<br/>contexto, bucle, ajustes]
    CORE --> RAST[ae_raster<br/>triángulos → sub-muestras]
    CORE --> RES[ae_resolve<br/>sub-muestras → celdas]
    RES --> GLY[ae_glyph<br/>medición de fuente y matching]
    CORE --> PRES[ae_present<br/>celdas → píxeles de ventana]
    CORE --> UI[ae_ui<br/>HUD, texto gigante, capturas]
    CORE --> IN[ae_input]
    CORE --> AUD[ae_audio<br/>mezclador, synth, tracker]
    RAST --> MESH[ae_mesh / ae_texture]
    CORE & PRES & IN & AUD & GLY -.-> PLAT[ae__plat_*<br/>win32 / null]
```

## Principios de diseño
1. **El carácter es el píxel**: nada se dibuja fuera de la rejilla; incluso el HUD son celdas (en una capa de texto propia que se pone encima del 3D al final del frame). Así el ASCII en pantalla *es* el estado del motor (exportable con `ae_frame_to_text`).
2. **Medir, no suponer**: la rampa de densidad, el vector de forma y el ángulo de `/ \ | -` se miden sobre la fuente realmente rasterizada al tamaño elegido. Cambiar de fuente cambia la elección de letras de forma coherente. Ver [[Seleccion de glifos]].
3. **Super‑muestreo por celda**: cada celda recibe `sx × sy` muestras de raster (por defecto 4×8) → hay información de forma dentro de la celda, no solo brillo.
4. **Sin huecos**: la rejilla siempre se estira a toda la ventana con escala fraccional. Ver [[Ventana y escalado]].
5. **Plataforma mínima**: el núcleo solo necesita ~20 funciones `ae__plat_*` (tiempo, ventana, fuente, audio, mutex, mando). Portar = implementar ese fichero.
6. **API C plano**: structs POD, handles opacos, sin callbacks obligatorios → enlazable desde C++, Rust, Zig, Python (ctypes).
7. **Testeable sin ventana**: modo `headless` + `ae_inject_*` + `ae_audio_render` permiten probar todo en CI.

## Propiedad de memoria
| Objeto | Crea | Destruye | Notas |
|---|---|---|---|
| `ae_context` | `ae_create` | `ae_destroy` | libera sonidos que queden |
| `ae_mesh` | `ae_mesh_*` | `ae_mesh_destroy` | independiente del contexto |
| `ae_texture` | `ae_texture_*` | `ae_texture_destroy` | independiente del contexto |
| `ae_sound` | `ae_sound_*(ctx, …)` | `ae_sound_destroy(ctx, s)` | detiene sus voces antes de liberar |

## Hilos
Todo en el hilo del usuario excepto el hilo de audio de plataforma, que llama a `ae__audio_mix` bajo mutex. No hay paralelismo de render (ver [[Roadmap - Mejoras]]).

## Decisiones (ADR resumido)
- **Raster por CPU** en vez de GPU: control exacto de las sub‑muestras y reproducibilidad (tests deterministas). Coste: rendimiento; mitigable con hilos/SIMD.
- **GDI para fuentes** (sin dependencias): permite cualquier fuente instalada o `.ttf` privado. La plataforma nula usa una fuente sintética.
- **waveOut** en vez de WASAPI: más simple y universal; latencia ~46 ms.
- **LUT 8⁶ (256 KiB)** para el matching: el coste por celda baja a una lectura de memoria tras calentar.
