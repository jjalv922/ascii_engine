---
tags: [render]
---
# Pipeline de render

Volver a [[00 Inicio]] · Siguiente: [[Seleccion de glifos]]

```mermaid
flowchart LR
    V[Vértices] -->|MVP| C[Clip space]
    C -->|recorte 6 planos| P[Polígono]
    P -->|÷w| S[Pantalla de sub-muestras]
    S -->|edge functions + persp. correcta| F[Fragmento]
    F -->|Blinn-Phong + niebla + textura| G[(G-buffer<br/>color · z · normal · glifo)]
    G -->|por celda| R[Resolve]
    R --> CELL[(Celdas: char · fg · bg)]
    HUD[(Capa de texto)] -->|encima| CELL
    CELL -->|atlas de fuente estirado| FB[Píxeles de ventana]
```

## 1. Geometría (`ae_raster.c`)
- Cada vértice se transforma una vez por draw (`transform_vertices`): clip, posición mundo, normal (inversa‑transpuesta), uv, color.
- **Rechazo trivial** si los 3 vértices están fuera del mismo plano; si no, **Sutherland‑Hodgman** contra los 6 planos (w±x, w±y, w±z). Soporta triángulos que cruzan la cámara o con coordenadas de 1e6 (testeado).
- Culling: tras proyectar, área < 0 = frontal. `double_sided` dibuja ambas y voltea la normal de las traseras.

## 2. Rasterización
- Bounding box + **funciones de arista incrementales** evaluadas en el centro de cada sub‑muestra.
- Profundidad lineal en pantalla (NDC z); atributos con **corrección de perspectiva** (interpolar `a/w` y `1/w`).
- Alpha test: alpha < 0.5 descarta (texturas recortadas).

## 3. Sombreado por sub‑muestra
`base = material.color × color_vértice × textura(uv)` → `ambiente·base + Σ luces (difusa + especular Blinn‑Phong) + emisivo` → niebla lineal por distancia. Luces: hasta 8, direccionales o puntuales con alcance (atenuación cuadrática suave).

## 4. G‑buffer de sub‑muestras
Por cada sub‑muestra: `rgb` (float), `depth` (0..1), `nrm` (normal mundo), `hint` (glifo forzado del material). Tamaño `cols·sx × rows·sy`.

## 5. Resolve → ver [[Seleccion de glifos]]

## 5b. Capa de texto
El HUD (`ae_print`, cajas, texto gigante) no toca las celdas del 3D: escribe en una capa propia que se vacía en `ae_begin_frame` y se aplica encima tras el resolve (`ae__finalize_cells`). Dibujar 3D después del texto, o consultar `ae_get_cell` a mitad de frame y seguir dibujando, funciona: cada `ae_draw_*` marca el G‑buffer como cambiado y la siguiente lectura vuelve a resolver (desde 0.1.1).

## 6. Extras 3D
- `ae_draw_line3d`: recorte Liang‑Barsky homogéneo + DDA con test de profundidad. Las líneas dejan normal 0 → el detector de aristas las convierte en `| / - \` orientados.
- `ae_draw_glyph3d` / `ae_draw_text3d`: carácter literal anclado a un punto 3D, con test de profundidad **por celda** (contra la mínima z de la celda). Partículas, estrellas, etiquetas.
- `ae_world_to_cell`: proyecta un punto a coordenadas de celda (UI anclada a objetos).

## Convenciones
Mano derecha · cámara mira −Z · column‑major · NDC z∈[−1,1] · UV (0,0) abajo‑izquierda.

## Coste medido
Ver tabla en [[Tests de calidad#Rendimiento]]. El raster domina (~50 %), luego resolve y composición (~25 % cada uno).
