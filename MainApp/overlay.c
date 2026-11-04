#include "overlay.h"
#include <stdio.h>
#include <string.h>

#define OVERLAY_CLASS_NAME "SpeedhackOverlayWndClass"
#define OVERLAY_WIDTH      340
#define OVERLAY_HEIGHT     64
#define OVERLAY_TOP_OFFSET 28

#define OVERLAY_TIMER_ID   1001
#define OVERLAY_TIMER_MS   30
#define OVERLAY_DURATION   2000
#define OVERLAY_MAX_ALPHA  220

/* Color key used to make area outside the ellipse completely transparent */
#define COLORKEY_RGB       RGB(255, 0, 255)
/* Dark gray background for the ellipse */
#define BG_DARK_GRAY_RGB   RGB(48, 48, 52)
/* Blue text for normal actions, red text for errors */
#define TEXT_BLUE_RGB      RGB(55, 165, 255)
#define TEXT_RED_RGB       RGB(255, 65, 65)

static HWND g_hOverlay = NULL;
static HFONT g_hFont = NULL;
static char g_alertText[256] = { 0 };
static BOOL g_isError = FALSE;
static DWORD g_alertStartTick = 0;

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
            g_hOverlay = NULL;
            PostQuitMessage(0);
            return 0;

        case WM_TIMER:
            if (wParam == OVERLAY_TIMER_ID) {
                DWORD elapsed = GetTickCount() - g_alertStartTick;
                if (elapsed >= OVERLAY_DURATION) {
                    KillTimer(hwnd, OVERLAY_TIMER_ID);
                    ShowWindow(hwnd, SW_HIDE);
                } else {
                    /* Disappear smoothly over 2 seconds */
                    DWORD remaining = OVERLAY_DURATION - elapsed;
                    BYTE alpha = (BYTE)((OVERLAY_MAX_ALPHA * remaining) / OVERLAY_DURATION);
                    if (alpha < 1) alpha = 1;
                    SetLayeredWindowAttributes(hwnd, COLORKEY_RGB, alpha, LWA_COLORKEY | LWA_ALPHA);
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

            /* Fill outer rectangle with color key so only the ellipse is visible */
            HBRUSH keyBrush = CreateSolidBrush(COLORKEY_RGB);
            FillRect(memDC, &rc, keyBrush);
            DeleteObject(keyBrush);

            /* Draw dark gray ellipse background */
            HBRUSH ellipseBrush = CreateSolidBrush(BG_DARK_GRAY_RGB);
            HPEN ellipsePen = CreatePen(PS_SOLID, 1, BG_DARK_GRAY_RGB);
            HBRUSH oldBrush = (HBRUSH)SelectObject(memDC, ellipseBrush);
            HPEN oldPen = (HPEN)SelectObject(memDC, ellipsePen);

            Ellipse(memDC, 1, 1, w - 1, h - 1);

            SelectObject(memDC, oldBrush);
            SelectObject(memDC, oldPen);
            DeleteObject(ellipseBrush);
            DeleteObject(ellipsePen);

            /* Draw centered text (blue for normal actions, red for errors) */
            SetBkMode(memDC, TRANSPARENT);
            SetTextColor(memDC, g_isError ? TEXT_RED_RGB : TEXT_BLUE_RGB);

            HFONT oldFont = NULL;
            if (g_hFont) {
                oldFont = (HFONT)SelectObject(memDC, g_hFont);
            }

            RECT textRect = { 16, 4, w - 16, h - 4 };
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

BOOL OverlayInit(HINSTANCE hInstance) {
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

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int posX = (screenWidth - OVERLAY_WIDTH) / 2;
    int posY = OVERLAY_TOP_OFFSET;

    DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                    WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;

    g_hOverlay = CreateWindowExA(
        exStyle,
        OVERLAY_CLASS_NAME,
        "SpeedhackOverlay",
        WS_POPUP,
        posX, posY,
        OVERLAY_WIDTH, OVERLAY_HEIGHT,
        NULL, NULL, hInstance, NULL
    );

    if (!g_hOverlay) {
        return FALSE;
    }

    g_hFont = CreateFontA(
        -19, 0, 0, 0,
        FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS,
        "Segoe UI"
    );

    SetLayeredWindowAttributes(g_hOverlay, COLORKEY_RGB, OVERLAY_MAX_ALPHA, LWA_COLORKEY | LWA_ALPHA);
    return TRUE;
}

HWND OverlayGetWindow(void) {
    return g_hOverlay;
}

void OverlayShowAlert(const char* message, BOOL isError) {
    if (!g_hOverlay || !message) return;

    strncpy(g_alertText, message, sizeof(g_alertText) - 1);
    g_alertText[sizeof(g_alertText) - 1] = '\0';
    g_isError = isError;
    g_alertStartTick = GetTickCount();

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int posX = (screenWidth - OVERLAY_WIDTH) / 2;
    int posY = OVERLAY_TOP_OFFSET;

    SetLayeredWindowAttributes(g_hOverlay, COLORKEY_RGB, OVERLAY_MAX_ALPHA, LWA_COLORKEY | LWA_ALPHA);
    SetWindowPos(
        g_hOverlay,
        HWND_TOPMOST,
        posX, posY,
        OVERLAY_WIDTH, OVERLAY_HEIGHT,
        SWP_NOACTIVATE | SWP_SHOWWINDOW
    );
    InvalidateRect(g_hOverlay, NULL, TRUE);
    UpdateWindow(g_hOverlay);

    SetTimer(g_hOverlay, OVERLAY_TIMER_ID, OVERLAY_TIMER_MS, NULL);
}

void OverlayCleanup(void) {
    if (g_hOverlay) {
        KillTimer(g_hOverlay, OVERLAY_TIMER_ID);
        DestroyWindow(g_hOverlay);
        g_hOverlay = NULL;
    }
    if (g_hFont) {
        DeleteObject(g_hFont);
        g_hFont = NULL;
    }
}
