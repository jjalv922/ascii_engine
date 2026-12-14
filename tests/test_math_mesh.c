/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_math_mesh.c - Matematicas y mallas. */
#include "test_framework.h"
#include "ae_internal.h"
#include <stdio.h>
#include <string.h>

static int mat_near(ae_mat4 a, ae_mat4 b, float eps)
{
    int i;
    for (i = 0; i < 16; ++i) if (fabsf(a.m[i] - b.m[i]) > eps) return 0;
    return 1;
}

static void test_inverse(void)
{
    int k;
    for (k = 0; k < 50; ++k) {
        float f = (float)k;
        ae_mat4 m = ae_mat4_trs(ae_v3(f, -2.0f * f, 0.5f), ae_quat_from_euler(0.1f * f, 0.37f * f, -0.2f * f),
                                ae_v3(1.0f + 0.1f * f, 2.0f, 0.5f + 0.05f * f));
        CHECK(mat_near(ae_mat4_mul(m, ae_mat4_inverse(m)), ae_mat4_identity(), 1e-3f));
    }
}

static void test_quat_vs_matrix(void)
{
    ae_vec3 axis = ae_v3(1, 2, 3), v = ae_v3(0.3f, -1.0f, 2.0f);
    ae_quat q = ae_quat_from_axis_angle(axis, 1.1f);
    ae_vec3 a = ae_quat_rotate(q, v);
    ae_vec3 b = ae_mat4_transform_dir(ae_mat4_rotate_axis(axis, 1.1f), v);
    ae_vec3 c = ae_mat4_transform_dir(ae_quat_to_mat4(q), v);
    CHECK_NEAR(a.x, b.x, 1e-4); CHECK_NEAR(a.y, b.y, 1e-4); CHECK_NEAR(a.z, b.z, 1e-4);
    CHECK_NEAR(a.x, c.x, 1e-4); CHECK_NEAR(a.y, c.y, 1e-4); CHECK_NEAR(a.z, c.z, 1e-4);
    /* rotate_y(90) lleva +X a -Z (mano derecha) */
    b = ae_mat4_transform_dir(ae_mat4_rotate_y(AE_PI * 0.5f), ae_v3(1, 0, 0));
    CHECK_NEAR(b.z, -1.0, 1e-5);
    {
        ae_quat s0 = ae_quat_slerp(ae_quat_identity(), q, 0.0f), s1 = ae_quat_slerp(ae_quat_identity(), q, 1.0f);
        CHECK_NEAR(s0.w, 1.0, 1e-5);
        CHECK_NEAR(s1.x, q.x, 1e-4); CHECK_NEAR(s1.w, q.w, 1e-4);
    }
}

static void test_camera_matrices(void)
{
    ae_vec3 eye = ae_v3(3, 4, 5), target = ae_v3(0, 1, 0);
    ae_mat4 v = ae_mat4_look_at(eye, target, ae_v3(0, 1, 0));
    ae_vec3 e = ae_mat4_transform_point(v, eye);
    ae_vec3 t = ae_mat4_transform_point(v, target);
    ae_mat4 p = ae_mat4_perspective(ae_radians(60), 1.5f, 0.5f, 100.0f);
    ae_vec4 n = ae_mat4_mul_v4(p, ae_v4(0, 0, -0.5f, 1));
    ae_vec4 f = ae_mat4_mul_v4(p, ae_v4(0, 0, -100.0f, 1));
    CHECK_NEAR(ae_v3_length(e), 0.0, 1e-4);
    CHECK_NEAR(t.x, 0.0, 1e-4); CHECK_NEAR(t.y, 0.0, 1e-4);
    CHECK(t.z < 0.0f); /* el objetivo queda delante (-Z) */
    CHECK_NEAR(n.z / n.w, -1.0, 1e-4);
    CHECK_NEAR(f.z / f.w, 1.0, 1e-4);
}

/* volumen con signo (teorema de la divergencia): > 0 si el winding es CCW hacia fuera */
static double signed_volume(const ae_mesh* m)
{
    const ae_vertex* v = ae_mesh_vertices(m);
    const uint32_t* id = ae_mesh_indices(m);
    int i, n = ae_mesh_index_count(m);
    double vol = 0;
    for (i = 0; i + 2 < n; i += 3) {
        ae_vec3 a = v[id[i]].position, b = v[id[i + 1]].position, c = v[id[i + 2]].position;
        vol += ae_v3_dot(a, ae_v3_cross(b, c)) / 6.0;
    }
    return vol;
}

/* fraccion de triangulos cuya normal geometrica coincide con las normales de vertice */
static double winding_agreement(const ae_mesh* m, int* bad_normals)
{
    const ae_vertex* v = ae_mesh_vertices(m);
    const uint32_t* id = ae_mesh_indices(m);
    int i, n = ae_mesh_index_count(m), good = 0, total = 0;
    *bad_normals = 0;
    for (i = 0; i < ae_mesh_vertex_count(m); ++i)
        if (fabsf(ae_v3_length(v[i].normal) - 1.0f) > 1e-3f) (*bad_normals)++;
    for (i = 0; i + 2 < n; i += 3) {
        ae_vec3 a = v[id[i]].position, b = v[id[i + 1]].position, c = v[id[i + 2]].position;
        ae_vec3 g = ae_v3_cross(ae_v3_sub(b, a), ae_v3_sub(c, a));
        ae_vec3 vn = ae_v3_add(ae_v3_add(v[id[i]].normal, v[id[i + 1]].normal), v[id[i + 2]].normal);
        if (ae_v3_length(g) < 1e-9f) continue;
        total++;
        if (ae_v3_dot(g, vn) > 0.0f) good++;
    }
    return total ? (double)good / total : 0.0;
}

static void check_primitive(const char* name, ae_mesh* m, double expected_volume, double tol)
{
    int i, bad, n;
    const uint32_t* id;
    double agree, vol;
    CHECK(m != NULL);
    if (!m) return;
    n = ae_mesh_index_count(m);
    id = ae_mesh_indices(m);
    CHECK(n > 0 && n % 3 == 0);
    for (i = 0; i < n; ++i) if (id[i] >= (uint32_t)ae_mesh_vertex_count(m)) { CHECK(!"indice fuera de rango"); break; }
    agree = winding_agreement(m, &bad);
    CHECK(bad == 0);
    if (agree != 1.0) printf("    %s: coincidencia de winding %.3f\n", name, agree);
    CHECK(agree == 1.0);
    if (expected_volume > 0) {
        vol = signed_volume(m);
        if (fabs(vol - expected_volume) > expected_volume * tol)
            printf("    %s: volumen %.4f esperado %.4f\n", name, vol, expected_volume);
        CHECK(fabs(vol - expected_volume) <= expected_volume * tol);
    }
    ae_mesh_destroy(m);
}

static void test_primitives(void)
{
    check_primitive("cubo", ae_mesh_cube(2.0f), 8.0, 1e-4);
    check_primitive("caja", ae_mesh_box(ae_v3(1, 2, 3)), 6.0, 1e-4);
    check_primitive("esfera", ae_mesh_sphere(1.0f, 48, 24), 4.0 / 3.0 * AE_PI, 0.02);
    check_primitive("cilindro", ae_mesh_cylinder(1.0f, 2.0f, 64), AE_PI * 2.0, 0.01);
    check_primitive("cono", ae_mesh_cone(1.0f, 3.0f, 64), AE_PI, 0.01);
    check_primitive("toro", ae_mesh_torus(2.0f, 0.5f, 64, 32), 2.0 * AE_PI * AE_PI * 2.0 * 0.25, 0.02);
    check_primitive("plano", ae_mesh_plane(4.0f, 4.0f, 4), 0.0, 0.0);
}

static void test_obj(void)
{
    const char* quad =
        "# comentario\n"
        "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
        "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
        "vn 0 0 1\n"
        "f 1/1/1 2/2/1 3/3/1 4/4/1\n";
    const char* neg = "v 0 0 0\r\nv 1 0 0\r\nv 0 1 0\r\nf -3 -2 -1\r\n";
    const char* vn_only = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\nf 1//1 2//1 3//1\n";
    ae_mesh* m = ae_mesh_parse_obj(quad);
    ae_vec3 mn, mx;
    CHECK(m && ae_mesh_index_count(m) == 6);
    if (m) {
        ae_mesh_bounds(m, &mn, &mx);
        CHECK_NEAR(mx.x, 1.0, 1e-6); CHECK_NEAR(mx.y, 1.0, 1e-6); CHECK_NEAR(mn.x, 0.0, 1e-6);
        CHECK_NEAR(ae_mesh_vertices(m)[2].uv.x, 1.0, 1e-6);
        CHECK_NEAR(ae_mesh_vertices(m)[0].normal.z, 1.0, 1e-6);
        ae_mesh_destroy(m);
    }
    m = ae_mesh_parse_obj(neg);
    CHECK(m && ae_mesh_index_count(m) == 3);
    if (m) {
        /* normales calculadas: triangulo CCW en XY -> +Z */
        CHECK_NEAR(ae_mesh_vertices(m)[0].normal.z, 1.0, 1e-5);
        ae_mesh_destroy(m);
    }
    m = ae_mesh_parse_obj(vn_only);
    CHECK(m && ae_mesh_index_count(m) == 3);
    ae_mesh_destroy(m);
    CHECK(ae_mesh_parse_obj("") == NULL);
    CHECK(ae_mesh_parse_obj("v 1 2 3\nf 7 8 9\n") == NULL); /* indices invalidos */
    CHECK(ae_mesh_load_obj("no_existe.obj") == NULL);
}

static void test_texture(void)
{
    ae_texture* t = ae_texture_checker(8, 8, 2, ae_rgb(1, 0, 0), ae_rgb(0, 0, 1));
    ae_color a, b, c;
    CHECK(t != NULL);
    a = ae_texture_sample(t, 0.1f, 0.9f);  /* arriba-izquierda: celda 0 */
    b = ae_texture_sample(t, 0.9f, 0.9f);  /* arriba-derecha: celda 1 */
    c = ae_texture_sample(t, 1.1f, 0.9f);  /* repeticion */
    CHECK(a.r > 0.9f && b.b > 0.9f);
    CHECK_NEAR(c.r, a.r, 1e-6);
    ae_texture_set_bilinear(t, 1);
    b = ae_texture_sample(t, 0.5f, 0.9f);  /* frontera: mezcla */
    CHECK(b.r > 0.2f && b.b > 0.2f);
    ae_texture_destroy(t);
    CHECK(ae_texture_load_bmp("no_existe.bmp") == NULL);
}

/* la version de cabecera, la de la libreria y la cadena deben coincidir */
static void test_version(void)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%d.%d.%d", AE_VERSION_MAJOR, AE_VERSION_MINOR, AE_VERSION_PATCH);
    CHECK(strcmp(buf, AE_VERSION_STRING) == 0);
    CHECK(strcmp(ae_version_string(), AE_VERSION_STRING) == 0);
    CHECK(ae_version() == AE_VERSION_NUMBER);
}

void run_math_tests(void)
{
    RUN(test_version);
    RUN(test_inverse);
    RUN(test_quat_vs_matrix);
    RUN(test_camera_matrices);
}

void run_mesh_tests(void)
{
    RUN(test_primitives);
    RUN(test_obj);
    RUN(test_texture);
}
