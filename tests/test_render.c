/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_render.c - Render 3D extremo a extremo en modo headless. */
#include "test_framework.h"
#include "ae_internal.h"
#include <string.h>

static ae_context* scene_ctx(void)
{
    ae_context* ctx = tf_headless(640, 360, 0);
    if (ctx) {
        ae_camera cam = ae_default_camera();
        cam.position = ae_v3(0, 0, 5);
        cam.target = ae_v3(0, 0, 0);
        ae_set_camera(ctx, &cam);
    }
    return ctx;
}

static int count_non_space(ae_context* ctx)
{
    int x, y, n = 0;
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x) n += ae_get_cell(ctx, x, y).ch != ' ';
    return n;
}

static void begin(ae_context* ctx)
{
    ae_camera cam = ae_default_camera();
    cam.position = ae_v3(0, 0, 5);
    cam.target = ae_v3(0, 0, 0);
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
}

static void test_empty_and_cube(void)
{
    ae_context* ctx = scene_ctx();
    ae_mesh* cube = ae_mesh_cube(1.5f);
    ae_material m = ae_default_material();
    int cx, cy;
    CHECK(ctx && cube);
    if (!ctx || !cube) return;
    begin(ctx);
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) == 0);
    begin(ctx);
    ae_draw_mesh(ctx, cube, ae_mat4_mul(ae_mat4_rotate_y(0.6f), ae_mat4_rotate_x(0.4f)), &m);
    ae_end_frame(ctx);
    cx = ae_cols(ctx) / 2; cy = ae_rows(ctx) / 2;
    CHECK(ae_get_cell(ctx, cx, cy).ch != ' ');
    CHECK(ae_get_cell(ctx, 0, 0).ch == ' ');
    CHECK(ae_get_cell(ctx, ae_cols(ctx) - 1, ae_rows(ctx) - 1).ch == ' ');
    CHECK(ae_get_stats(ctx)->triangles > 0 && ae_get_stats(ctx)->triangles <= 12);
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

static void test_depth_order(void)
{
    ae_context* ctx = scene_ctx();
    ae_mesh* cube = ae_mesh_cube(1.0f);
    ae_material red = ae_default_material(), green = ae_default_material();
    int order;
    CHECK(ctx && cube);
    if (!ctx || !cube) return;
    red.color = ae_rgb(1, 0, 0); red.unlit = 1;
    green.color = ae_rgb(0, 1, 0); green.unlit = 1;
    for (order = 0; order < 2; ++order) {
        ae_cell c;
        begin(ctx);
        if (order == 0) {
            ae_draw_mesh(ctx, cube, ae_mat4_translate(ae_v3(0, 0, 1.5f)), &red);
            ae_draw_mesh(ctx, cube, ae_mat4_scale(ae_v3(4, 4, 1)), &green);
        } else {
            ae_draw_mesh(ctx, cube, ae_mat4_scale(ae_v3(4, 4, 1)), &green);
            ae_draw_mesh(ctx, cube, ae_mat4_translate(ae_v3(0, 0, 1.5f)), &red);
        }
        ae_end_frame(ctx);
        c = ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2);
        CHECK(c.fg.r > 200 && c.fg.g < 50);  /* el rojo (cerca) tapa al verde (lejos) */
    }
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

static int raster_finite(ae_context* ctx)
{
    int i, n = ctx->rw * ctx->rh * 3;
    for (i = 0; i < n; ++i) if (!(ctx->rgb[i] == ctx->rgb[i]) || fabsf(ctx->rgb[i]) > 1e6f) return 0;
    return 1;
}

static void test_clipping(void)
{
    ae_context* ctx = scene_ctx();
    ae_vertex a, b, c;
    ae_material m = ae_default_material();
    CHECK(ctx != NULL);
    if (!ctx) return;
    memset(&a, 0, sizeof(a)); b = a; c = a;
    a.color = b.color = c.color = ae_rgb(1, 1, 1);
    a.normal = b.normal = c.normal = ae_v3(0, 1, 0);
    m.double_sided = 1;

    /* triangulo totalmente detras de la camara: nada */
    begin(ctx);
    a.position = ae_v3(-1, 0, 8); b.position = ae_v3(1, 0, 8); c.position = ae_v3(0, 1, 8);
    ae_draw_triangle(ctx, &a, &b, &c, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) == 0);

    /* suelo que cruza el plano cercano: se recorta y se dibuja sin NaN */
    begin(ctx);
    a.position = ae_v3(-6, -1, 10); b.position = ae_v3(6, -1, 10); c.position = ae_v3(0, -1, -30);
    ae_draw_triangle(ctx, &a, &b, &c, ae_mat4_identity(), &m);
    CHECK(raster_finite(ctx));
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) > 0);

    /* coordenadas gigantes */
    begin(ctx);
    a.position = ae_v3(-1e6f, -1, -1e6f); b.position = ae_v3(1e6f, -1, -1e6f); c.position = ae_v3(0, -1, 1e6f);
    ae_draw_triangle(ctx, &a, &b, &c, ae_mat4_identity(), &m);
    CHECK(raster_finite(ctx));
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) > 0);
    ae_destroy(ctx);
}

static void test_culling(void)
{
    ae_context* ctx = scene_ctx();
    ae_vertex a, b, c;
    ae_material m = ae_default_material();
    CHECK(ctx != NULL);
    if (!ctx) return;
    memset(&a, 0, sizeof(a)); b = a; c = a;
    a.color = b.color = c.color = ae_rgb(1, 1, 1);
    a.normal = b.normal = c.normal = ae_v3(0, 0, 1);
    m.unlit = 1;
    a.position = ae_v3(-1, -1, 0); b.position = ae_v3(1, -1, 0); c.position = ae_v3(0, 1, 0);
    begin(ctx);
    ae_draw_triangle(ctx, &a, &b, &c, ae_mat4_identity(), &m); /* CCW hacia la camara */
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) > 0);
    begin(ctx);
    ae_draw_triangle(ctx, &a, &c, &b, ae_mat4_identity(), &m); /* CW: cara trasera */
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) == 0);
    m.double_sided = 1;
    begin(ctx);
    ae_draw_triangle(ctx, &a, &c, &b, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(count_non_space(ctx) > 0);
    ae_destroy(ctx);
}

static void test_material_glyph_and_sprites(void)
{
    ae_context* ctx = scene_ctx();
    ae_mesh* cube = ae_mesh_cube(2.0f);
    ae_mesh* wall = ae_mesh_box(ae_v3(6, 6, 0.1f));
    ae_material m = ae_default_material(), water = ae_default_material();
    int x = 0, y = 0;
    float fx, fy;
    CHECK(ctx && cube && wall);
    if (!ctx || !cube || !wall) return;
    water.glyph = '~'; water.color = ae_rgb(0.2f, 0.4f, 1.0f); water.unlit = 1;
    begin(ctx);
    ae_draw_mesh(ctx, wall, ae_mat4_identity(), &water);
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2).ch == '~');

    begin(ctx);
    CHECK(ae_world_to_cell(ctx, ae_v3(0, 0, 0), &fx, &fy));
    CHECK_NEAR(fx, ae_cols(ctx) * 0.5, 0.5);
    CHECK_NEAR(fy, ae_rows(ctx) * 0.5, 0.5);
    x = (int)fx; y = (int)fy;
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_draw_glyph3d(ctx, ae_v3(0, 0, 0), '@', ae_rgb(1, 1, 0));   /* dentro del cubo: oculto */
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, x, y).ch != '@');
    begin(ctx);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_draw_glyph3d(ctx, ae_v3(0, 0, 2.0f), '@', ae_rgb(1, 1, 0)); /* delante: visible */
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, x, y).ch == '@');
    CHECK(ae_world_to_cell(ctx, ae_v3(0, 0, 10), &fx, &fy) == 0);  /* detras de la camara */
    ae_mesh_destroy(cube);
    ae_mesh_destroy(wall);
    ae_destroy(ctx);
}

static void render_showcase(ae_context* ctx, float t)
{
    ae_mesh* cube = ae_mesh_cube(1.4f);
    ae_mesh* sphere = ae_mesh_sphere(1.0f, 32, 16);
    ae_mesh* torus = ae_mesh_torus(0.9f, 0.3f, 32, 16);
    ae_material m = ae_default_material();
    ae_camera cam = ae_default_camera();
    ae_begin_frame(ctx);
    cam.position = ae_v3(0, 1.2f, 6.0f);
    ae_set_camera(ctx, &cam);
    m.color = ae_hex(0xFFB347);
    ae_draw_mesh(ctx, cube, ae_mat4_mul(ae_mat4_translate(ae_v3(-2.6f, 0, 0)), ae_mat4_mul(ae_mat4_rotate_y(t), ae_mat4_rotate_x(0.5f))), &m);
    m.color = ae_hex(0x9AD7FF);
    ae_draw_mesh(ctx, sphere, ae_mat4_identity(), &m);
    m.color = ae_hex(0xFF7AC8);
    ae_draw_mesh(ctx, torus, ae_mat4_mul(ae_mat4_translate(ae_v3(2.6f, 0, 0)), ae_mat4_rotate_x(1.1f)), &m);
    ae_end_frame(ctx);
    ae_mesh_destroy(cube); ae_mesh_destroy(sphere); ae_mesh_destroy(torus);
}

static void test_edges_and_determinism(void)
{
    ae_context* ctx = tf_headless(960, 400, 0);
    char *a, *b;
    int need, x, y, edges_on = 0;
    CHECK(ctx != NULL);
    if (!ctx) return;
    render_showcase(ctx, 0.7f);
    need = ae_frame_to_text(ctx, NULL, 0);
    a = (char*)malloc((size_t)need);
    b = (char*)malloc((size_t)need);
    CHECK(ae_frame_to_text(ctx, a, need) == need);
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x) edges_on += strchr("|/-\\_", ae_get_cell(ctx, x, y).ch) != NULL;
    CHECK(edges_on > 10);
    CHECK(ae_save_frame_text(ctx, "snapshot_escena.txt", 0));
    CHECK(ae_save_frame_text(ctx, "snapshot_escena_ansi.txt", 1));
    CHECK(ae_save_screenshot_bmp(ctx, "snapshot_escena.bmp"));
    render_showcase(ctx, 0.7f);
    ae_frame_to_text(ctx, b, need);
    CHECK(strcmp(a, b) == 0);                        /* render determinista */
    CHECK((int)strlen(a) == need - 1);

    ae_set_edges(ctx, 0, 0);
    render_showcase(ctx, 0.7f);
    ae_save_frame_text(ctx, "snapshot_sin_aristas.txt", 0);
    ae_set_glyph_mode(ctx, AE_GLYPH_DENSITY);
    render_showcase(ctx, 0.7f);
    ae_save_frame_text(ctx, "snapshot_densidad.txt", 0);
    ae_set_charset(ctx, " .:-=+*#%@");
    ae_set_glyph_mode(ctx, AE_GLYPH_SHAPE);
    ae_set_edges(ctx, 1, 0);
    render_showcase(ctx, 0.7f);
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x)
            if (!strchr(" .:-=+*#%@", ae_get_cell(ctx, x, y).ch)) { CHECK(!"caracter fuera del charset"); y = 1 << 20; break; }
    free(a); free(b);
    ae_destroy(ctx);
}

static void test_text_layer(void)
{
    ae_context* ctx = scene_ctx();
    int w;
    CHECK(ctx != NULL);
    if (!ctx) return;
    begin(ctx);
    ae_print(ctx, 2, 1, ae_rgb(1, 1, 1), "Hola\nMundo");
    ae_printf(ctx, -5, -5, ae_rgb(1, 1, 1), "%d", 42);               /* fuera de pantalla: ignorado */
    ae_draw_box(ctx, 0, 3, 10, 4, ae_rgb(1, 1, 1), 0);
    w = ae_print_big(ctx, 12, 3, 3, ae_rgb(1, 1, 1), "AE");
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, 2, 1).ch == 'H' && ae_get_cell(ctx, 2, 2).ch == 'M');
    CHECK(ae_get_cell(ctx, 0, 3).ch == '+' && ae_get_cell(ctx, 5, 3).ch == '-' && ae_get_cell(ctx, 0, 4).ch == '|');
    CHECK(w == 6);
    {
        int x, y, ink = 0;
        for (y = 3; y < 6; ++y) for (x = 12; x < 18; ++x) ink += ae_get_cell(ctx, x, y).ch != ' ';
        CHECK(ink >= 6);                                               /* el texto gigante deja tinta */
    }
    CHECK(ae_get_cell(ctx, -1, 0).ch == ' ' && ae_get_cell(ctx, 99999, 0).ch == ' ');
    ae_destroy(ctx);
}

static void test_color_modes(void)
{
    ae_context* ctx = scene_ctx();
    ae_mesh* wall = ae_mesh_box(ae_v3(6, 6, 0.1f));
    ae_material m = ae_default_material();
    ae_cell c;
    CHECK(ctx && wall);
    if (!ctx || !wall) return;
    m.unlit = 1; m.color = ae_rgb(0.5f, 0.25f, 0.0f);
    begin(ctx); ae_draw_mesh(ctx, wall, ae_mat4_identity(), &m); ae_end_frame(ctx);
    c = ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2);
    CHECK(c.fg.r == 255 && c.fg.g > 120 && c.fg.g < 135);              /* HUE: normalizado */
    ae_set_color_mode(ctx, AE_COLOR_FULL, ae_rgb(0, 0, 0));
    begin(ctx); ae_draw_mesh(ctx, wall, ae_mat4_identity(), &m); ae_end_frame(ctx);
    c = ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2);
    CHECK(c.fg.r > 120 && c.fg.r < 135);                               /* FULL: color real */
    ae_set_color_mode(ctx, AE_COLOR_MONO, ae_rgb(0, 1, 0));
    ae_set_background_strength(ctx, 0.5f);
    begin(ctx); ae_draw_mesh(ctx, wall, ae_mat4_identity(), &m); ae_end_frame(ctx);
    c = ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2);
    CHECK(c.fg.g == 255 && c.fg.r == 0);
    CHECK(c.bg.r > 50 && c.bg.r < 75);                                 /* fondo tintado al 50% */
    ae_mesh_destroy(wall);
    ae_destroy(ctx);
}

static void test_no_false_edges_on_planes(void)
{
    /* suelo enorme visto de forma rasante: un plano nunca debe generar aristas internas */
    ae_context* ctx = tf_headless(960, 400, 0);
    ae_mesh* floor_mesh = ae_mesh_plane(400.0f, 400.0f, 8);
    ae_material m = ae_default_material();
    ae_camera cam = ae_default_camera();
    int x, y, false_edges = 0, horizon = -1;
    CHECK(ctx && floor_mesh);
    if (!ctx || !floor_mesh) return;
    m.unlit = 1; m.color = ae_rgb(0.6f, 0.6f, 0.6f);
    ae_begin_frame(ctx);
    cam.position = ae_v3(0, 1.0f, 0); cam.target = ae_v3(0, 0.6f, -10); cam.far_plane = 150.0f;
    ae_set_camera(ctx, &cam);
    ae_draw_mesh(ctx, floor_mesh, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    for (y = 0; y < ae_rows(ctx) && horizon < 0; ++y)
        for (x = 0; x < ae_cols(ctx); ++x) if (ae_get_cell(ctx, x, y).ch != ' ') { horizon = y; break; }
    CHECK(horizon > 0);
    for (y = horizon + 2; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x) false_edges += strchr("|/\\", ae_get_cell(ctx, x, y).ch) != NULL;
    if (false_edges) ae_save_frame_text(ctx, "fallo_suelo.txt", 0);
    CHECK(false_edges == 0);
    ae_mesh_destroy(floor_mesh);
    ae_destroy(ctx);
}

/* Escena con movimiento lento: devuelve cambios de glifo acumulados (parpadeo) */
static int slow_motion_changes(float stability, int frames, char* last_frame, int cap, int* nonspace)
{
    ae_context* ctx = tf_headless(960, 400, 0);
    int f, total = 0;
    if (!ctx) return -1;
    ae_set_temporal_stability(ctx, stability);
    for (f = 0; f < frames; ++f) {
        render_showcase(ctx, 0.7f + f * 0.004f);   /* ~0.23 grados por frame */
        if (f > 0) total += ae_get_stats(ctx)->glyph_changes;
    }
    if (last_frame) ae_frame_to_text(ctx, last_frame, cap);
    if (nonspace) {
        int x, y; *nonspace = 0;
        for (y = 0; y < ae_rows(ctx); ++y) for (x = 0; x < ae_cols(ctx); ++x) *nonspace += ae_get_cell(ctx, x, y).ch != ' ';
    }
    ae_destroy(ctx);
    return total;
}

static void test_temporal_stability(void)
{
    enum { FRAMES = 60, CAP = 64 * 1024 };
    static char with_h[CAP], fresh[CAP], again[CAP];
    const float def = ae_default_config().temporal_stability;
    int nonspace = 0, diff = 0, i, x, y, bad = 0;
    int raw = slow_motion_changes(0.0f, FRAMES, NULL, 0, NULL);
    int stable = slow_motion_changes(def, FRAMES, with_h, CAP, &nonspace);
    ae_context* ctx = tf_headless(960, 400, 0);
    CHECK(ctx != NULL);
    if (!ctx) return;
    /* referencia: el mismo ultimo frame sin historia */
    ae_set_temporal_stability(ctx, 0.0f);
    render_showcase(ctx, 0.7f + (FRAMES - 1) * 0.004f);
    ae_frame_to_text(ctx, fresh, CAP);
    for (i = 0; with_h[i] && fresh[i]; ++i) diff += with_h[i] != fresh[i];
    printf("    parpadeo en %d frames: sin histeresis %d cambios, con histeresis %d (-%.0f%%); "
           "desviacion frente al frame sin historia: %d de %d celdas (%.1f%%)\n",
           FRAMES, raw, stable, raw > 0 ? 100.0 * (raw - stable) / raw : 0.0, diff, nonspace,
           nonspace ? 100.0 * diff / nonspace : 0.0);
    CHECK(raw > 0);
    CHECK(stable * 10 <= raw * 6);              /* al menos un 40% menos de parpadeo */
    /* y la imagen apenas se aparta de la eleccion ideal (la fuente sintetica de la plataforma nula
     * tiene muchos glifos casi empatados, por eso su margen es mayor) */
    CHECK(diff * 100 <= nonspace * (ctx->font.synthetic ? 15 : 8));

    /* escena estatica cuya historia ya es la eleccion ideal: 0 cambios y resultado identico */
    ae_set_temporal_stability(ctx, def);
    render_showcase(ctx, 0.7f + (FRAMES - 1) * 0.004f);
    CHECK(ae_get_stats(ctx)->glyph_changes == 0);
    ae_frame_to_text(ctx, again, CAP);
    CHECK(strcmp(again, fresh) == 0);

    /* cambiar el charset borra la historia: ningun glifo antiguo prohibido sobrevive */
    ae_set_charset(ctx, " .:-=+*#%@");
    render_showcase(ctx, 0.7f + FRAMES * 0.004f);
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x)
            if (!strchr(" .:-=+*#%@", ae_get_cell(ctx, x, y).ch)) bad++;
    CHECK(bad == 0);

    /* cambiar la rejilla borra la historia (las celdas ya no corresponden) */
    ae_set_charset(ctx, NULL);
    ae_resize_headless(ctx, 640, 400);
    render_showcase(ctx, 0.7f + FRAMES * 0.004f);
    ae_frame_to_text(ctx, again, CAP);
    ae_set_temporal_stability(ctx, 0.0f);
    render_showcase(ctx, 0.7f + FRAMES * 0.004f);
    ae_frame_to_text(ctx, fresh, CAP);
    CHECK(strcmp(again, fresh) == 0);
    ae_destroy(ctx);
}

void run_render_tests(void)
{
    RUN(test_temporal_stability);
    RUN(test_no_false_edges_on_planes);
    RUN(test_empty_and_cube);
    RUN(test_depth_order);
    RUN(test_clipping);
    RUN(test_culling);
    RUN(test_material_glyph_and_sprites);
    RUN(test_edges_and_determinism);
    RUN(test_text_layer);
    RUN(test_color_modes);
}
