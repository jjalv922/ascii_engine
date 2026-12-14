/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_framework.h - Micro framework de tests (sin dependencias). */
#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <stdio.h>
#include <math.h>
#include "ae/ae.h"

#ifdef __cplusplus
extern "C" {
#endif

extern int g_checks, g_failures;
void tf_fail(const char* file, int line, const char* expr);
void tf_begin(const char* name);
void tf_end(const char* name, int failures_before);
ae_context* tf_headless(int w, int h, int audio);
double tf_now(void);

void run_math_tests(void);
void run_mesh_tests(void);
void run_glyph_tests(void);
void run_layout_tests(void);
void run_render_tests(void);
void run_audio_tests(void);
void run_input_tests(void);
void run_robustness_tests(void);
void run_perf_tests(void);
void run_audit_tests(void);
void run_cpp_tests(void);

#ifdef __cplusplus
}
#endif

#define CHECK(c) do { g_checks++; if (!(c)) tf_fail(__FILE__, __LINE__, #c); } while (0)
#define CHECK_NEAR(a, b, eps) do { double a_ = (double)(a), b_ = (double)(b); g_checks++; \
    if (!(fabs(a_ - b_) <= (eps))) { char m_[256]; snprintf(m_, sizeof m_, "%s ~= %s  (%g vs %g)", #a, #b, a_, b_); \
    tf_fail(__FILE__, __LINE__, m_); } } while (0)
#define RUN(fn) do { int f0_ = g_failures; tf_begin(#fn); fn(); tf_end(#fn, f0_); } while (0)

#endif
