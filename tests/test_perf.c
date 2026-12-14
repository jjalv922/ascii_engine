/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_perf.c - Benchmark del pipeline completo (raster + ASCII + composicion). */
#include "test_framework.h"
#include "ae_internal.h"

static void bench(int w, int h, int font, int sx, int sy, int frames, float stability)
{
    ae_config c = ae_default_config();
    ae_context* ctx;
    ae_mesh *cube, *torus;
    ae_material m = ae_default_material();
    double t0, total = 0, rast = 0, res = 0, pres = 0;
    int f, i, tris = 0;
    c.headless = 1; c.enable_audio = 0; c.width = w; c.height = h; c.font_size = font;
    c.subsamples_x = sx; c.subsamples_y = sy; c.target_fps = 0;
    if (stability >= 0.0f) c.temporal_stability = stability;
    ctx = ae_create(&c);
    cube = ae_mesh_cube(0.8f);
    torus = ae_mesh_torus(1.2f, 0.4f, 48, 24);
    CHECK(ctx && cube && torus);
    if (!ctx || !cube || !torus) return;
    for (f = 0; f < frames; ++f) {
        t0 = tf_now();
        ae_begin_frame(ctx);
        for (i = 0; i < 60; ++i) {
            float a = i * 0.41f + f * 0.02f;
            ae_draw_mesh(ctx, cube, ae_mat4_mul(ae_mat4_translate(ae_v3(sinf(a) * 3.5f, cosf(a * 1.3f) * 1.5f, -2.0f - (i % 6))),
                                                ae_mat4_rotate_y(a)), &m);
        }
        ae_draw_mesh(ctx, torus, ae_mat4_rotate_x(f * 0.03f), &m);
        ae_end_frame(ctx);
        total += tf_now() - t0;
        rast += ae_get_stats(ctx)->raster_ms;
        res += ae_get_stats(ctx)->resolve_ms;
        pres += ae_get_stats(ctx)->present_ms;
        tris = ae_get_stats(ctx)->triangles;
    }
    printf("    %4dx%-4d fuente %2dpx muestras %dx%-2d -> %3dx%-3d celdas, %4dx%-4d raster, %4d tris: "
           "%6.2f ms/frame (raster %.2f, ascii %.2f, composicion %.2f) = %.0f fps%s\n",
           w, h, font, sx, sy, ae_cols(ctx), ae_rows(ctx), ctx->rw, ctx->rh, tris,
           total * 1000.0 / frames, rast / frames, res / frames, pres / frames, frames / total,
           stability == 0.0f ? "  [sin histeresis]" : "");
    CHECK(total / frames < 1.0); /* cota holgada: detecta regresiones catastroficas */
    ae_mesh_destroy(cube); ae_mesh_destroy(torus);
    ae_destroy(ctx);
}

static void test_benchmark(void)
{
    bench(1280, 720, 16, 4, 8, 40, -1.0f);
    bench(1280, 720, 16, 4, 8, 40, 0.0f);   /* A/B: coste de la estabilidad temporal */
    bench(1280, 720, 16, 2, 4, 40, -1.0f);
    bench(1920, 1080, 12, 3, 6, 20, -1.0f);
}

void run_perf_tests(void)
{
    RUN(test_benchmark);
}
