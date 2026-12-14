/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * test_audit.c - Regresiones de la auditoria de la version 0.1.1.
 * Cada test reproduce un fallo encontrado en la auditoria (ver docs "Auditoria 0.1.1").
 */
#include "test_framework.h"
#include "ae_internal.h"
#include <string.h>

static int count_nonspace(ae_context* ctx)
{
    int x, y, n = 0;
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x) n += ae_get_cell(ctx, x, y).ch != ' ';
    return n;
}

static int all_cells_valid(ae_context* ctx)
{
    int x, y;
    for (y = 0; y < ae_rows(ctx); ++y)
        for (x = 0; x < ae_cols(ctx); ++x) {
            ae_cell c = ae_get_cell(ctx, x, y);
            if ((unsigned char)c.ch < 32 || (unsigned char)c.ch > 126) return 0;
        }
    return 1;
}

static ae_camera front_camera(void)
{
    ae_camera cam = ae_default_camera();
    cam.position = ae_v3(0, 0, 4);
    cam.target = ae_v3(0, 0, 0);
    return cam;
}

/* A-01: el 3D dibujado despues del texto del HUD debe verse, y el HUD debe conservarse */
static void test_3d_after_text(void)
{
    ae_context* ctx = tf_headless(640, 360, 0);
    ae_mesh* cube = ae_mesh_cube(2.0f);
    ae_material m = ae_default_material();
    ae_camera cam = front_camera();
    int cx, cy;
    CHECK(ctx && cube);
    if (!ctx || !cube) return;
    cx = ae_cols(ctx) / 2; cy = ae_rows(ctx) / 2;
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_print(ctx, 0, 0, ae_rgb(1, 1, 1), "HUD");
    ae_put_char(ctx, cx, cy - 1, '#', ae_rgb(1, 0, 0), ae_rgba(0, 0, 0, 0));
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);              /* despues del texto */
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, cx, cy).ch != ' ');                    /* el cubo se ve */
    CHECK(ae_get_cell(ctx, 0, 0).ch == 'H');                      /* y el HUD sigue encima */
    CHECK(ae_get_cell(ctx, 2, 0).ch == 'D');
    CHECK(ae_get_cell(ctx, cx, cy - 1).ch == '#');

    /* consultar una celda a mitad de frame y seguir dibujando tambien funciona */
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    CHECK(ae_get_cell(ctx, cx, cy).ch == ' ');                    /* aun no hay nada */
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    CHECK(ae_get_cell(ctx, cx, cy).ch != ' ');                    /* se re-resuelve */
    ae_end_frame(ctx);

    /* el HUD no persiste entre frames */
    ae_begin_frame(ctx);
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, 0, 0).ch == ' ');
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

/* A-02: valores NaN en vertices, materiales, luces o UV no deben leer fuera de memoria */
static void test_nan_inputs(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    ae_mesh* cube = ae_mesh_cube(2.0f);
    ae_texture* tex = ae_texture_checker(8, 8, 2, ae_rgb(1, 1, 1), ae_rgb(0, 0, 0));
    ae_material m = ae_default_material();
    ae_camera cam = front_camera();
    ae_light l;
    ae_vertex v[3];
    const float nan = (float)NAN;
    ae_mesh* obj;
    CHECK(ctx && cube && tex);
    if (!ctx || !cube || !tex) return;
    CHECK(nan != nan);
    memset(&l, 0, sizeof(l));
    memset(v, 0, sizeof(v));
    l.type = AE_LIGHT_DIRECTIONAL; l.direction = ae_v3(nan, -1, 0); l.color = ae_rgb(nan, 1, 1); l.intensity = 1;
    v[0].position = ae_v3(nan, 0, 0); v[1].position = ae_v3(1, 0, 0); v[2].position = ae_v3(0, 1, 0);
    v[0].color = v[1].color = v[2].color = ae_rgb(1, 1, 1);

    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_add_light(ctx, &l);
    m.color = ae_rgb(nan, 0.5f, 0.5f);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);              /* color NaN */
    m = ae_default_material();
    ae_draw_triangle(ctx, &v[0], &v[1], &v[2], ae_mat4_identity(), &m); /* vertice NaN */
    m.texture = tex;
    ae_draw_mesh(ctx, cube, ae_mat4_scale(ae_v3(nan, 1, 1)), &m); /* modelo NaN */
    ae_draw_line3d(ctx, ae_v3(nan, 0, 0), ae_v3(1, 1, 0), ae_rgb(1, 1, 1));
    ae_draw_glyph3d(ctx, ae_v3(0, nan, 0), '*', ae_rgb(nan, 1, 1));
    ae_print(ctx, 0, 0, ae_rgb(nan, nan, nan), "nan");
    ae_end_frame(ctx);
    CHECK(all_cells_valid(ctx));
    CHECK(ae_texture_sample(tex, nan, nan).r == ae_texture_sample(tex, nan, nan).r); /* no NaN */

    /* modo densidad con NaN */
    ae_set_glyph_mode(ctx, AE_GLYPH_DENSITY);
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    m = ae_default_material();
    m.color = ae_rgb(nan, nan, nan);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(all_cells_valid(ctx));

    /* OBJ con coordenadas no finitas: se cargan como 0 */
    obj = ae_mesh_parse_obj("v nan 0 0\nv 1 inf 0\nv 0 1 -inf\nf 1 2 3\n");
    CHECK(obj != NULL);
    if (obj) {
        const ae_vertex* ov = ae_mesh_vertices(obj);
        int i, finite = 1;
        for (i = 0; i < ae_mesh_vertex_count(obj); ++i)
            finite &= ov[i].position.x == ov[i].position.x && ov[i].position.y - ov[i].position.y == 0.0f &&
                      ov[i].position.z - ov[i].position.z == 0.0f;
        CHECK(finite);
        ae_mesh_destroy(obj);
    }
    ae_texture_destroy(tex);
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

/* cuenta las muestras dibujadas en el G-buffer del ultimo frame */
static int drawn_samples(ae_context* ctx)
{
    int i, n = 0;
    for (i = 0; i < ctx->rw * ctx->rh; ++i) n += ctx->depth[i] < 1.0f;
    return n;
}

static int draw_tri_samples(ae_context* ctx, ae_vec3 a, ae_vec3 b, ae_vec3 c, int double_sided)
{
    ae_vertex v[3];
    ae_material m = ae_default_material();
    int i;
    memset(v, 0, sizeof(v));
    v[0].position = a; v[1].position = b; v[2].position = c;
    for (i = 0; i < 3; ++i) { v[i].normal = ae_v3(0, 0, 1); v[i].color = ae_rgb(1, 1, 1); }
    m.double_sided = double_sided;
    ae_begin_frame(ctx);
    /* clip = mundo (w = 1): un vertice con x = -1 cae exactamente sobre el plano izquierdo */
    ae_set_view_projection(ctx, ae_mat4_identity(), ae_mat4_identity(), ae_v3(0, 0, 5));
    ae_draw_triangle(ctx, &v[0], &v[1], &v[2], ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    return drawn_samples(ctx);
}

/* A-03: la orientacion de un poligono recortado se decide con su area total */
static void test_clipped_orientation(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    ae_vec3 a = ae_v3(-1.0f, 0.0f, 0.0f), b = ae_v3(-2.0f, 0.5f, 0.0f), c = ae_v3(0.5f, -0.5f, 0.0f);
    int fwd, rev, both;
    CHECK(ctx != NULL);
    if (!ctx) return;
    fwd = draw_tri_samples(ctx, a, b, c, 0);
    rev = draw_tri_samples(ctx, a, c, b, 0);
    both = draw_tri_samples(ctx, a, b, c, 1);
    CHECK(both > 0);
    CHECK((fwd > 0) != (rev > 0));          /* exactamente una de las dos caras es frontal */
    CHECK(fwd + rev == both);
    ae_destroy(ctx);
}

/* A-04: camara mirando en vertical (up paralelo a la direccion de vista) */
static void test_look_at_vertical(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    ae_mesh* cube = ae_mesh_cube(2.0f);
    ae_material m = ae_default_material();
    ae_camera cam = ae_default_camera();
    ae_mat4 view;
    int i, finite = 1;
    CHECK(ctx && cube);
    if (!ctx || !cube) return;
    cam.position = ae_v3(0, 6, 0);
    cam.target = ae_v3(0, 0, 0);
    cam.up = ae_v3(0, 1, 0);
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    view = ae_get_view(ctx);
    for (i = 0; i < 16; ++i) finite &= view.m[i] == view.m[i];
    CHECK(finite);
    CHECK(ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2).ch != ' ');
    /* vista desde abajo y con up = (0,0,0) */
    cam.position = ae_v3(0, -6, 0); cam.up = ae_v3(0, 0, 0);
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(ae_get_cell(ctx, ae_cols(ctx) / 2, ae_rows(ctx) / 2).ch != ' ');
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

/* A-05: parametros de camara invalidos (near <= 0, far <= near, fov 0) se corrigen */
static void test_degenerate_camera(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    ae_mesh* cube = ae_mesh_cube(2.0f);
    ae_material m = ae_default_material();
    ae_camera cam = front_camera();
    CHECK(ctx && cube);
    if (!ctx || !cube) return;
    cam.near_plane = 0.0f;
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(count_nonspace(ctx) > 0);
    cam.near_plane = 0.1f; cam.far_plane = 0.05f; cam.fov_y = 0.0f;
    ae_begin_frame(ctx);
    ae_set_camera(ctx, &cam);
    ae_draw_mesh(ctx, cube, ae_mat4_identity(), &m);
    ae_end_frame(ctx);
    CHECK(count_nonspace(ctx) > 0);
    CHECK(all_cells_valid(ctx));
    ae_mesh_destroy(cube);
    ae_destroy(ctx);
}

/* A-06: recalcular normales de una malla con indices fuera de rango no escribe fuera */
static void test_recompute_normals_bad_indices(void)
{
    ae_vertex v[3];
    const uint32_t idx[6] = {0, 1, 2, 0, 1, 99999};
    ae_mesh* m;
    memset(v, 0, sizeof(v));
    v[0].position = ae_v3(0, 0, 0); v[1].position = ae_v3(1, 0, 0); v[2].position = ae_v3(0, 1, 0);
    m = ae_mesh_create(v, 3, idx, 6);
    CHECK(m != NULL);
    if (!m) return;
    ae_mesh_recompute_normals(m);
    CHECK_NEAR(ae_mesh_vertices(m)[0].normal.z, 1.0, 1e-5);
    ae_mesh_destroy(m);
}

static void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* A-07: BMP con dimensiones enormes se rechaza sin desbordar enteros */
static void test_bmp_huge_dimensions(void)
{
    uint8_t hdr[54 + 16];
    const char* path = "audit_huge.bmp";
    FILE* f;
    ae_texture* t;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    put32(hdr + 10, 54);
    put32(hdr + 14, 40);
    put32(hdr + 18, 1u << 27);  /* ancho * 32 bits desborda un int */
    put32(hdr + 22, 1);
    hdr[26] = 1; hdr[28] = 32;
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(hdr, 1, sizeof(hdr), f);
    fclose(f);
    t = ae_texture_load_bmp(path);
    CHECK(t == NULL);
    ae_texture_destroy(t);
    put32(hdr + 18, 2); put32(hdr + 22, 0x80000000u); /* alto = INT_MIN */
    f = fopen(path, "wb");
    if (f) { fwrite(hdr, 1, sizeof(hdr), f); fclose(f); }
    t = ae_texture_load_bmp(path);
    CHECK(t == NULL);
    ae_texture_destroy(t);
    remove(path);
}

/* A-08: el primer frame no hereda el tiempo de carga como delta */
static void test_first_frame_dt(void)
{
    ae_context* ctx = tf_headless(160, 100, 0);
    CHECK(ctx != NULL);
    if (!ctx) return;
    ae__plat_sleep(0.3);                      /* "carga de recursos" */
    ae_begin_frame(ctx);
    CHECK(ae_delta_time(ctx) <= 1.0f / 30.0f);
    ae_end_frame(ctx);
    ae_destroy(ctx);
}

/* A-09: un volumen negativo se trata como silencio (no invierte la fase) */
static void test_negative_volume(void)
{
    ae_context* ctx = tf_headless(160, 100, 1);
    ae_synth_desc d = ae_synth_default();
    ae_sound* s;
    float buf[512 * 2];
    int i, silent = 1;
    CHECK(ctx != NULL);
    if (!ctx) return;
    d.duration = 0.5f;
    s = ae_sound_synth(ctx, &d);
    CHECK(s != NULL);
    ae_play(ctx, s, -1.0f, 0.0f, 1.0f, 0);
    ae_audio_render(ctx, buf, 512);
    ae_audio_render(ctx, buf, 512);
    for (i = 0; i < 512 * 2; ++i) silent &= buf[i] == 0.0f;
    CHECK(silent);
    ae_destroy(ctx);
}

/* A-10: rejilla y sub-muestras maximas no reservan memoria absurda ni fallan */
static void test_huge_raster_capped(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    CHECK(ctx != NULL);
    if (!ctx) return;
    ae_set_grid(ctx, AE_GRID_FIXED, 1000, 1000);
    ae_set_subsamples(ctx, 16, 16);           /* sin limite: 16000 x 16000 muestras = 8 GB */
    ae_begin_frame(ctx);
    ae_end_frame(ctx);
    CHECK(ae_cols(ctx) == 1000 && ae_rows(ctx) == 1000);
    CHECK((double)ctx->rw * ctx->rh <= 16.0 * 1024 * 1024);
    CHECK(ctx->sx >= 1 && ctx->sy >= 1);
    ae_set_grid(ctx, AE_GRID_FIT_FONT, 0, 0);
    ae_set_subsamples(ctx, 4, 8);
    ae_begin_frame(ctx);
    ae_end_frame(ctx);
    CHECK(ctx->sx == 4 && ctx->sy == 8);      /* al volver a una rejilla normal se recupera lo pedido */
    ae_destroy(ctx);
}

void run_audit_tests(void)
{
    RUN(test_3d_after_text);
    RUN(test_nan_inputs);
    RUN(test_clipped_orientation);
    RUN(test_look_at_vertical);
    RUN(test_degenerate_camera);
    RUN(test_recompute_normals_bad_indices);
    RUN(test_bmp_huge_dimensions);
    RUN(test_first_frame_dt);
    RUN(test_negative_volume);
    RUN(test_huge_raster_capped);
}
