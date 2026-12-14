/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_main.c - Punto de entrada de la bateria de tests de calidad. */
#include "test_framework.h"
#include "ae_internal.h"
#include <string.h>

int g_checks, g_failures;
static const char* g_current = "";

void tf_fail(const char* file, int line, const char* expr)
{
    g_failures++;
    printf("    FALLO en %s (%s:%d): %s\n", g_current, file, line, expr);
}

void tf_begin(const char* name) { g_current = name; }
void tf_end(const char* name, int f0) { printf("  [%s] %s\n", g_failures == f0 ? " OK " : "FAIL", name); }
double tf_now(void) { return ae__plat_time(); }

ae_context* tf_headless(int w, int h, int audio)
{
    ae_config c = ae_default_config();
    c.headless = 1;
    c.enable_audio = audio;
    c.width = w;
    c.height = h;
    c.target_fps = 0;
    return ae_create(&c);
}

int main(int argc, char** argv)
{
    int perf = 1, i;
    for (i = 1; i < argc; ++i) if (!strcmp(argv[i], "--no-perf")) perf = 0;
    printf("ASCII Engine %d.%d.%d - tests de calidad\n", AE_VERSION_MAJOR, AE_VERSION_MINOR, AE_VERSION_PATCH);
    printf("[matematicas]\n");  run_math_tests();
    printf("[mallas]\n");       run_mesh_tests();
    printf("[glifos]\n");       run_glyph_tests();
    printf("[rejilla]\n");      run_layout_tests();
    printf("[render]\n");       run_render_tests();
    printf("[audio]\n");        run_audio_tests();
    printf("[input]\n");        run_input_tests();
    printf("[robustez]\n");     run_robustness_tests();
    printf("[auditoria 0.1.1]\n"); run_audit_tests();
    printf("[c++]\n");          run_cpp_tests();
    if (perf) { printf("[rendimiento]\n"); run_perf_tests(); }
    printf("\n%d comprobaciones, %d fallos\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
