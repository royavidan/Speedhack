#include "overlay.h"
#include <dwmapi.h>
#include <stdio.h>
#include <string.h>

#define OVERLAY_CLASS_NAME        "SpeedhackOverlayWndClass"
#define FLIP_BREAKER_CLASS_NAME   "SpeedhackFlipBreakerWndClass"

#define OVERLAY_WIDTH             340
#define OVERLAY_HEIGHT            64
#define OVERLAY_TOP_OFFSET        28

#define OVERLAY_TIMER_ID          1001
#define OVERLAY_TIMER_MS          30
#define OVERLAY_DURATION          2000
#define OVERLAY_MAX_ALPHA         220

/* Dark gray background for the overlay badge */
#define BG_DARK_GRAY_RGB          RGB(48, 48, 52)
/* Blue text for normal actions, red text for errors */
#define TEXT_BLUE_RGB             RGB(55, 165, 255)
#define TEXT_RED_RGB              RGB(255, 65, 65)

static HWND g_hOverlay = NULL;
static HWND g_hFlipBreaker = NULL;
static HWND g_fullscreenRgnTarget = NULL;
static HINSTANCE g_hInstance = NULL;
static HFONT g_hFont = NULL;
static char g_alertText[256] = { 0 };
static BOOL g_isError = FALSE;
static DWORD g_alertStartTick = 0;
static BOOL g_overlayEnabled = (ENABLE_OVERLAY != 0) ? TRUE : FALSE;
static BOOL g_overlayOverride = FALSE;
static DWORD g_overlayDurationMs = OVERLAY_DURATION;
static BYTE g_overlayMaxAlpha = OVERLAY_MAX_ALPHA;
static int g_overlayWidth = OVERLAY_WIDTH;
static int g_overlayHeight = OVERLAY_HEIGHT;
static int g_overlayTopOffset = OVERLAY_TOP_OFFSET;

static BOOL ParseOverlayEnvBool(const char* val, BOOL* outResult) {
    if (!val || !val[0]) {
        return FALSE;
    }
    if (_stricmp(val, "0") == 0 ||
        _stricmp(val, "false") == 0 ||
        _stricmp(val, "off") == 0 ||
        _stricmp(val, "no") == 0) {
        *outResult = FALSE;
        return TRUE;
    }
    if (_stricmp(val, "1") == 0 ||
        _stricmp(val, "true") == 0 ||
        _stricmp(val, "on") == 0 ||
        _stricmp(val, "yes") == 0) {
        *outResult = TRUE;
        return TRUE;
    }
    return FALSE;
}

static void ApplyRoundedRegion(HWND hwnd) {
    /*
     * Equivalent of CSS border-radius: 50% pill/capsule corner radius
     * (semicircular ends where corner ellipse diameter = height).
     */
    HRGN hRgn = CreateRoundRectRgn(0, 0, g_overlayWidth + 1, g_overlayHeight + 1, g_overlayHeight, g_overlayHeight);
    if (hRgn) {
        if (!SetWindowRgn(hwnd, hRgn, TRUE)) {
            DeleteObject(hRgn);
        }
    }
}

static void EnsureFullscreenComposited(HWND fgRoot, const RECT* pMonRect) {
    if (!fgRoot || !IsWindow(fgRoot) || fgRoot == g_hOverlay || fgRoot == g_hFlipBreaker || !pMonRect) {
        return;
    }

    char className[64] = { 0 };
    if (GetClassNameA(fgRoot, className, sizeof(className))) {
        if (_stricmp(className, "Progman") == 0 ||
            _stricmp(className, "WorkerW") == 0 ||
            _stricmp(className, "Shell_TrayWnd") == 0 ||
            _stricmp(className, "Shell_SecondaryTrayWnd") == 0) {
            return;
        }
    }

    RECT rcFg;
    if (!GetWindowRect(fgRoot, &rcFg)) {
        return;
    }

    int fgW = rcFg.right - rcFg.left;
    int fgH = rcFg.bottom - rcFg.top;
    int monW = pMonRect->right - pMonRect->left;
    int monH = pMonRect->bottom - pMonRect->top;
    LONG style = GetWindowLongA(fgRoot, GWL_STYLE);

    BOOL isFullscreenOrPopup = ((style & WS_POPUP) != 0) ||
                               (fgW >= (monW * 3) / 4 && fgH >= (monH * 3) / 4);
    if (!isFullscreenOrPopup) {
        return;
    }

    /*
     * Force DWM and OpenGL/DirectFlip drivers (such as nvoglv64.dll in Balatro) out of
     * unredirected hardware flip and into DWM composition:
     * 1. Extend a 1px DWM frame margin into the client area.
     * 2. Subtract a 2x2 corner pixel (0,0)-(2,2) from a 16384x16384 window region via
     *    CombineRgn(..., RGN_DIFF) and apply it with SetWindowRgn. This converts the
     *    window's kernel SYSRGN (WNDOBJ) from SIMPLEREGION to COMPLEXREGION without
     *    clipping any visible area, preventing unredirected OpenGL hardware flip from
     *    bypassing DWM overlays.
     */
    MARGINS margins = { 0, 0, 0, 1 };
    DwmExtendFrameIntoClientArea(fgRoot, &margins);

    HRGN hCheck = CreateRectRgn(0, 0, 0, 0);
    int rgnType = ERROR;
    if (hCheck) {
        rgnType = GetWindowRgn(fgRoot, hCheck);
        DeleteObject(hCheck);
    }

    if (rgnType != COMPLEXREGION) {
        HRGN hFull = CreateRectRgn(0, 0, 16384, 16384);
        HRGN hHole = CreateRectRgn(0, 0, 2, 2);
        if (hFull && hHole) {
            CombineRgn(hFull, hFull, hHole, RGN_DIFF);
            DeleteObject(hHole);
            if (SetWindowRgn(fgRoot, hFull, TRUE)) {
                g_fullscreenRgnTarget = fgRoot;
                SetWindowPos(
                    fgRoot,
                    NULL,
                    0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                    SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_ASYNCWINDOWPOS
                );
            } else {
                DeleteObject(hFull);
            }
        } else {
            if (hFull) DeleteObject(hFull);
            if (hHole) DeleteObject(hHole);
        }
    }
}

static LRESULT CALLBACK FlipBreakerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATEANDEAT;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATEANDEAT;

        case WM_NCHITTEST:
            return HTTRANSPARENT;

        case WM_ERASEBKGND:
            return 1;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            if (hwnd == g_hOverlay) {
                g_hOverlay = NULL;
            }
            return 0;

        case WM_TIMER:
            if (wParam == OVERLAY_TIMER_ID) {
                DWORD elapsed = GetTickCount() - g_alertStartTick;
                if (elapsed >= g_overlayDurationMs) {
                    KillTimer(hwnd, OVERLAY_TIMER_ID);
                    ShowWindow(hwnd, SW_HIDE);
                    if (g_hFlipBreaker && IsWindow(g_hFlipBreaker)) {
                        ShowWindow(g_hFlipBreaker, SW_HIDE);
                    }
                } else {
                    /* Disappear smoothly over configured duration */
                    DWORD remaining = g_overlayDurationMs - elapsed;
                    BYTE alpha = (BYTE)((g_overlayMaxAlpha * remaining) / g_overlayDurationMs);
                    if (alpha < 1) alpha = 1;
                    SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);

                    /* Keep flip-breaker right behind overlay and keep overlay at top of Z-order */
                    if (g_hFlipBreaker && IsWindow(g_hFlipBreaker)) {
                        SetWindowPos(
                            g_hFlipBreaker,
                            HWND_TOPMOST,
                            0, 0, 0, 0,
                            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
                        );
                    }
                    SetWindowPos(
                        hwnd,
                        HWND_TOPMOST,
                        0, 0, 0, 0,
                        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
                    );
                }
                return 0;
            }
            break;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;

            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
            HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

            /* Fill background with dark gray (window region clips exterior to 50% rounded shape) */
            HBRUSH bgBrush = CreateSolidBrush(BG_DARK_GRAY_RGB);
            FillRect(memDC, &rc, bgBrush);

            HPEN shapePen = CreatePen(PS_SOLID, 1, BG_DARK_GRAY_RGB);
            HBRUSH oldBrush = (HBRUSH)SelectObject(memDC, bgBrush);
            HPEN oldPen = (HPEN)SelectObject(memDC, shapePen);

            RoundRect(memDC, 0, 0, w, h, h, h);

            SelectObject(memDC, oldBrush);
            SelectObject(memDC, oldPen);
            DeleteObject(bgBrush);
            DeleteObject(shapePen);

            /* Draw centered text (blue for normal actions, red for errors) */
            SetBkMode(memDC, TRANSPARENT);
            SetTextColor(memDC, g_isError ? TEXT_RED_RGB : TEXT_BLUE_RGB);

            HFONT oldFont = NULL;
            if (g_hFont) {
                oldFont = (HFONT)SelectObject(memDC, g_hFont);
            }

            RECT textRect = { 20, 4, w - 20, h - 4 };
            DrawTextA(memDC, g_alertText, -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            if (oldFont) {
                SelectObject(memDC, oldFont);
            }

            BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

            SelectObject(memDC, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDC);

            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static BOOL CreateOverlayWindow(void) {
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int posX = (screenWidth - g_overlayWidth) / 2;
    int posY = g_overlayTopOffset;

    DWORD breakerExStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    DWORD overlayExStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;

    if (!g_hFlipBreaker || !IsWindow(g_hFlipBreaker)) {
        g_hFlipBreaker = CreateWindowExA(
            breakerExStyle,
            FLIP_BREAKER_CLASS_NAME,
            "",
            WS_POPUP,
            posX + g_overlayWidth / 2, posY + g_overlayHeight / 2,
            2, 2,
            NULL, NULL, g_hInstance, NULL
        );
    }

    g_hOverlay = CreateWindowExA(
        overlayExStyle,
        OVERLAY_CLASS_NAME,
        "SpeedhackOverlay",
        WS_POPUP,
        posX, posY,
        g_overlayWidth, g_overlayHeight,
        NULL, NULL, g_hInstance, NULL
    );

    if (!g_hOverlay) {
        return FALSE;
    }

    ApplyRoundedRegion(g_hOverlay);
    SetLayeredWindowAttributes(g_hOverlay, 0, g_overlayMaxAlpha, LWA_ALPHA);
    return TRUE;
}

BOOL OverlayInit(HINSTANCE hInstance) {
    g_hInstance = hInstance;

    if (!g_overlayOverride) {
        char buf[64] = { 0 };
        BOOL envVal = FALSE;
        DWORD len = GetEnvironmentVariableA(OVERLAY_ENV_VAR, buf, sizeof(buf));
        if (len > 0 && len < sizeof(buf) && ParseOverlayEnvBool(buf, &envVal)) {
            g_overlayEnabled = envVal;
        }
    }

    WNDCLASSEXA wcBreaker;
    memset(&wcBreaker, 0, sizeof(wcBreaker));
    wcBreaker.cbSize = sizeof(WNDCLASSEXA);
    wcBreaker.lpfnWndProc = FlipBreakerWndProc;
    wcBreaker.hInstance = hInstance;
    wcBreaker.lpszClassName = FLIP_BREAKER_CLASS_NAME;
    RegisterClassExA(&wcBreaker);

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = OverlayWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = OVERLAY_CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return FALSE;
    }

    if (!g_hFont) {
        g_hFont = CreateFontA(
            -19, 0, 0, 0,
            FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
            "Segoe UI"
        );
    }

    if (!g_overlayEnabled) {
        return TRUE;
    }

    return CreateOverlayWindow();
}

BOOL OverlayIsEnabled(void) {
    return g_overlayEnabled;
}

void OverlaySetEnabled(BOOL enabled) {
    g_overlayEnabled = enabled ? TRUE : FALSE;
    g_overlayOverride = TRUE;

    if (!g_overlayEnabled) {
        if (g_hOverlay && IsWindow(g_hOverlay)) {
            KillTimer(g_hOverlay, OVERLAY_TIMER_ID);
            ShowWindow(g_hOverlay, SW_HIDE);
        }
        if (g_hFlipBreaker && IsWindow(g_hFlipBreaker)) {
            ShowWindow(g_hFlipBreaker, SW_HIDE);
        }
    }
}

void OverlayConfigure(DWORD durationMs, BYTE maxAlpha, int width, int height, int topOffset) {
    if (durationMs >= 100) g_overlayDurationMs = durationMs;
    if (maxAlpha >= 1) g_overlayMaxAlpha = maxAlpha;
    if (width >= 80) g_overlayWidth = width;
    if (height >= 24) g_overlayHeight = height;
    if (topOffset >= 0) g_overlayTopOffset = topOffset;
}

HWND OverlayGetWindow(void) {
    return g_hOverlay;
}

void OverlayShowAlert(const char* message, BOOL isError) {
    if (!g_overlayEnabled || !message) {
        return;
    }

    if (!g_hOverlay || !IsWindow(g_hOverlay)) {
        if (!CreateOverlayWindow()) {
            return;
        }
    }

    strncpy(g_alertText, message, sizeof(g_alertText) - 1);
    g_alertText[sizeof(g_alertText) - 1] = '\0';
    g_isError = isError;
    g_alertStartTick = GetTickCount();

    HWND fgWnd = GetForegroundWindow();
    HWND fgRoot = NULL;
    if (fgWnd && fgWnd != g_hOverlay && fgWnd != g_hFlipBreaker) {
        fgRoot = GetAncestor(fgWnd, GA_ROOT);
    }

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    RECT monRect = { 0, 0, screenW, screenH };
    int posX = (screenW - g_overlayWidth) / 2;
    int posY = g_overlayTopOffset;

    HMONITOR hMon = MonitorFromWindow(fgRoot ? fgRoot : g_hOverlay, MONITOR_DEFAULTTONEAREST);
    if (hMon) {
        MONITORINFO mi;
        memset(&mi, 0, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoA(hMon, &mi)) {
            monRect = mi.rcMonitor;
            int monWidth = mi.rcMonitor.right - mi.rcMonitor.left;
            posX = mi.rcMonitor.left + (monWidth - g_overlayWidth) / 2;
            posY = mi.rcMonitor.top + g_overlayTopOffset;
        }
    }

    EnsureFullscreenComposited(fgRoot, &monRect);

    /* Position the 2x2 non-layered flip-breaker directly underneath the center of the overlay */
    if (g_hFlipBreaker && IsWindow(g_hFlipBreaker)) {
        SetWindowPos(
            g_hFlipBreaker,
            HWND_TOPMOST,
            posX + g_overlayWidth / 2,
            posY + g_overlayHeight / 2,
            2, 2,
            SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER
        );
    }

    ApplyRoundedRegion(g_hOverlay);
    SetLayeredWindowAttributes(g_hOverlay, 0, g_overlayMaxAlpha, LWA_ALPHA);

    SetWindowPos(
        g_hOverlay,
        HWND_TOPMOST,
        posX, posY,
        g_overlayWidth, g_overlayHeight,
        SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER
    );
    RedrawWindow(g_hOverlay, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME);

    SetTimer(g_hOverlay, OVERLAY_TIMER_ID, OVERLAY_TIMER_MS, NULL);
}

void OverlayCleanup(void) {
    if (g_fullscreenRgnTarget && IsWindow(g_fullscreenRgnTarget)) {
        SetWindowRgn(g_fullscreenRgnTarget, NULL, FALSE);
        g_fullscreenRgnTarget = NULL;
    }
    if (g_hOverlay) {
        if (IsWindow(g_hOverlay)) {
            KillTimer(g_hOverlay, OVERLAY_TIMER_ID);
            DestroyWindow(g_hOverlay);
        }
        g_hOverlay = NULL;
    }
    if (g_hFlipBreaker) {
        if (IsWindow(g_hFlipBreaker)) {
            DestroyWindow(g_hFlipBreaker);
        }
        g_hFlipBreaker = NULL;
    }
    if (g_hFont) {
        DeleteObject(g_hFont);
        g_hFont = NULL;
    }
}
