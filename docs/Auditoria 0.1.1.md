---
tags: [calidad, auditoria, versiones]
---
# Auditoría 0.1.1

Volver a [[00 Inicio]] · Tests: `tests/test_audit.c` (sección `[auditoria 0.1.1]`) · Ver también [[Tests de calidad]], [[Versiones]]

Revisión completa del código de la 0.1.0, fichero a fichero. Método: **primero un test que reproduce el fallo** (y falla con el código viejo), luego la corrección. Con el código de la 0.1.0 el ejecutable de tests se estrellaba: AddressSanitizer marcó una lectura fuera de memoria en `ae__match_shape`, provocada por un NaN.

## Hallazgos y correcciones
| # | Gravedad | Fallo | Corrección | Test |
|---|---|---|---|---|
| A‑01 | Alta (diseño) | El texto (HUD) escribía en las celdas ya resueltas: el 3D dibujado después de un `ae_print` del mismo frame **no aparecía** | Capa de texto propia (`overlay` + `overlay_flags`); los `ae_draw_*` marcan `resolved = 0`; `ae__finalize_cells` resuelve y pone el texto encima. El orden 3D/texto ya es libre | `test_3d_after_text` |
| A‑02 | Alta (memoria) | Un **NaN** (vértice, material, luz, matriz, UV) llegaba a `ae_clampf`, que lo deja pasar → índice de la LUT fuera de rango (lectura OOB) y conversiones float→int indefinidas | `ae__sat` y `ae__finite` **por bits** (con `/fp:fast` las comparaciones con NaN no son fiables); se descartan triángulos, líneas y sprites no finitos; UV NaN → 0; el OBJ convierte `nan`/`inf` en 0 | `test_nan_inputs` |
| A‑03 | Media | La orientación (culling) de un polígono recortado usaba solo sus 3 primeros vértices, que pueden coincidir si un vértice cae justo en un plano → área 0 y triángulo perdido | Área de toda la figura (fórmula del lazo) | `test_clipped_orientation` |
| A‑04 | Media | `ae_mat4_look_at` con `up` paralelo a la vista (cámara mirando en vertical) o `up = 0` daba una matriz NaN → pantalla vacía | Eje `up` alternativo; `eye == target` mira a −Z | `test_look_at_vertical` |
| A‑05 | Media | Cámara con `near ≤ 0`, `far ≤ near` o `fov` 0/NaN → proyección degenerada | Se corrigen a valores usables en `update_projection` | `test_degenerate_camera` |
| A‑06 | Alta (memoria) | `ae_mesh_recompute_normals` no validaba índices → **escritura fuera de memoria** con mallas de usuario | Triángulos con índices fuera de rango se ignoran (como al dibujar) | `test_recompute_normals_bad_indices` |
| A‑07 | Alta (memoria) | Cargador BMP sin límites: ancho enorme desbordaba `w*bpp`, alto `INT_MIN` desbordaba al negarlo | Dimensiones leídas sin signo, máximo 32768×32768 | `test_bmp_huge_dimensions` |
| A‑08 | Baja | El primer frame tenía como `dt` todo el tiempo de carga (hasta 0.25 s): salto en la física | El primer frame usa 1/60 s | `test_first_frame_dt` |
| A‑09 | Baja | Volumen negativo invertía la fase y chocaba con la marca interna "sin rampa" | Volumen negativo o NaN = silencio; pan/pitch NaN saneados | `test_negative_volume` |
| A‑10 | Media | Rejilla 1000×1000 con 16×16 sub‑muestras intentaba reservar ~8 GB; ningún `malloc` del layout se comprobaba | Límite `AE_MAX_RASTER_SAMPLES` (16 M muestras): se reducen las sub‑muestras **efectivas**, no las pedidas. Reservas "todo o nada"; sin memoria se conserva la rejilla anterior | `test_huge_raster_capped` |
| A‑11 | Media (Win32) | `WM_PAINT` durante el arrastre usaba un puntero guardado al framebuffer, que podía quedar colgando tras reubicarlo | Se lee `ctx->fb` en el momento de pintar | manual (arrastre) |
| A‑12 | Baja | `stats.raster_ms` medía todo el tiempo entre frames (lógica del juego incluida) | Acumula solo el tiempo real dentro de `ae_draw_*` | benchmark |
| A‑13 | Baja | Historia temporal: consultar una celda a mitad de frame y seguir dibujando re‑resolvía contra la historia ya sobrescrita | Doble buffer `prev_glyph`/`next_glyph`, intercambio en `ae_begin_frame` | `test_3d_after_text` |

### Juego y ejemplos
| Fallo | Corrección |
|---|---|
| Void Runner: la vibración del mando no se apagaba tras perder o pausar (el temporizador solo corría jugando) | Temporizador en todos los estados; se apaga al pausar, al ir al menú y en game over |
| Void Runner: el motor seguía sonando en pausa | Motor en silencio y música al 35 % durante la pausa |
| `model_viewer`: `']'` (0x5D) y `'['` (0x5B) como código de tecla son las teclas Menú y Windows izquierda | Solo `VK_OEM_6` (0xDD) / `VK_OEM_4` (0xDB) |
| `model_viewer`: el zoom con la rueda podía dar distancia negativa | Factor `0.9^rueda` y distancia acotada |
| Aviso `-Wmissing-field-initializers` de G++ en `ae_light sun{}` | `ae_light sun = ae_light();` |

## Coste
A/B en la misma máquina contra la 0.1.0 (1280×720, 4×8, 3 rondas): 15.25/16.12/11.15 ms frente a 15.96/16.09/11.47 ms → diferencia dentro del ruido.

## Sin corregir (aceptado)
- `timeBeginPeriod(1)` no se libera con `timeEndPeriod` (Windows lo libera al cerrar el proceso).
- La espera del limitador de FPS termina con `Sleep(0)` activo (consume algo de CPU a cambio de precisión).
- Si el fichero de fuente y el nombre de familia no coinciden, GDI usa otra familia sin avisar.
