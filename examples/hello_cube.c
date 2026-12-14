/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * hello_cube.c - El ejemplo minimo en C: un cubo y un toro girando.
 * Teclas: 1/2 modo de glifo, E aristas, C color, +/- tamano de fuente, F11 pantalla completa, ESC salir.
 */
#include <ae/ae.h>

int main(void)
{
    ae_config cfg = ae_default_config();
    ae_context* ctx;
    ae_mesh *cube, *torus;
    ae_material mat_cube, mat_torus;
    ae_camera cam = ae_default_camera();

    cfg.title = "hello_cube - ASCII Engine";
    ctx = ae_create(&cfg);
    if (!ctx) return 1;

    cube = ae_mesh_cube(1.6f);
    torus = ae_mesh_torus(1.2f, 0.35f, 32, 16);
    mat_cube = ae_default_material();
    mat_cube.color = ae_hex(0xFFB347);
    mat_torus = ae_default_material();
    mat_torus.color = ae_hex(0x5AC8FA);

    while (ae_running(ctx)) {
        float t;
        ae_begin_frame(ctx);
        t = (float)ae_time(ctx);
        if (ae_key_pressed(ctx, AE_KEY_ESCAPE)) ae_quit(ctx);
        if (ae_key_pressed(ctx, '1')) ae_set_glyph_mode(ctx, AE_GLYPH_SHAPE);
        if (ae_key_pressed(ctx, '2')) ae_set_glyph_mode(ctx, AE_GLYPH_DENSITY);
        if (ae_key_pressed(ctx, 'E')) ae_set_edges(ctx, !ae_get_config(ctx)->edges, 0);
        if (ae_key_pressed(ctx, 'C'))
            ae_set_color_mode(ctx, (ae_color_mode)((ae_get_config(ctx)->color_mode + 1) % 3), ae_rgb(0.3f, 1, 0.4f));
        if (ae_key_pressed(ctx, AE_KEY_PLUS) || ae_key_pressed(ctx, AE_KEY_NUMPAD_ADD))
            ae_set_font(ctx, NULL, ae_get_config(ctx)->font_size + 2, 0);
        if (ae_key_pressed(ctx, AE_KEY_MINUS) || ae_key_pressed(ctx, AE_KEY_NUMPAD_SUBTRACT))
            ae_set_font(ctx, NULL, ae_get_config(ctx)->font_size - 2, 0);
        if (ae_key_pressed(ctx, AE_KEY_F11)) ae_set_fullscreen(ctx, !ae_is_fullscreen(ctx));

        cam.position = ae_v3(0, 1.8f, 5.5f);
        ae_set_camera(ctx, &cam);
        ae_draw_mesh(ctx, cube, ae_mat4_mul(ae_mat4_translate(ae_v3(-1.6f, 0, 0)),
                                            ae_mat4_mul(ae_mat4_rotate_y(t), ae_mat4_rotate_x(t * 0.7f))), &mat_cube);
        ae_draw_mesh(ctx, torus, ae_mat4_mul(ae_mat4_translate(ae_v3(1.6f, 0, 0)),
                                             ae_mat4_mul(ae_mat4_rotate_x(t * 1.3f), ae_mat4_rotate_z(t * 0.5f))), &mat_torus);

        ae_print(ctx, 1, 0, ae_rgb(1, 1, 1), "hello_cube  [1/2] glifos  [E] aristas  [C] color  [+/-] fuente  [ESC] salir");
        ae_draw_stats(ctx, 1, ae_rows(ctx) - 3);
        ae_end_frame(ctx);
    }
    ae_mesh_destroy(cube);
    ae_mesh_destroy(torus);
    ae_destroy(ctx);
    return 0;
}
