---
tags: [glifos, nucleo]
---
# Selección de glifos (la "exactitud" del ASCII)

Volver a [[00 Inicio]] · Anterior: [[Pipeline de render]]

Objetivo: que el carácter mostrado sea **el que mejor reproduce lo que hay en esa celda**, en forma, no solo en brillo, y medido sobre **la fuente real** al tamaño real.

## 1. Medición de la fuente (`ae_glyph.c`, al crear el contexto o cambiar fuente)
Para cada carácter ' '..'~' rasterizado con GDI (antialias en gris):
- **Vector de forma 2×3**: tinta media en 6 regiones (2 columnas × 3 filas).
- **Densidad**: tinta media total.
- **Ángulo de tinta**: PCA ponderada de los píxeles con tinta. Con Consolas: `|`=90°, `-`=0°, `/`=66°, `\`=−66° (medido en test).
- Normalización: cada componente se divide por su máximo **dentro del charset activo** → el charset más denso siempre cubre el rango 0..1.

## 2. Resolver cada celda (`ae_resolve.c`)
Orden de prioridad:
1. **Aristas** (si `edges=1`): ver abajo. Si la celda contiene una línea clara → `- / | \ _`.
2. **Glifo de material**: si más de la mitad de las muestras pertenecen a un material con `glyph` (p.ej. agua `~`).
3. **Forma** (`AE_GLYPH_SHAPE`, por defecto): luminancia media por región → realce de contraste → glifo con menor distancia euclídea.
4. **Densidad** (`AE_GLYPH_DENSITY`): luminancia media → rampa medida.

### Realce de contraste (`shape_contrast`, defecto 1.6)
`f_i ← max · (f_i / max)^e`. Conserva el máximo y el orden, oscurece el resto → bordes más nítidos (un borde suave elige `[` en vez de `l`). Idea de Alex Harri ("ASCII characters are not pixels").

### Caché (LUT)
Cada componente se cuantiza a 8 niveles → 8⁶ = 262 144 entradas (256 KiB). La primera vez se calcula el matching **en el centro del cubo** (determinista; el test compara 2000 vectores contra la búsqueda exacta).

### Estabilidad temporal (histéresis)
Parámetro `temporal_stability` (0..2, defecto 0.6; `ae_set_temporal_stability`).
Sin memoria, un objeto que se mueve despacio hace **parpadear** letras: una celda está casi empatada entre `@` y `Q` y cambia de una a otra cada frame. El motor guarda el glifo resuelto de cada celda (`prev_glyph`, con un bit que marca si salió de la ruta de aristas) y **conserva el anterior si es casi igual de bueno**:
- **Forma**: se queda el anterior si `dist(anterior) ≤ dist(mejor)·(1+s) + 0.02·s`.
- **Densidad**: si su densidad dista de la luminancia como mucho `0.06·s` más que la del mejor.
- **Aristas**: una celda que ya era arista necesita una muestra menos para seguir siéndolo, admite una nube algo menos alargada y conserva su orientación (`/` frente a `|`) si encaja con ≤ `0.5·s` rad de diferencia; el umbral `-`/`_` también tiene banda muerta.
- La historia **se borra** al cambiar fuente, charset, modo de glifo o tamaño de rejilla (las celdas ya no corresponden). Con `s = 0` el resultado es exactamente el de antes.
- Medido (test `test_temporal_stability`, escena girando 0,23°/frame, 60 frames): **117 → 58 cambios de glifo (−50 %)**, y solo un 4,7 % de celdas difiere de la elección "ideal" sin historia (que por construcción son letras casi equivalentes). Coste: despreciable (5.70 vs 5.66 ms por frame en el benchmark A/B).

| `s` | cambios | celdas ≠ ideal |
|---|---|---|
| 0 | 117 | 0 |
| 0.15 | 80 | 9/297 |
| 0.35 | 71 | 11/297 |
| **0.6** | **58** | **14/297** |
| 1.0 | 53 | 15/296 |
| 2.0 | 31 | 27/297 |

`ae_get_stats()->glyph_changes` y `glyph_kept` dan el parpadeo y las celdas conservadas en cada frame.

## 3. Aristas con orientación exacta
- **Siluetas**: laplaciano de `1/z` en X e Y. Como `1/z` es afín en pantalla para cualquier plano, un suelo rasante da 0 (sin falsas aristas — regresión testeada en `test_no_false_edges_on_planes`). Solo la muestra **más cercana** se marca → líneas de 1 muestra.
- **Pliegues**: normal muy distinta (umbral `1 − 5·edge_threshold`) con el vecino derecho/inferior de la misma superficie.
- Por celda: si hay ≥ `min(sx,sy)` muestras de arista, **PCA de sus posiciones en píxeles reales de ventana**. Si la nube es alargada (λ₂ ≤ 0.2·λ₁), su ángulo se compara con el **ángulo medido de cada glifo de línea, transformado por la escala actual de la celda** (las letras se estiran con la ventana, así que `/` cambia de pendiente y se tiene en cuenta). Si ninguno encaja a < 26° se usa la forma.
- `-` en el tercio inferior de la celda → `_`.

## 4. Color (`color_mode`)
| Modo | fg | Uso |
|---|---|---|
| `AE_COLOR_HUE` | color medio ponderado por luminancia, normalizado a canal máx. = 1 | el brillo lo da el glifo (más fiel) |
| `AE_COLOR_FULL` | color medio real | más contraste, look "oscuro" |
| `AE_COLOR_MONO` | `mono_color` | fósforo verde/ámbar |
`background_strength` tiñe el fondo de cada celda con su color medio (look "bloques").

## 5. Parámetros que afectan a la elección
`font_face/size/weight`, `charset`, `subsamples_x/y` (más muestras = forma más precisa, más coste), `shape_contrast`, `edges`/`edge_threshold`, `gamma/brightness/contrast`, `temporal_stability`.

## Ejemplo real (test `snapshot_escena.txt`)
```
     ||---------\_        ;a--@@--g,       ;jQ&%TTTT%by_
     |\\@@@@@@@@@@\     ./UQQ@@@@@@@\_   /yQ&l^---_ '!TQ\
     |:\\@@@@@____-\    /SIQQQQ@@@@@Q\   |SQG/      \ !IQ\
     |::|----^:::::/    |!IIIOD&&&&&&|-  |!QQ|       \:SQ&|
      \:|::::::::::|    \-!!!IXIIIIII/   \!IQ\\      /}Q@G|
```
Cubo (caras con distinta luz: `@`, `:`), esfera (degradado `Q@` → `I!`), toro (agujero respetado).

Mejoras posibles: [[Roadmap - Mejoras#Selección de glifos]].
