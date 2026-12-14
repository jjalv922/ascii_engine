/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_math.h - Matematica 3D del ASCII Engine (header-only, C99 / C++).
 * Convenciones: mano derecha, camara mira a -Z, matrices column-major
 * (elemento fila r, columna c en m[c*4 + r]), NDC z en [-1, 1] (estilo OpenGL).
 */
#ifndef AE_MATH_H
#define AE_MATH_H

#include <math.h>

#if defined(__cplusplus)
#define AE_INLINE static inline
#elif defined(_MSC_VER)
#define AE_INLINE static __inline
#else
#define AE_INLINE static inline
#endif

#define AE_PI 3.14159265358979323846f

typedef struct ae_vec2 { float x, y; } ae_vec2;
typedef struct ae_vec3 { float x, y, z; } ae_vec3;
typedef struct ae_vec4 { float x, y, z, w; } ae_vec4;
typedef struct ae_quat { float x, y, z, w; } ae_quat;
typedef struct ae_mat4 { float m[16]; } ae_mat4;
typedef struct ae_color { float r, g, b, a; } ae_color;

/* ---------------- escalares ---------------- */
AE_INLINE float ae_minf(float a, float b) { return a < b ? a : b; }
AE_INLINE float ae_maxf(float a, float b) { return a > b ? a : b; }
AE_INLINE float ae_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
AE_INLINE float ae_lerpf(float a, float b, float t) { return a + (b - a) * t; }
AE_INLINE float ae_radians(float deg) { return deg * (AE_PI / 180.0f); }
AE_INLINE float ae_degrees(float rad) { return rad * (180.0f / AE_PI); }
AE_INLINE float ae_smoothstep(float e0, float e1, float x) {
    float t = ae_clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* ---------------- color ---------------- */
AE_INLINE ae_color ae_rgba(float r, float g, float b, float a) { ae_color c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }
AE_INLINE ae_color ae_rgb(float r, float g, float b) { return ae_rgba(r, g, b, 1.0f); }
AE_INLINE ae_color ae_hex(unsigned int rgb) {
    return ae_rgb(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f);
}
AE_INLINE ae_color ae_color_scale(ae_color c, float s) { return ae_rgba(c.r * s, c.g * s, c.b * s, c.a); }
AE_INLINE ae_color ae_color_lerp(ae_color a, ae_color b, float t) {
    return ae_rgba(ae_lerpf(a.r, b.r, t), ae_lerpf(a.g, b.g, t), ae_lerpf(a.b, b.b, t), ae_lerpf(a.a, b.a, t));
}
AE_INLINE float ae_luminance(ae_color c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

/* ---------------- vectores ---------------- */
AE_INLINE ae_vec2 ae_v2(float x, float y) { ae_vec2 v; v.x = x; v.y = y; return v; }
AE_INLINE ae_vec3 ae_v3(float x, float y, float z) { ae_vec3 v; v.x = x; v.y = y; v.z = z; return v; }
AE_INLINE ae_vec4 ae_v4(float x, float y, float z, float w) { ae_vec4 v; v.x = x; v.y = y; v.z = z; v.w = w; return v; }

AE_INLINE ae_vec3 ae_v3_add(ae_vec3 a, ae_vec3 b) { return ae_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
AE_INLINE ae_vec3 ae_v3_sub(ae_vec3 a, ae_vec3 b) { return ae_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
AE_INLINE ae_vec3 ae_v3_mul(ae_vec3 a, ae_vec3 b) { return ae_v3(a.x * b.x, a.y * b.y, a.z * b.z); }
AE_INLINE ae_vec3 ae_v3_scale(ae_vec3 a, float s) { return ae_v3(a.x * s, a.y * s, a.z * s); }
AE_INLINE ae_vec3 ae_v3_neg(ae_vec3 a) { return ae_v3(-a.x, -a.y, -a.z); }
AE_INLINE float ae_v3_dot(ae_vec3 a, ae_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
AE_INLINE ae_vec3 ae_v3_cross(ae_vec3 a, ae_vec3 b) {
    return ae_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
AE_INLINE float ae_v3_length(ae_vec3 a) { return sqrtf(ae_v3_dot(a, a)); }
AE_INLINE float ae_v3_dist(ae_vec3 a, ae_vec3 b) { return ae_v3_length(ae_v3_sub(a, b)); }
AE_INLINE ae_vec3 ae_v3_normalize(ae_vec3 a) {
    float l = ae_v3_length(a);
    return l > 1e-12f ? ae_v3_scale(a, 1.0f / l) : ae_v3(0.0f, 0.0f, 0.0f);
}
AE_INLINE ae_vec3 ae_v3_lerp(ae_vec3 a, ae_vec3 b, float t) {
    return ae_v3(ae_lerpf(a.x, b.x, t), ae_lerpf(a.y, b.y, t), ae_lerpf(a.z, b.z, t));
}
AE_INLINE ae_vec3 ae_v3_reflect(ae_vec3 i, ae_vec3 n) { return ae_v3_sub(i, ae_v3_scale(n, 2.0f * ae_v3_dot(i, n))); }

/* ---------------- matrices (column-major) ---------------- */
AE_INLINE ae_mat4 ae_mat4_identity(void) {
    ae_mat4 r; int i;
    for (i = 0; i < 16; ++i) r.m[i] = 0.0f;
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}
AE_INLINE ae_mat4 ae_mat4_mul(ae_mat4 a, ae_mat4 b) {
    ae_mat4 r; int c, row, k;
    for (c = 0; c < 4; ++c)
        for (row = 0; row < 4; ++row) {
            float s = 0.0f;
            for (k = 0; k < 4; ++k) s += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = s;
        }
    return r;
}
AE_INLINE ae_vec4 ae_mat4_mul_v4(ae_mat4 a, ae_vec4 v) {
    return ae_v4(a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12] * v.w,
                 a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13] * v.w,
                 a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] * v.w,
                 a.m[3] * v.x + a.m[7] * v.y + a.m[11] * v.z + a.m[15] * v.w);
}
AE_INLINE ae_vec3 ae_mat4_transform_point(ae_mat4 a, ae_vec3 p) {
    ae_vec4 r = ae_mat4_mul_v4(a, ae_v4(p.x, p.y, p.z, 1.0f));
    if (r.w != 0.0f && r.w != 1.0f) { float iw = 1.0f / r.w; return ae_v3(r.x * iw, r.y * iw, r.z * iw); }
    return ae_v3(r.x, r.y, r.z);
}
AE_INLINE ae_vec3 ae_mat4_transform_dir(ae_mat4 a, ae_vec3 d) {
    ae_vec4 r = ae_mat4_mul_v4(a, ae_v4(d.x, d.y, d.z, 0.0f));
    return ae_v3(r.x, r.y, r.z);
}
AE_INLINE ae_mat4 ae_mat4_translate(ae_vec3 t) {
    ae_mat4 r = ae_mat4_identity(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
}
AE_INLINE ae_mat4 ae_mat4_scale(ae_vec3 s) {
    ae_mat4 r = ae_mat4_identity(); r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r;
}
AE_INLINE ae_mat4 ae_mat4_rotate_x(float a) {
    ae_mat4 r = ae_mat4_identity(); float c = cosf(a), s = sinf(a);
    r.m[5] = c; r.m[9] = -s; r.m[6] = s; r.m[10] = c; return r;
}
AE_INLINE ae_mat4 ae_mat4_rotate_y(float a) {
    ae_mat4 r = ae_mat4_identity(); float c = cosf(a), s = sinf(a);
    r.m[0] = c; r.m[8] = s; r.m[2] = -s; r.m[10] = c; return r;
}
AE_INLINE ae_mat4 ae_mat4_rotate_z(float a) {
    ae_mat4 r = ae_mat4_identity(); float c = cosf(a), s = sinf(a);
    r.m[0] = c; r.m[4] = -s; r.m[1] = s; r.m[5] = c; return r;
}
AE_INLINE ae_mat4 ae_mat4_rotate_axis(ae_vec3 axis, float a) {
    ae_mat4 r = ae_mat4_identity();
    ae_vec3 n = ae_v3_normalize(axis);
    float c = cosf(a), s = sinf(a), t = 1.0f - c;
    r.m[0] = t * n.x * n.x + c;       r.m[4] = t * n.x * n.y - s * n.z; r.m[8] = t * n.x * n.z + s * n.y;
    r.m[1] = t * n.x * n.y + s * n.z; r.m[5] = t * n.y * n.y + c;       r.m[9] = t * n.y * n.z - s * n.x;
    r.m[2] = t * n.x * n.z - s * n.y; r.m[6] = t * n.y * n.z + s * n.x; r.m[10] = t * n.z * n.z + c;
    return r;
}
AE_INLINE ae_mat4 ae_mat4_perspective(float fovy_rad, float aspect, float znear, float zfar) {
    ae_mat4 r; int i; float f = 1.0f / tanf(fovy_rad * 0.5f);
    for (i = 0; i < 16; ++i) r.m[i] = 0.0f;
    r.m[0] = f / aspect; r.m[5] = f;
    r.m[10] = (zfar + znear) / (znear - zfar); r.m[11] = -1.0f;
    r.m[14] = 2.0f * zfar * znear / (znear - zfar);
    return r;
}
AE_INLINE ae_mat4 ae_mat4_ortho(float l, float r_, float b, float t, float n, float f) {
    ae_mat4 r = ae_mat4_identity();
    r.m[0] = 2.0f / (r_ - l); r.m[5] = 2.0f / (t - b); r.m[10] = -2.0f / (f - n);
    r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n);
    return r;
}
AE_INLINE ae_mat4 ae_mat4_look_at(ae_vec3 eye, ae_vec3 target, ae_vec3 up) {
    ae_mat4 r = ae_mat4_identity();
    ae_vec3 f = ae_v3_normalize(ae_v3_sub(target, eye)), s, u;
    if (ae_v3_dot(f, f) < 0.5f) f = ae_v3(0.0f, 0.0f, -1.0f);           /* eye == target */
    s = ae_v3_cross(f, up);
    if (ae_v3_dot(s, s) < 1e-10f) {                                    /* up paralelo a la vista (o nulo) */
        ae_vec3 alt = fabsf(f.y) < 0.99f ? ae_v3(0.0f, 1.0f, 0.0f) : ae_v3(0.0f, 0.0f, -1.0f);
        s = ae_v3_cross(f, alt);
    }
    s = ae_v3_normalize(s);
    u = ae_v3_cross(s, f);
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -ae_v3_dot(s, eye); r.m[13] = -ae_v3_dot(u, eye); r.m[14] = ae_v3_dot(f, eye);
    return r;
}
AE_INLINE ae_mat4 ae_mat4_transpose(ae_mat4 a) {
    ae_mat4 r; int c, row;
    for (c = 0; c < 4; ++c) for (row = 0; row < 4; ++row) r.m[c * 4 + row] = a.m[row * 4 + c];
    return r;
}
/* Inversa general. Devuelve identidad si la matriz es singular. */
AE_INLINE ae_mat4 ae_mat4_inverse(ae_mat4 a) {
    const float *m = a.m; float inv[16], det; ae_mat4 r; int i;
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (fabsf(det) < 1e-20f) return ae_mat4_identity();
    det = 1.0f / det;
    for (i = 0; i < 16; ++i) r.m[i] = inv[i] * det;
    return r;
}

/* ---------------- cuaterniones ---------------- */
AE_INLINE ae_quat ae_quat_identity(void) { ae_quat q; q.x = q.y = q.z = 0.0f; q.w = 1.0f; return q; }
AE_INLINE ae_quat ae_quat_from_axis_angle(ae_vec3 axis, float a) {
    ae_quat q; ae_vec3 n = ae_v3_normalize(axis); float s = sinf(a * 0.5f);
    q.x = n.x * s; q.y = n.y * s; q.z = n.z * s; q.w = cosf(a * 0.5f); return q;
}
AE_INLINE ae_quat ae_quat_mul(ae_quat a, ae_quat b) {
    ae_quat q;
    q.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    q.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    q.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    q.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return q;
}
AE_INLINE ae_quat ae_quat_normalize(ae_quat q) {
    float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-12f) return ae_quat_identity();
    q.x /= l; q.y /= l; q.z /= l; q.w /= l; return q;
}
/* Euler en radianes: yaw (Y), pitch (X), roll (Z). Orden de aplicacion: roll, pitch, yaw. */
AE_INLINE ae_quat ae_quat_from_euler(float pitch, float yaw, float roll) {
    ae_quat qy = ae_quat_from_axis_angle(ae_v3(0, 1, 0), yaw);
    ae_quat qx = ae_quat_from_axis_angle(ae_v3(1, 0, 0), pitch);
    ae_quat qz = ae_quat_from_axis_angle(ae_v3(0, 0, 1), roll);
    return ae_quat_mul(qy, ae_quat_mul(qx, qz));
}
AE_INLINE ae_vec3 ae_quat_rotate(ae_quat q, ae_vec3 v) {
    ae_vec3 u = ae_v3(q.x, q.y, q.z);
    ae_vec3 t = ae_v3_scale(ae_v3_cross(u, v), 2.0f);
    return ae_v3_add(ae_v3_add(v, ae_v3_scale(t, q.w)), ae_v3_cross(u, t));
}
AE_INLINE ae_mat4 ae_quat_to_mat4(ae_quat q) {
    ae_mat4 r = ae_mat4_identity();
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    r.m[0] = 1.0f - 2.0f * (yy + zz); r.m[4] = 2.0f * (xy - wz);        r.m[8] = 2.0f * (xz + wy);
    r.m[1] = 2.0f * (xy + wz);        r.m[5] = 1.0f - 2.0f * (xx + zz); r.m[9] = 2.0f * (yz - wx);
    r.m[2] = 2.0f * (xz - wy);        r.m[6] = 2.0f * (yz + wx);        r.m[10] = 1.0f - 2.0f * (xx + yy);
    return r;
}
AE_INLINE ae_quat ae_quat_slerp(ae_quat a, ae_quat b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; ae_quat r; float th, s, wa, wb;
    if (d < 0.0f) { b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w; d = -d; }
    if (d > 0.9995f) {
        r.x = ae_lerpf(a.x, b.x, t); r.y = ae_lerpf(a.y, b.y, t); r.z = ae_lerpf(a.z, b.z, t); r.w = ae_lerpf(a.w, b.w, t);
        return ae_quat_normalize(r);
    }
    th = acosf(d); s = sinf(th); wa = sinf((1.0f - t) * th) / s; wb = sinf(t * th) / s;
    r.x = a.x * wa + b.x * wb; r.y = a.y * wa + b.y * wb; r.z = a.z * wa + b.z * wb; r.w = a.w * wa + b.w * wb;
    return r;
}
/* Matriz modelo = T * R * S */
AE_INLINE ae_mat4 ae_mat4_trs(ae_vec3 t, ae_quat r, ae_vec3 s) {
    return ae_mat4_mul(ae_mat4_translate(t), ae_mat4_mul(ae_quat_to_mat4(r), ae_mat4_scale(s)));
}

#ifdef __cplusplus
/* Azucar sintactico para C++ */
inline ae_vec3 operator+(ae_vec3 a, ae_vec3 b) { return ae_v3_add(a, b); }
inline ae_vec3 operator-(ae_vec3 a, ae_vec3 b) { return ae_v3_sub(a, b); }
inline ae_vec3 operator-(ae_vec3 a) { return ae_v3_neg(a); }
inline ae_vec3 operator*(ae_vec3 a, float s) { return ae_v3_scale(a, s); }
inline ae_vec3 operator*(float s, ae_vec3 a) { return ae_v3_scale(a, s); }
inline ae_vec3& operator+=(ae_vec3& a, ae_vec3 b) { a = ae_v3_add(a, b); return a; }
inline ae_vec3& operator-=(ae_vec3& a, ae_vec3 b) { a = ae_v3_sub(a, b); return a; }
inline ae_mat4 operator*(ae_mat4 a, ae_mat4 b) { return ae_mat4_mul(a, b); }
inline ae_quat operator*(ae_quat a, ae_quat b) { return ae_quat_mul(a, b); }
#endif

#endif /* AE_MATH_H */
