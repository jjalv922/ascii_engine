/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_platform_win32.c - Ventana Win32 + GDI, rasterizado de fuentes con GDI, audio waveOut,
 * mandos XInput (carga dinamica), temporizador de alta resolucion.
 */
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <xinput.h>
#include "../ae_internal.h"

#if defined(_MSC_VER)
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "winmm.lib")
#endif

/* ---------------------------------------------------------------- tiempo */

static LARGE_INTEGER g_freq;
static int g_time_init;

double ae__plat_time(void)
{
    LARGE_INTEGER c;
    if (!g_time_init) {
        QueryPerformanceFrequency(&g_freq);
        timeBeginPeriod(1);
        g_time_init = 1;
    }
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)g_freq.QuadPart;
}

void ae__plat_sleep(double seconds)
{
    double end = ae__plat_time() + seconds;
    if (seconds > 0.002) Sleep((DWORD)((seconds - 0.0015) * 1000.0));
    while (ae__plat_time() < end) Sleep(0);
}

/* ---------------------------------------------------------------- ventana */

typedef struct {
    HWND hwnd;
    HDC hdc;
    ae_context* ctx;
    BITMAPINFO bmi;
    WINDOWPLACEMENT prev_place;
    int fullscreen, locked;
} win32_window;

static const char* k_class = "AsciiEngineWindow";

static void clip_cursor(win32_window* w)
{
    RECT r;
    POINT a, b;
    GetClientRect(w->hwnd, &r);
    a.x = r.left; a.y = r.top; b.x = r.right; b.y = r.bottom;
    ClientToScreen(w->hwnd, &a); ClientToScreen(w->hwnd, &b);
    r.left = a.x; r.top = a.y; r.right = b.x; r.bottom = b.y;
    ClipCursor(&r);
}

static void blit_last(win32_window* w, HDC dc)
{
    RECT r;
    const ae_context* ctx = w->ctx;
    /* se lee el framebuffer actual del contexto (no un puntero guardado: el buffer puede
     * haberse reubicado o liberado desde el ultimo present) */
    if (!ctx || !ctx->fb || ctx->fb_w <= 0 || ctx->fb_h <= 0 || (size_t)ctx->fb_w * ctx->fb_h > (size_t)ctx->fb_cap) return;
    GetClientRect(w->hwnd, &r);
    w->bmi.bmiHeader.biWidth = ctx->fb_w;
    w->bmi.bmiHeader.biHeight = -ctx->fb_h;
    /* durante el arrastre de redimension: el ultimo frame se estira (sin huecos) */
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, r.right, r.bottom, 0, 0, ctx->fb_w, ctx->fb_h, ctx->fb, &w->bmi, DIB_RGB_COLORS, SRCCOPY);
}

static void mouse_btn(ae_context* ctx, HWND hwnd, int b, int down)
{
    ae_inject_mouse_button(ctx, b, down);
    if (down) SetCapture(hwnd);
    else if (!ctx->input.mdown[0] && !ctx->input.mdown[1] && !ctx->input.mdown[2]) ReleaseCapture();
}

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    win32_window* w = (win32_window*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    ae_context* ctx = w ? w->ctx : NULL;
    if (!ctx) return DefWindowProcA(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_CLOSE:
        ctx->quit = 1;
        return 0;
    case WM_SIZE: {
        int cw = LOWORD(lp), ch = HIWORD(lp);
        if (cw > 0 && ch > 0 && (cw != ctx->win_w || ch != ctx->win_h)) {
            ctx->win_w = cw; ctx->win_h = ch;
            ctx->layout_dirty = 1;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        if (w->locked) clip_cursor(w);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        blit_last(w, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wp == VK_F4 && (GetKeyState(VK_MENU) & 0x8000)) { ctx->quit = 1; return 0; }
        ae_inject_key(ctx, (int)(wp & 0xFF), 1);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        ae_inject_key(ctx, (int)(wp & 0xFF), 0);
        return 0;
    case WM_CHAR:
        if (wp >= 32 && wp < 127) ae_inject_char(ctx, (char)wp);
        return 0;
    case WM_MOUSEMOVE: {
        float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        float dx = ctx->input.mdx, dy = ctx->input.mdy;
        ae_inject_mouse_move(ctx, x, y);
        ctx->input.mdx = dx; ctx->input.mdy = dy; /* el delta lo aporta WM_INPUT (raw) */
        return 0;
    }
    case WM_INPUT: {
        RAWINPUT ri;
        UINT size = sizeof(ri);
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            ctx->input.mdx += (float)ri.data.mouse.lLastX;
            ctx->input.mdy += (float)ri.data.mouse.lLastY;
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
    case WM_LBUTTONDOWN: mouse_btn(ctx, hwnd, AE_MOUSE_LEFT, 1); return 0;
    case WM_LBUTTONUP: mouse_btn(ctx, hwnd, AE_MOUSE_LEFT, 0); return 0;
    case WM_RBUTTONDOWN: mouse_btn(ctx, hwnd, AE_MOUSE_RIGHT, 1); return 0;
    case WM_RBUTTONUP: mouse_btn(ctx, hwnd, AE_MOUSE_RIGHT, 0); return 0;
    case WM_MBUTTONDOWN: mouse_btn(ctx, hwnd, AE_MOUSE_MIDDLE, 1); return 0;
    case WM_MBUTTONUP: mouse_btn(ctx, hwnd, AE_MOUSE_MIDDLE, 0); return 0;
    case WM_MOUSEWHEEL:
        ctx->input.wheel += (float)GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA;
        return 0;
    case WM_SETCURSOR:
        if (w->locked && LOWORD(lp) == HTCLIENT) { SetCursor(NULL); return TRUE; }
        break;
    case WM_KILLFOCUS:
        ae__input_release_all(&ctx->input);
        if (w->locked) ClipCursor(NULL);
        return 0;
    case WM_SETFOCUS:
        if (w->locked) clip_cursor(w);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void* ae__plat_window_create(ae_context* ctx, const char* title, int width, int height, int resizable)
{
    static int registered;
    win32_window* w;
    HINSTANCE inst = GetModuleHandleA(NULL);
    DWORD style = resizable ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX);
    RECT r;
    RAWINPUTDEVICE rid;

    SetProcessDPIAware();
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = wndproc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
        wc.lpszClassName = k_class;
        if (!RegisterClassA(&wc)) { ae__set_error("RegisterClass fallo (%lu)", GetLastError()); return NULL; }
        registered = 1;
    }
    w = (win32_window*)calloc(1, sizeof(win32_window));
    if (!w) return NULL;
    w->ctx = ctx;
    r.left = 0; r.top = 0; r.right = width; r.bottom = height;
    AdjustWindowRect(&r, style, FALSE);
    w->hwnd = CreateWindowExA(0, k_class, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                              r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    if (!w->hwnd) { ae__set_error("CreateWindow fallo (%lu)", GetLastError()); free(w); return NULL; }
    SetWindowLongPtrA(w->hwnd, GWLP_USERDATA, (LONG_PTR)w);
    w->hdc = GetDC(w->hwnd);
    w->bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    w->bmi.bmiHeader.biPlanes = 1;
    w->bmi.bmiHeader.biBitCount = 32;
    w->bmi.bmiHeader.biCompression = BI_RGB;

    rid.usUsagePage = 0x01; rid.usUsage = 0x02; rid.dwFlags = 0; rid.hwndTarget = w->hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    ShowWindow(w->hwnd, SW_SHOW);
    UpdateWindow(w->hwnd);
    GetClientRect(w->hwnd, &r);
    if (r.right > 0 && r.bottom > 0) { ctx->win_w = r.right; ctx->win_h = r.bottom; }
    return w;
}

void ae__plat_window_destroy(void* win)
{
    win32_window* w = (win32_window*)win;
    if (!w) return;
    if (w->locked) ClipCursor(NULL);
    SetWindowLongPtrA(w->hwnd, GWLP_USERDATA, 0);
    DestroyWindow(w->hwnd);
    free(w);
}

void ae__plat_poll(void* win, ae_context* ctx)
{
    MSG msg;
    AE_UNUSED(win);
    AE_UNUSED(ctx);
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) ctx->quit = 1;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

void ae__plat_present(void* win, const uint32_t* px, int width, int height)
{
    win32_window* w = (win32_window*)win;
    if (!w || !px) return;
    w->bmi.bmiHeader.biWidth = width;
    w->bmi.bmiHeader.biHeight = -height;
    SetDIBitsToDevice(w->hdc, 0, 0, (DWORD)width, (DWORD)height, 0, 0, 0, (UINT)height, px, &w->bmi, DIB_RGB_COLORS);
}

void ae__plat_set_title(void* win, const char* title)
{
    win32_window* w = (win32_window*)win;
    if (w) SetWindowTextA(w->hwnd, title);
}

void ae__plat_set_fullscreen(void* win, int fs)
{
    win32_window* w = (win32_window*)win;
    DWORD style;
    if (!w || w->fullscreen == fs) return;
    style = (DWORD)GetWindowLongA(w->hwnd, GWL_STYLE);
    if (fs) {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        w->prev_place.length = sizeof(w->prev_place);
        if (GetWindowPlacement(w->hwnd, &w->prev_place) &&
            GetMonitorInfoA(MonitorFromWindow(w->hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(w->hwnd, GWL_STYLE, (LONG)(style & ~WS_OVERLAPPEDWINDOW));
            SetWindowPos(w->hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongA(w->hwnd, GWL_STYLE, (LONG)(style | WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(w->hwnd, &w->prev_place);
        SetWindowPos(w->hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    w->fullscreen = fs;
}

void ae__plat_set_mouse_locked(void* win, int locked)
{
    win32_window* w = (win32_window*)win;
    if (!w) return;
    w->locked = locked;
    if (locked) { clip_cursor(w); while (ShowCursor(FALSE) >= 0) {} }
    else { ClipCursor(NULL); while (ShowCursor(TRUE) < 0) {} }
}

/* ---------------------------------------------------------------- fuente */

int ae__plat_rasterize_font(const char* face, const char* file, int size_px, int weight,
                            int* out_cw, int* out_ch, uint8_t** out_alpha)
{
    HDC dc;
    HFONT font, old_font;
    HBITMAP bmp, old_bmp;
    TEXTMETRICA tm;
    BITMAPINFO bi;
    void* bits = NULL;
    int cw = 0, ch, g, x, y, loaded = 0;
    uint8_t* alpha;
    if (file && *file) loaded = AddFontResourceExA(file, FR_PRIVATE, 0) > 0;
    dc = CreateCompatibleDC(NULL);
    if (!dc) return 0;
    font = CreateFontA(size_px, 0, 0, 0, weight, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, face && *face ? face : "Consolas");
    if (!font) { DeleteDC(dc); return 0; }
    old_font = (HFONT)SelectObject(dc, font);
    GetTextMetricsA(dc, &tm);
    ch = tm.tmHeight;
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        SIZE s; char c = (char)(AE_GLYPH_FIRST + g);
        if (GetTextExtentPoint32A(dc, &c, 1, &s) && s.cx > cw) cw = s.cx;
    }
    if (cw <= 0 || ch <= 0) { SelectObject(dc, old_font); DeleteObject(font); DeleteDC(dc); return 0; }

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    alpha = (uint8_t*)malloc((size_t)AE_GLYPH_COUNT * cw * ch);
    if (!bmp || !bits || !alpha) {
        if (bmp) DeleteObject(bmp);
        free(alpha);
        SelectObject(dc, old_font); DeleteObject(font); DeleteDC(dc);
        return 0;
    }
    old_bmp = (HBITMAP)SelectObject(dc, bmp);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, OPAQUE);
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        SIZE s; char c = (char)(AE_GLYPH_FIRST + g);
        RECT rc;
        const uint32_t* p = (const uint32_t*)bits;
        rc.left = 0; rc.top = 0; rc.right = cw; rc.bottom = ch;
        FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        GetTextExtentPoint32A(dc, &c, 1, &s);
        TextOutA(dc, (cw - s.cx) / 2, 0, &c, 1);
        GdiFlush();
        for (y = 0; y < ch; ++y)
            for (x = 0; x < cw; ++x) {
                uint32_t v = p[y * cw + x];
                uint32_t r = (v >> 16) & 0xFF, gg = (v >> 8) & 0xFF, b = v & 0xFF;
                alpha[((size_t)g * ch + y) * cw + x] = (uint8_t)((r + gg + b) / 3);
            }
    }
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteDC(dc);
    if (loaded) RemoveFontResourceExA(file, FR_PRIVATE, 0);
    *out_cw = cw; *out_ch = ch; *out_alpha = alpha;
    return 1;
}

/* ---------------------------------------------------------------- audio (waveOut) */

#define AUDIO_BUFS 4
#define AUDIO_FRAMES 512

typedef struct {
    HWAVEOUT wo;
    WAVEHDR hdr[AUDIO_BUFS];
    int16_t pcm[AUDIO_BUFS][AUDIO_FRAMES * 2];
    float mix[AUDIO_FRAMES * 2];
    HANDLE event, thread;
    volatile LONG stop;
    ae__audio_callback cb;
    void* user;
} win_audio;

static void audio_fill(win_audio* a, int i)
{
    int k;
    a->cb(a->user, a->mix, AUDIO_FRAMES);
    for (k = 0; k < AUDIO_FRAMES * 2; ++k) {
        float v = a->mix[k];
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        a->pcm[i][k] = (int16_t)(v * 32767.0f);
    }
    waveOutWrite(a->wo, &a->hdr[i], sizeof(WAVEHDR));
}

static DWORD WINAPI audio_thread(LPVOID p)
{
    win_audio* a = (win_audio*)p;
    int i;
    while (!a->stop) {
        WaitForSingleObject(a->event, 100);
        for (i = 0; i < AUDIO_BUFS && !a->stop; ++i)
            if (a->hdr[i].dwFlags & WHDR_DONE) audio_fill(a, i);
    }
    return 0;
}

void* ae__plat_audio_open(int rate, ae__audio_callback cb, void* user)
{
    win_audio* a = (win_audio*)calloc(1, sizeof(win_audio));
    WAVEFORMATEX fmt;
    int i;
    if (!a) return NULL;
    a->cb = cb; a->user = user;
    a->event = CreateEventA(NULL, FALSE, FALSE, NULL);
    memset(&fmt, 0, sizeof(fmt));
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = (DWORD)rate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = (DWORD)rate * 4;
    if (waveOutOpen(&a->wo, WAVE_MAPPER, &fmt, (DWORD_PTR)a->event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(a->event);
        free(a);
        return NULL;
    }
    for (i = 0; i < AUDIO_BUFS; ++i) {
        a->hdr[i].lpData = (LPSTR)a->pcm[i];
        a->hdr[i].dwBufferLength = sizeof(a->pcm[i]);
        waveOutPrepareHeader(a->wo, &a->hdr[i], sizeof(WAVEHDR));
        audio_fill(a, i);
    }
    a->thread = CreateThread(NULL, 0, audio_thread, a, 0, NULL);
    if (a->thread) SetThreadPriority(a->thread, THREAD_PRIORITY_TIME_CRITICAL);
    return a;
}

void ae__plat_audio_close(void* dev)
{
    win_audio* a = (win_audio*)dev;
    int i;
    if (!a) return;
    InterlockedExchange(&a->stop, 1);
    SetEvent(a->event);
    if (a->thread) { WaitForSingleObject(a->thread, INFINITE); CloseHandle(a->thread); }
    waveOutReset(a->wo);
    for (i = 0; i < AUDIO_BUFS; ++i) waveOutUnprepareHeader(a->wo, &a->hdr[i], sizeof(WAVEHDR));
    waveOutClose(a->wo);
    CloseHandle(a->event);
    free(a);
}

/* ---------------------------------------------------------------- mutex */

void* ae__plat_mutex_create(void)
{
    CRITICAL_SECTION* cs = (CRITICAL_SECTION*)malloc(sizeof(CRITICAL_SECTION));
    if (cs) InitializeCriticalSection(cs);
    return cs;
}
void ae__plat_mutex_destroy(void* m) { if (m) { DeleteCriticalSection((CRITICAL_SECTION*)m); free(m); } }
void ae__plat_mutex_lock(void* m) { EnterCriticalSection((CRITICAL_SECTION*)m); }
void ae__plat_mutex_unlock(void* m) { LeaveCriticalSection((CRITICAL_SECTION*)m); }

/* ---------------------------------------------------------------- XInput */

typedef DWORD(WINAPI* xinput_get_t)(DWORD, XINPUT_STATE*);
typedef DWORD(WINAPI* xinput_set_t)(DWORD, XINPUT_VIBRATION*);
static xinput_get_t g_xget;
static xinput_set_t g_xset;
static int g_xinput_tried;
static double g_pad_retry[AE_MAX_PADS];

static void xinput_load(void)
{
    HMODULE m;
    if (g_xinput_tried) return;
    g_xinput_tried = 1;
    m = LoadLibraryA("xinput1_4.dll");
    if (!m) m = LoadLibraryA("xinput9_1_0.dll");
    if (!m) m = LoadLibraryA("xinput1_3.dll");
    if (!m) return;
    g_xget = (xinput_get_t)(void*)GetProcAddress(m, "XInputGetState");
    g_xset = (xinput_set_t)(void*)GetProcAddress(m, "XInputSetState");
}

static float stick(SHORT v, SHORT dead)
{
    float f;
    if (v > -dead && v < dead) return 0.0f;
    f = v > 0 ? (float)(v - dead) / (32767 - dead) : (float)(v + dead) / (32768 - dead);
    return ae_clampf(f, -1.0f, 1.0f);
}

int ae__plat_gamepad_poll(int pad, ae__pad* out)
{
    XINPUT_STATE st;
    WORD b;
    double now;
    xinput_load();
    if (!g_xget || pad < 0 || pad >= AE_MAX_PADS) return 0;
    now = ae__plat_time();
    /* XInputGetState es lento con mandos desconectados: reintentar cada segundo */
    if (!out->connected && now < g_pad_retry[pad]) return 0;
    memset(&st, 0, sizeof(st));
    if (g_xget((DWORD)pad, &st) != ERROR_SUCCESS) { g_pad_retry[pad] = now + 1.0; return 0; }
    b = st.Gamepad.wButtons;
    out->connected = 1;
    out->buttons = (uint16_t)(
        ((b & XINPUT_GAMEPAD_A) ? 1u << AE_PAD_A : 0u) | ((b & XINPUT_GAMEPAD_B) ? 1u << AE_PAD_B : 0u) |
        ((b & XINPUT_GAMEPAD_X) ? 1u << AE_PAD_X : 0u) | ((b & XINPUT_GAMEPAD_Y) ? 1u << AE_PAD_Y : 0u) |
        ((b & XINPUT_GAMEPAD_LEFT_SHOULDER) ? 1u << AE_PAD_LB : 0u) | ((b & XINPUT_GAMEPAD_RIGHT_SHOULDER) ? 1u << AE_PAD_RB : 0u) |
        ((b & XINPUT_GAMEPAD_BACK) ? 1u << AE_PAD_BACK : 0u) | ((b & XINPUT_GAMEPAD_START) ? 1u << AE_PAD_START : 0u) |
        ((b & XINPUT_GAMEPAD_LEFT_THUMB) ? 1u << AE_PAD_LSTICK : 0u) | ((b & XINPUT_GAMEPAD_RIGHT_THUMB) ? 1u << AE_PAD_RSTICK : 0u) |
        ((b & XINPUT_GAMEPAD_DPAD_UP) ? 1u << AE_PAD_UP : 0u) | ((b & XINPUT_GAMEPAD_DPAD_DOWN) ? 1u << AE_PAD_DOWN : 0u) |
        ((b & XINPUT_GAMEPAD_DPAD_LEFT) ? 1u << AE_PAD_LEFT : 0u) | ((b & XINPUT_GAMEPAD_DPAD_RIGHT) ? 1u << AE_PAD_RIGHT : 0u));
    out->axis[AE_PAD_LX] = stick(st.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    out->axis[AE_PAD_LY] = stick(st.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    out->axis[AE_PAD_RX] = stick(st.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    out->axis[AE_PAD_RY] = stick(st.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    out->axis[AE_PAD_LT] = st.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? st.Gamepad.bLeftTrigger / 255.0f : 0.0f;
    out->axis[AE_PAD_RT] = st.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? st.Gamepad.bRightTrigger / 255.0f : 0.0f;
    return 1;
}

void ae__plat_gamepad_rumble(int pad, float low, float high)
{
    XINPUT_VIBRATION v;
    xinput_load();
    if (!g_xset || pad < 0 || pad >= AE_MAX_PADS) return;
    v.wLeftMotorSpeed = (WORD)(low * 65535.0f);
    v.wRightMotorSpeed = (WORD)(high * 65535.0f);
    g_xset((DWORD)pad, &v);
}

#endif /* _WIN32 */
