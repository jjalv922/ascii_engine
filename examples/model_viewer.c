/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * model_viewer.c - Visor de modelos OBJ con camara orbital.
 * Uso: model_viewer [ruta.obj]   (sin argumento: escena de primitivas)
 * Raton: arrastrar = orbitar, rueda = zoom. Teclas: W alambre de lineas, E aristas,
 * PgUp/PgDn densidad (columnas), [ ] sub-muestras, B fondo coloreado, S guardar captura .txt
 */
#include <ae/ae.h>
#include <stdio.h>

int main(int argc, char** argv)
{
    ae_config cfg = ae_default_config();
    ae_context* ctx;
    ae_mesh* model = NULL;
    ae_mesh* floor_mesh;
    ae_texture* checker;
    ae_material mat = ae_default_material(), floor_mat = ae_default_material();
    ae_camera cam = ae_default_camera();
    ae_vec3 bmin, bmax, center;
    float radius, yaw = 0.6f, pitch = 0.35f, dist;
    int cols = 160, sx = 4, sy = 8, bg = 0, wire = 0;
    char status[128] = "";

    cfg.title = "model_viewer - ASCII Engine";
    cfg.grid_mode = AE_GRID_FIXED_COLS;
    cfg.cols = cols;
    ctx = ae_create(&cfg);
    if (!ctx) { printf("error: %s\n", ae_last_error()); return 1; }

    if (argc > 1) model = ae_mesh_load_obj(argv[1]);
    if (!model) model = ae_mesh_torus(1.0f, 0.4f, 48, 24);
    ae_mesh_bounds(model, &bmin, &bmax);
    center = ae_v3_scale(ae_v3_add(bmin, bmax), 0.5f);
    radius = ae_v3_length(ae_v3_sub(bmax, bmin)) * 0.5f;
    if (radius < 0.01f) radius = 1.0f;
    dist = radius * 3.0f;

    checker = ae_texture_checker(64, 64, 8, ae_rgb(0.9f, 0.9f, 0.9f), ae_rgb(0.25f, 0.25f, 0.3f));
    floor_mesh = ae_mesh_plane(radius * 8, radius * 8, 1);
    floor_mat.texture = checker;
    floor_mat.specular = 0.0f;
    mat.color = ae_hex(0xE8D5B7);
    mat.double_sided = 1;
    ae_set_fog(ctx, ae_rgb(0, 0, 0), radius * 4, radius * 12);

    while (ae_running(ctx)) {
        float dx, dy;
        ae_vec3 dir;
        ae_begin_frame(ctx);
        if (ae_key_pressed(ctx, AE_KEY_ESCAPE)) ae_quit(ctx);
        ae_mouse_delta(ctx, &dx, &dy);
        if (ae_mouse_down(ctx, AE_MOUSE_LEFT)) { yaw += dx * 0.01f; pitch += dy * 0.01f; }
        pitch = ae_clampf(pitch, -1.4f, 1.4f);
        dist *= powf(0.9f, ae_mouse_wheel(ctx));          /* nunca negativo, por rapido que gire la rueda */
        dist = ae_clampf(dist, radius * 0.3f, radius * 30.0f);
        if (ae_key_pressed(ctx, 'E')) ae_set_edges(ctx, !ae_get_config(ctx)->edges, 0);
        if (ae_key_pressed(ctx, 'W')) wire = !wire;
        if (ae_key_pressed(ctx, 'B')) { bg = !bg; ae_set_background_strength(ctx, bg ? 0.35f : 0.0f); }
        if (ae_key_pressed(ctx, AE_KEY_PAGE_UP)) { cols += 20; ae_set_grid(ctx, AE_GRID_FIXED_COLS, cols, 0); }
        if (ae_key_pressed(ctx, AE_KEY_PAGE_DOWN) && cols > 40) { cols -= 20; ae_set_grid(ctx, AE_GRID_FIXED_COLS, cols, 0); }
        /* ] y [ son VK_OEM_6 (0xDD) y VK_OEM_4 (0xDB). Sus caracteres ASCII ']' (0x5D) y '[' (0x5B)
         * coinciden con las teclas Menu y Windows izquierda: no deben usarse como codigo de tecla. */
        if (ae_key_pressed(ctx, 0xDD)) { if (sx < 8) { sx++; sy += 2; } ae_set_subsamples(ctx, sx, sy); }
        if (ae_key_pressed(ctx, 0xDB)) { if (sx > 1) { sx--; sy -= 2; } ae_set_subsamples(ctx, sx, sy); }
        if (ae_key_pressed(ctx, 'S')) {
            ae_save_frame_text(ctx, "captura.txt", 0);
            ae_save_frame_text(ctx, "captura_ansi.txt", 1);
            snprintf(status, sizeof(status), "guardado captura.txt / captura_ansi.txt");
        }

        dir = ae_v3(cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw));
        cam.position = ae_v3_add(center, ae_v3_scale(dir, dist));
        cam.target = center;
        cam.near_plane = radius * 0.05f;
        cam.far_plane = radius * 40.0f;
        ae_set_camera(ctx, &cam);

        ae_draw_mesh(ctx, floor_mesh, ae_mat4_translate(ae_v3(center.x, bmin.y, center.z)), &floor_mat);
        if (wire) {
            const ae_vertex* v = ae_mesh_vertices(model);
            const uint32_t* id = ae_mesh_indices(model);
            int i, n = ae_mesh_index_count(model);
            for (i = 0; i + 2 < n; i += 3) {
                ae_draw_line3d(ctx, v[id[i]].position, v[id[i + 1]].position, ae_rgb(0.4f, 1, 0.6f));
                ae_draw_line3d(ctx, v[id[i + 1]].position, v[id[i + 2]].position, ae_rgb(0.4f, 1, 0.6f));
                ae_draw_line3d(ctx, v[id[i + 2]].position, v[id[i]].position, ae_rgb(0.4f, 1, 0.6f));
            }
        } else {
            ae_draw_mesh(ctx, model, ae_mat4_identity(), &mat);
        }
        ae_draw_text3d(ctx, ae_v3(center.x, bmax.y + radius * 0.2f, center.z), argc > 1 ? argv[1] : "toro", ae_rgb(1, 1, 0.5f));

        ae_printf(ctx, 1, 0, ae_rgb(1, 1, 1), "%d vertices  %d triangulos  | arrastrar: orbitar  rueda: zoom  W E B S  PgUp/PgDn  [ ]",
                  ae_mesh_vertex_count(model), ae_mesh_index_count(model) / 3);
        ae_print(ctx, 1, 1, ae_rgb(0.6f, 1, 0.6f), status);
        ae_draw_stats(ctx, 1, ae_rows(ctx) - 3);
        ae_end_frame(ctx);
    }
    ae_mesh_destroy(model);
    ae_mesh_destroy(floor_mesh);
    ae_texture_destroy(checker);
    ae_destroy(ctx);
    return 0;
}
