---
tags: [ventana, fuente]
---
# Ventana, fuente, densidad y escalado sin huecos

Volver a [[00 Inicio]]

## Ajustes (en `ae_config` o en caliente)
| Qué | Config | En caliente |
|---|---|---|
| Fuente | `font_face`, `font_file` (.ttf privado), `font_weight` | `ae_set_font(ctx, face, size, weight)` |
| Tamaño de letra | `font_size` (alto de celda en px) | `ae_set_font(ctx, NULL, 20, 0)` |
| Densidad de letras | `grid_mode`, `cols`, `rows` | `ae_set_grid(ctx, modo, cols, rows)` |
| Precisión de forma | `subsamples_x/y` | `ae_set_subsamples` |
| Letras permitidas | `charset` | `ae_set_charset` |
| Escalado suave/nítido | `smooth_glyphs` | `ae_set_smooth_glyphs` |
| Pantalla completa | — | `ae_set_fullscreen` |

## Modos de rejilla (`ae_grid_mode`)
| Modo | Columnas/filas | Al redimensionar |
|---|---|---|
| `AE_GRID_FIT_FONT` | `round(ventana / celda_fuente)` | aparecen/desaparecen columnas; la densidad la marca el tamaño de fuente |
| `AE_GRID_FIXED_COLS` | `cols` fijo, `rows` según aspecto de la fuente | **las letras crecen/encogen** con la ventana manteniendo su proporción |
| `AE_GRID_FIXED` | `cols × rows` fijos | las letras se estiran libremente (pueden deformarse) |

## Por qué nunca quedan huecos
`ae_present.c` construye, para cada píxel de la ventana, un mapa a `(celda, muestra del atlas a0, a1, fracción)`:
```
u = (x + 0.5) · cols / W     celda = floor(u)     local = (u − celda) · cw − 0.5
```
- Todos los píxeles `0..W−1` caen en alguna celda `0..cols−1` → **cubrimos el 100 % del área cliente**.
- Las celdas tienen anchos de `floor` o `ceil(W/cols)` → diferencias de ≤ 1 px (test `test_no_gaps` lo comprueba con 6 tamaños × 3 modos, incluidos 1001×613 y 333×777, y verifica con un centinela que se escribe cada píxel).
- El glifo se muestrea del atlas con **interpolación bilineal** (o nearest si `smooth_glyphs=0`), así una letra de 8×16 se estira a 8.4×16.9 sin bordes.

## Durante el arrastre de redimensionado
Windows bloquea el bucle dentro del modal de redimensionado; `WM_PAINT` re‑estira el **último frame** con `StretchDIBits` al nuevo tamaño, así tampoco hay huecos mientras arrastras. Se lee el framebuffer actual del contexto (`ctx->fb`) en ese momento, nunca un puntero guardado (podía quedar colgando, ver [[Auditoria 0.1.1]]). Al soltar, el siguiente frame recalcula la rejilla.

## Otros detalles
- `SetProcessDPIAware` → píxeles reales en pantallas HiDPI.
- Pantalla completa sin bordes (estilo popup sobre el monitor) y restauración de la posición anterior.
- Una fuente proporcional funciona (celda = glifo más ancho, centrado), pero las monoespaciadas dan mejor resultado.
- Texto gigante (`ae_print_big`): rasteriza la fuente a `size × escala` y convierte cada letra a ASCII con el mismo selector de forma → títulos nítidos a cualquier tamaño.
