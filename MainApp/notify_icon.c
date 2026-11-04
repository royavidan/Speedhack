#include "notify_icon.h"
#include "resource.h"
#include <shellapi.h>
#include <string.h>

#define TRAY_WND_CLASS     "SpeedhackNotifyIconWndClass"
#define WM_TRAYICON        (WM_APP + 1)
#define TRAY_ICON_ID       1
#define IDM_TRAY_EXIT      1001

static HWND g_hTrayWnd = NULL;
static HICON g_hTrayIcon = NULL;
static NOTIFYICONDATAA g_nid;
static BOOL g_iconAdded = FALSE;
static UINT g_wmTaskbarCreated = 0;

static void ShowTrayContextMenu(HWND hwnd) {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuA(hMenu, MF_STRING, IDM_TRAY_EXIT, "Exit");

    POINT pt;
    GetCursorPos(&pt);

    /* Required by Win32 so clicking outside the menu dismisses it properly */
    SetForegroundWindow(hwnd);
    UINT clickedCmd = (UINT)TrackPopupMenu(
        hMenu,
        TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_NONOTIFY | TPM_RETURNCMD,
        pt.x, pt.y,
        0,
        hwnd,
        NULL
    );
    PostMessageA(hwnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);

    if (clickedCmd == IDM_TRAY_EXIT) {
        PostQuitMessage(0);
    }
}

static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TRAYICON) {
        UINT mouseMsg = LOWORD(lParam);
        if (mouseMsg == WM_RBUTTONUP || mouseMsg == WM_CONTEXTMENU) {
            ShowTrayContextMenu(hwnd);
        }
        return 0;
    }

    if (g_wmTaskbarCreated != 0 && msg == g_wmTaskbarCreated) {
        if (g_iconAdded) {
            Shell_NotifyIconA(NIM_ADD, &g_nid);
        }
        return 0;
    }

    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wParam) == IDM_TRAY_EXIT) {
                PostQuitMessage(0);
                return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            if (g_iconAdded) {
                Shell_NotifyIconA(NIM_DELETE, &g_nid);
                g_iconAdded = FALSE;
            }
            g_hTrayWnd = NULL;
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

BOOL NotifyIconInit(HINSTANCE hInstance) {
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = TrayWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = TRAY_WND_CLASS;

    g_hTrayIcon = (HICON)LoadImageA(
        hInstance,
        MAKEINTRESOURCEA(IDI_APP_ICON),
        IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),
        GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR
    );
    if (!g_hTrayIcon) {
        g_hTrayIcon = LoadIconA(hInstance, MAKEINTRESOURCEA(IDI_APP_ICON));
    }
    if (!g_hTrayIcon) {
        g_hTrayIcon = (HICON)LoadImageA(NULL, "icon.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    }
    if (!g_hTrayIcon) {
        g_hTrayIcon = LoadIconA(NULL, IDI_APPLICATION);
    }

    wc.hIcon = g_hTrayIcon;
    wc.hIconSm = g_hTrayIcon;

    if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return FALSE;
    }

    g_wmTaskbarCreated = RegisterWindowMessageA("TaskbarCreated");

    g_hTrayWnd = CreateWindowExA(
        0,
        TRAY_WND_CLASS,
        "SpeedhackNotifyIconWindow",
        WS_OVERLAPPED,
        0, 0, 0, 0,
        NULL, NULL, hInstance, NULL
    );
    if (!g_hTrayWnd) {
        return FALSE;
    }

    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(NOTIFYICONDATAA);
    g_nid.hWnd = g_hTrayWnd;
    g_nid.uID = TRAY_ICON_ID;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_hTrayIcon;
    strncpy(g_nid.szTip, "Speedhack (F20: Toggle, F21/F22: Speed +/-)", sizeof(g_nid.szTip) - 1);

    for (int retry = 0; retry < 5; ++retry) {
        g_iconAdded = Shell_NotifyIconA(NIM_ADD, &g_nid);
        if (g_iconAdded) {
            break;
        }
        Sleep(100);
    }
    /* Return TRUE even if taskbar is still initializing; TaskbarCreated message will re-add it */
    g_iconAdded = TRUE;
    return TRUE;
}

void NotifyIconCleanup(void) {
    if (g_iconAdded) {
        Shell_NotifyIconA(NIM_DELETE, &g_nid);
        g_iconAdded = FALSE;
    }
    if (g_hTrayWnd) {
        DestroyWindow(g_hTrayWnd);
        g_hTrayWnd = NULL;
    }
    if (g_hTrayIcon) {
        DestroyIcon(g_hTrayIcon);
        g_hTrayIcon = NULL;
    }
}
