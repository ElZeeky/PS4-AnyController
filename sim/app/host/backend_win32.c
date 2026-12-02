/*
 * app/host/backend_win32.c - a real window for the PC simulator (Windows).
 *
 * No SDL, no extra libraries: plain Win32 (user32 + gdi32), keyboard through
 * GetAsyncKeyState and any Xbox-style pad through XInput, loaded at run time so
 * the build needs nothing but zig. The frame is stretched to the window with the
 * 16:9 shape kept, so you can enlarge it to judge text on a TV-sized screen.
 *
 *   Keyboard                          Pad (XInput)
 *   Arrows        D-pad               D-pad          D-pad
 *   Enter / Z     Cross               A              Cross
 *   Backspace / X Circle              B              Circle
 *   C / V         Square / Triangle   X / Y          Square / Triangle
 *   Q / E         L1 / R1             LB / RB        L1 / R1
 *   1 / 3         L2 / R2             triggers       L2 / R2
 *   F / G         L3 / R3             stick clicks   L3 / R3
 *   Tab / O       Options             Start          Options
 *   W A S D       left stick          sticks         sticks
 *   I J K L       right stick
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_backend.h"

enum {
    P_L3 = 0x2, P_R3 = 0x4, P_OPTIONS = 0x8, P_UP = 0x10, P_RIGHT = 0x20, P_DOWN = 0x40,
    P_LEFT = 0x80, P_L2 = 0x100, P_R2 = 0x200, P_L1 = 0x400, P_R1 = 0x800,
    P_TRIANGLE = 0x1000, P_CIRCLE = 0x2000, P_CROSS = 0x4000, P_SQUARE = 0x8000
};

static HWND g_wnd;
static int g_w, g_h, g_closed;
static uint32_t *g_last;                 /* copy of the last frame, for WM_PAINT */

typedef struct { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } xgamepad;
typedef struct { DWORD packet; xgamepad pad; } xstate;
typedef DWORD (WINAPI *xinput_get)(DWORD, xstate *);
static xinput_get g_xget;

static void paint(HDC dc)
{
    RECT rc;
    BITMAPINFO bi;
    int cw, ch, dw, dh, dx, dy;
    if (!g_last) return;
    GetClientRect(g_wnd, &rc);
    cw = rc.right - rc.left; ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    dw = cw; dh = cw * g_h / g_w;
    if (dh > ch) { dh = ch; dw = ch * g_w / g_h; }
    dx = (cw - dw) / 2; dy = (ch - dh) / 2;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = g_w;
    bi.bmiHeader.biHeight = -g_h;        /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    PatBlt(dc, 0, 0, cw, ch, BLACKNESS);
    StretchDIBits(dc, dx, dy, dw, dh, 0, 0, g_w, g_h, g_last, &bi, DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
        case WM_CLOSE: g_closed = 1; return 0;
        case WM_DESTROY: g_closed = 1; return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(wnd, &ps);
            paint(dc);
            EndPaint(wnd, &ps);
            return 0;
        }
    }
    return DefWindowProcA(wnd, msg, wp, lp);
}

int host_backend_open(int w, int h, const char *title)
{
    WNDCLASSA wc;
    RECT rc = { 0, 0, w, h };
    HMODULE xi;
    g_w = w; g_h = h;
    g_last = (uint32_t *)calloc((size_t)w * (size_t)h, 4);
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "XcpSim";
    if (!RegisterClassA(&wc)) return -1;
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    g_wnd = CreateWindowA("XcpSim", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                          CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                          NULL, NULL, wc.hInstance, NULL);
    if (!g_wnd) return -1;
    xi = LoadLibraryA("xinput1_4.dll");
    if (!xi) xi = LoadLibraryA("xinput1_3.dll");
    if (!xi) xi = LoadLibraryA("xinput9_1_0.dll");
    if (xi) g_xget = (xinput_get)GetProcAddress(xi, "XInputGetState");
    timeBeginPeriod(1);
    return 0;
}

static int key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static uint8_t axis_from_keys(int neg, int pos) { return (uint8_t)(128 + (pos ? 127 : 0) - (neg ? 128 : 0)); }
static uint8_t axis_from_short(SHORT v)
{
    if (v > -7849 && v < 7849) return 128;
    return (uint8_t)(((int)v + 32768) >> 8);
}

void host_backend_poll(host_input *in)
{
    MSG msg;
    uint32_t b = 0;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    memset(in, 0, sizeof(*in));
    in->lx = in->ly = in->rx = in->ry = 128;
    in->quit = g_closed;
    if (GetForegroundWindow() == g_wnd) {
        if (key(VK_UP)) b |= P_UP;
        if (key(VK_DOWN)) b |= P_DOWN;
        if (key(VK_LEFT)) b |= P_LEFT;
        if (key(VK_RIGHT)) b |= P_RIGHT;
        if (key(VK_RETURN) || key('Z')) b |= P_CROSS;
        if (key(VK_BACK) || key('X')) b |= P_CIRCLE;
        if (key('C')) b |= P_SQUARE;
        if (key('V')) b |= P_TRIANGLE;
        if (key('Q')) b |= P_L1;
        if (key('E')) b |= P_R1;
        if (key('1')) { b |= P_L2; in->l2 = 255; }
        if (key('3')) { b |= P_R2; in->r2 = 255; }
        if (key('F')) b |= P_L3;
        if (key('G')) b |= P_R3;
        if (key(VK_TAB) || key('O')) b |= P_OPTIONS;
        in->lx = axis_from_keys(key('A'), key('D'));
        in->ly = axis_from_keys(key('W'), key('S'));
        in->rx = axis_from_keys(key('J'), key('L'));
        in->ry = axis_from_keys(key('I'), key('K'));
        if (b || in->lx != 128 || in->ly != 128 || in->rx != 128 || in->ry != 128)
            in->connected = 1;
    }
    if (g_xget) {
        xstate st;
        if (g_xget(0, &st) == ERROR_SUCCESS) {
            WORD x = st.pad.buttons;
            in->connected = 1;
            if (x & 0x0001) b |= P_UP;
            if (x & 0x0002) b |= P_DOWN;
            if (x & 0x0004) b |= P_LEFT;
            if (x & 0x0008) b |= P_RIGHT;
            if (x & 0x0010) b |= P_OPTIONS;
            if (x & 0x0040) b |= P_L3;
            if (x & 0x0080) b |= P_R3;
            if (x & 0x0100) b |= P_L1;
            if (x & 0x0200) b |= P_R1;
            if (x & 0x1000) b |= P_CROSS;
            if (x & 0x2000) b |= P_CIRCLE;
            if (x & 0x4000) b |= P_SQUARE;
            if (x & 0x8000) b |= P_TRIANGLE;
            if (st.pad.lt > 30) b |= P_L2;
            if (st.pad.rt > 30) b |= P_R2;
            if (st.pad.lt > in->l2) in->l2 = st.pad.lt;
            if (st.pad.rt > in->r2) in->r2 = st.pad.rt;
            if (st.pad.lx > 7849 || st.pad.lx < -7849) in->lx = axis_from_short(st.pad.lx);
            if (st.pad.ly > 7849 || st.pad.ly < -7849) in->ly = (uint8_t)(255 - axis_from_short(st.pad.ly));
            if (st.pad.rx > 7849 || st.pad.rx < -7849) in->rx = axis_from_short(st.pad.rx);
            if (st.pad.ry > 7849 || st.pad.ry < -7849) in->ry = (uint8_t)(255 - axis_from_short(st.pad.ry));
        }
    }
    in->buttons = b;
}

void host_backend_present(const uint32_t *argb, int w, int h)
{
    HDC dc;
    memcpy(g_last, argb, (size_t)w * (size_t)h * 4);
    dc = GetDC(g_wnd);
    paint(dc);
    ReleaseDC(g_wnd, dc);
}

void host_backend_close(void)
{
    timeEndPeriod(1);
    if (g_wnd) DestroyWindow(g_wnd);
    g_wnd = NULL;
}

int host_backend_is_headless(void) { return 0; }
