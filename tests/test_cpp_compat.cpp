/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
// test_cpp_compat.cpp - Verifica que el API publico se usa limpiamente desde C++.
#include <ae/ae.h>
#include <memory>
#include <string>
#include <vector>
#include "test_framework.h"

namespace {

struct ContextDeleter { void operator()(ae_context* c) const { ae_destroy(c); } };
struct MeshDeleter { void operator()(ae_mesh* m) const { ae_mesh_destroy(m); } };

void test_cpp_api() {
    ae_config cfg = ae_default_config();
    cfg.headless = 1;
    cfg.enable_audio = 0;
    cfg.width = 320;
    cfg.height = 180;
    std::unique_ptr<ae_context, ContextDeleter> ctx(ae_create(&cfg));
    CHECK(ctx != nullptr);
    if (!ctx) return;
    std::unique_ptr<ae_mesh, MeshDeleter> cube(ae_mesh_cube(1.5f));

    // operadores de ae_math.h en C++
    ae_vec3 a = ae_v3(1, 2, 3), b = ae_v3(4, 5, 6);
    ae_vec3 c = a + b * 2.0f - ae_v3(1, 1, 1);
    CHECK_NEAR(c.x, 8.0, 1e-6);
    CHECK_NEAR(c.z, 14.0, 1e-6);
    ae_mat4 m = ae_mat4_translate(ae_v3(1, 0, 0)) * ae_mat4_rotate_y(0.3f);
    CHECK_NEAR(ae_mat4_transform_point(m, ae_v3(0, 0, 0)).x, 1.0, 1e-6);

    ae_material mat = ae_default_material();
    ae_begin_frame(ctx.get());
    ae_draw_mesh(ctx.get(), cube.get(), ae_mat4_rotate_y(0.5f), &mat);
    ae_printf(ctx.get(), 0, 0, ae_rgb(1, 1, 1), "%s", std::string("C++").c_str());
    ae_end_frame(ctx.get());
    CHECK(ae_get_cell(ctx.get(), 0, 0).ch == 'C');
    CHECK(ae_get_cell(ctx.get(), ae_cols(ctx.get()) / 2, ae_rows(ctx.get()) / 2).ch != ' ');

    std::vector<char> text(static_cast<size_t>(ae_frame_to_text(ctx.get(), nullptr, 0)));
    CHECK(ae_frame_to_text(ctx.get(), text.data(), static_cast<int>(text.size())) == static_cast<int>(text.size()));
}

}  // namespace

extern "C" void run_cpp_tests(void) {
    RUN(test_cpp_api);
}
