---
tags: [api, chuleta]
---
# API rápida

Volver a [[00 Inicio]] · Referencia completa comentada: `include/ae/ae.h`

## Mínimo viable (C)
```c
#include <ae/ae.h>
int main(void) {
    ae_config cfg = ae_default_config();
    ae_context* ctx = ae_create(&cfg);
    ae_mesh* cube = ae_mesh_cube(1.5f);
    ae_material mat = ae_default_material();
    ae_camera cam = ae_default_camera();
    while (ae_running(ctx)) {
        ae_begin_frame(ctx);
        ae_set_camera(ctx, &cam);
        ae_draw_mesh(ctx, cube, ae_mat4_rotate_y((float)ae_time(ctx)), &mat);
        ae_print(ctx, 1, 1, ae_rgb(1,1,1), "Hola ASCII");   /* texto encima del 3D, en cualquier orden */
        ae_end_frame(ctx);
    }
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}
```
En C++ es idéntico; además `ae_math.h` añade `+ - *` para `ae_vec3`, `ae_mat4`, `ae_quat`.

## Por grupo
| Grupo | Funciones |
|---|---|
| Ciclo | `ae_create` `ae_destroy` `ae_running` `ae_quit` `ae_begin_frame` `ae_end_frame` `ae_time` `ae_delta_time` `ae_get_stats` `ae_last_error` |
| Ajustes | `ae_set_font` `ae_set_grid` `ae_set_subsamples` `ae_set_glyph_mode` `ae_set_charset` `ae_set_edges` `ae_set_shape_contrast` `ae_set_color_mode` `ae_set_background_strength` `ae_set_tone` `ae_set_smooth_glyphs` `ae_set_target_fps` `ae_set_temporal_stability` `ae_get_config` |
| Ventana | `ae_window_size` `ae_set_title` `ae_set_fullscreen` `ae_is_fullscreen` `ae_resize_headless` |
| Escena | `ae_set_camera` `ae_set_view_projection` `ae_world_to_cell` `ae_add_light` `ae_clear_lights` `ae_set_ambient` `ae_set_fog` `ae_set_clear_color` |
| Mallas | `ae_mesh_create` `cube` `box` `plane` `sphere` `cylinder` `cone` `torus` `load_obj` `parse_obj` `bounds` `recompute_normals` `set_color` `destroy` |
| Texturas | `ae_texture_create` `checker` `load_bmp` `set_bilinear` `sample` `destroy` |
| Dibujo 3D | `ae_draw_mesh` `ae_draw_triangle` `ae_draw_line3d` `ae_draw_glyph3d` `ae_draw_text3d` |
| HUD | `ae_cols` `ae_rows` `ae_get_cell` `ae_put_char` `ae_print` `ae_printf` `ae_print_centered` `ae_fill_rect` `ae_draw_box` `ae_print_big` `ae_big_text_width` `ae_draw_stats` |
| Captura | `ae_frame_to_text` `ae_save_frame_text` (txt o ANSI color) `ae_save_screenshot_bmp` |
| Input | ver [[Input]] |
| Audio | ver [[Audio]] |

## Recetas
- **Agua/lava/hierba con carácter propio**: `mat.glyph = '~'`.
- **Etiqueta sobre un enemigo**: `ae_draw_text3d(ctx, pos, "ORCO", color)`.
- **Fósforo verde retro**: `ae_set_color_mode(ctx, AE_COLOR_MONO, ae_rgb(0.3f,1,0.4f))`.
- **Solo bloques clásicos**: `ae_set_charset(ctx, " .:-=+*#%@"); ae_set_glyph_mode(ctx, AE_GLYPH_DENSITY)`.
- **Letras grandes que escalan con la ventana**: `ae_set_grid(ctx, AE_GRID_FIXED_COLS, 100, 0)`.
- **Cámara FPS**: `ae_set_mouse_locked(ctx,1)` + `ae_mouse_delta`.
- **Menos parpadeo de letras** (escenas lentas): `ae_set_temporal_stability(ctx, 1.5f)`; `0` para la elección "pura" de cada frame.
