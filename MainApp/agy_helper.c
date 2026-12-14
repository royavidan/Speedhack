#include "agy_helper.h"
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>

#ifndef NDEBUG
#define AGY_LOG_INFO(fmt, ...) do { printf("[INFO]  " fmt "\n", ##__VA_ARGS__); fflush(stdout); } while (0)
#define AGY_LOG_ERR(fmt, ...)  do { fprintf(stderr, "[ERROR] " fmt "\n", ##__VA_ARGS__); fflush(stderr); } while (0)
#else
#define AGY_LOG_INFO(fmt, ...) ((void)0)
#define AGY_LOG_ERR(fmt, ...)  ((void)0)
#endif

typedef struct {
    DWORD agyPid;
    DWORD parentPid;
    HWND bestWnd;
    int bestPriority;
} AgyWndSearchCtx;

static BOOL ParseEnvBool(const char* val, BOOL* outResult) {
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

static BOOL g_agyHotkeyEnabled = (ENABLE_AGY_HOTKEY != 0) ? TRUE : FALSE;
static BOOL g_agyHotkeyOverride = FALSE;

void AgySetHotkeyEnabled(BOOL enabled) {
    g_agyHotkeyEnabled = enabled ? TRUE : FALSE;
    g_agyHotkeyOverride = TRUE;
}

BOOL AgyIsHotkeyEnabled(void) {
    if (g_agyHotkeyOverride) {
        return g_agyHotkeyEnabled;
    }

    char buf[64] = { 0 };
    BOOL envVal = FALSE;

    DWORD len = GetEnvironmentVariableA(AGY_HOTKEY_ENV_VAR, buf, sizeof(buf));
    if (len > 0 && len < sizeof(buf) && ParseEnvBool(buf, &envVal)) {
        return envVal;
    }

    len = GetEnvironmentVariableA(AGY_HOTKEY_ENV_VAR_ALT, buf, sizeof(buf));
    if (len > 0 && len < sizeof(buf) && ParseEnvBool(buf, &envVal)) {
        return envVal;
    }

    return g_agyHotkeyEnabled;
}

static BOOL FindAgyProcess(DWORD* outAgyPid, DWORD* outParentPid) {
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    DWORD foundPid = 0;
    DWORD foundParentPid = 0;
    DWORD explorerPid = 0;

    PROCESSENTRY32 pe;
    memset(&pe, 0, sizeof(pe));
    pe.dwSize = sizeof(pe);

    if (Process32First(hSnap, &pe)) {
        do {
            if (_stricmp(pe.szExeFile, "explorer.exe") == 0) {
                explorerPid = pe.th32ProcessID;
            } else if (_stricmp(pe.szExeFile, "agy.exe") == 0) {
                foundPid = pe.th32ProcessID;
                foundParentPid = pe.th32ParentProcessID;
            }
        } while (Process32Next(hSnap, &pe));
    }

    CloseHandle(hSnap);

    if (foundPid == 0) {
        return FALSE;
    }

    if (foundParentPid == explorerPid) {
        foundParentPid = 0;
    }

    *outAgyPid = foundPid;
    *outParentPid = foundParentPid;
    return TRUE;
}

static BOOL CALLBACK EnumAgyWindowsCallback(HWND hwnd, LPARAM lParam) {
    AgyWndSearchCtx* ctx = (AgyWndSearchCtx*)lParam;
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }

    if (GetWindow(hwnd, GW_OWNER) != NULL) {
        return TRUE;
    }

    DWORD wndPid = 0;
    GetWindowThreadProcessId(hwnd, &wndPid);
    if (wndPid == 0) {
        return TRUE;
    }

    if (wndPid == ctx->agyPid) {
        ctx->bestWnd = hwnd;
        ctx->bestPriority = 2;
        return FALSE;
    }

    if (ctx->parentPid != 0 && wndPid == ctx->parentPid && ctx->bestPriority < 1) {
        ctx->bestWnd = hwnd;
        ctx->bestPriority = 1;
    }

    return TRUE;
}

static HWND FindAgyWindow(DWORD agyPid, DWORD parentPid) {
    AgyWndSearchCtx ctx;
    ctx.agyPid = agyPid;
    ctx.parentPid = parentPid;
    ctx.bestWnd = NULL;
    ctx.bestPriority = 0;

    EnumWindows(EnumAgyWindowsCallback, (LPARAM)&ctx);
    return ctx.bestWnd;
}

static BOOL SendKeysViaConsoleInput(DWORD agyPid) {
    /*
     * Directly attach to agy.exe's console and inject VK_RETURN followed by
     * Ctrl+K KEY_EVENTs into CONIN$ without changing window focus or foreground state.
     */
    if (GetConsoleWindow() != NULL) {
        return FALSE;
    }

    if (!AttachConsole(agyPid)) {
        return FALSE;
    }

    HANDLE hConIn = CreateFileA(
        "CONIN$",
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        0,
        NULL
    );

    BOOL ok = FALSE;
    if (hConIn != INVALID_HANDLE_VALUE) {
        INPUT_RECORD recs[6];
        memset(recs, 0, sizeof(recs));

        WORD enterScan = (WORD)MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC);
        WORD ctrlScan  = (WORD)MapVirtualKeyW(VK_CONTROL, MAPVK_VK_TO_VSC);
        WORD kScan     = (WORD)MapVirtualKeyW('K', MAPVK_VK_TO_VSC);

        /* Enter down */
        recs[0].EventType = KEY_EVENT;
        recs[0].Event.KeyEvent.bKeyDown = TRUE;
        recs[0].Event.KeyEvent.wRepeatCount = 1;
        recs[0].Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
        recs[0].Event.KeyEvent.wVirtualScanCode = enterScan;
        recs[0].Event.KeyEvent.uChar.UnicodeChar = L'\r';
        recs[0].Event.KeyEvent.dwControlKeyState = 0;

        /* Enter up */
        recs[1].EventType = KEY_EVENT;
        recs[1].Event.KeyEvent.bKeyDown = FALSE;
        recs[1].Event.KeyEvent.wRepeatCount = 1;
        recs[1].Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
        recs[1].Event.KeyEvent.wVirtualScanCode = enterScan;
        recs[1].Event.KeyEvent.uChar.UnicodeChar = L'\r';
        recs[1].Event.KeyEvent.dwControlKeyState = 0;

        /* Ctrl down */
        recs[2].EventType = KEY_EVENT;
        recs[2].Event.KeyEvent.bKeyDown = TRUE;
        recs[2].Event.KeyEvent.wRepeatCount = 1;
        recs[2].Event.KeyEvent.wVirtualKeyCode = VK_CONTROL;
        recs[2].Event.KeyEvent.wVirtualScanCode = ctrlScan;
        recs[2].Event.KeyEvent.uChar.UnicodeChar = 0;
        recs[2].Event.KeyEvent.dwControlKeyState = LEFT_CTRL_PRESSED;

        /* K down (Ctrl+K = ASCII 0x0B) */
        recs[3].EventType = KEY_EVENT;
        recs[3].Event.KeyEvent.bKeyDown = TRUE;
        recs[3].Event.KeyEvent.wRepeatCount = 1;
        recs[3].Event.KeyEvent.wVirtualKeyCode = 'K';
        recs[3].Event.KeyEvent.wVirtualScanCode = kScan;
        recs[3].Event.KeyEvent.uChar.UnicodeChar = 0x0B;
        recs[3].Event.KeyEvent.dwControlKeyState = LEFT_CTRL_PRESSED;

        /* K up */
        recs[4].EventType = KEY_EVENT;
        recs[4].Event.KeyEvent.bKeyDown = FALSE;
        recs[4].Event.KeyEvent.wRepeatCount = 1;
        recs[4].Event.KeyEvent.wVirtualKeyCode = 'K';
        recs[4].Event.KeyEvent.wVirtualScanCode = kScan;
        recs[4].Event.KeyEvent.uChar.UnicodeChar = 0x0B;
        recs[4].Event.KeyEvent.dwControlKeyState = LEFT_CTRL_PRESSED;

        /* Ctrl up */
        recs[5].EventType = KEY_EVENT;
        recs[5].Event.KeyEvent.bKeyDown = FALSE;
        recs[5].Event.KeyEvent.wRepeatCount = 1;
        recs[5].Event.KeyEvent.wVirtualKeyCode = VK_CONTROL;
        recs[5].Event.KeyEvent.wVirtualScanCode = ctrlScan;
        recs[5].Event.KeyEvent.uChar.UnicodeChar = 0;
        recs[5].Event.KeyEvent.dwControlKeyState = 0;

        DWORD written = 0;
        ok = WriteConsoleInputW(hConIn, recs, 6, &written) && (written == 6);
        CloseHandle(hConIn);
    }

    FreeConsole();
    return ok;
}

static BOOL SendKeysViaWindowMessage(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) {
        return FALSE;
    }
    UINT enterScan = MapVirtualKeyA(VK_RETURN, MAPVK_VK_TO_VSC);
    LPARAM lParamEnterDown = (LPARAM)(1 | (enterScan << 16));
    LPARAM lParamEnterUp   = (LPARAM)(1 | (enterScan << 16) | (1U << 30) | (1U << 31));

    UINT ctrlScan = MapVirtualKeyA(VK_CONTROL, MAPVK_VK_TO_VSC);
    LPARAM lParamCtrlDown = (LPARAM)(1 | (ctrlScan << 16));
    LPARAM lParamCtrlUp   = (LPARAM)(1 | (ctrlScan << 16) | (1U << 30) | (1U << 31));

    UINT kScan = MapVirtualKeyA('K', MAPVK_VK_TO_VSC);
    LPARAM lParamKDown = (LPARAM)(1 | (kScan << 16));
    LPARAM lParamKUp   = (LPARAM)(1 | (kScan << 16) | (1U << 30) | (1U << 31));

    PostMessageA(hwnd, WM_KEYDOWN, VK_RETURN, lParamEnterDown);
    PostMessageA(hwnd, WM_KEYUP, VK_RETURN, lParamEnterUp);

    PostMessageA(hwnd, WM_KEYDOWN, VK_CONTROL, lParamCtrlDown);
    PostMessageA(hwnd, WM_KEYDOWN, 'K', lParamKDown);
    PostMessageA(hwnd, WM_KEYUP, 'K', lParamKUp);
    PostMessageA(hwnd, WM_KEYUP, VK_CONTROL, lParamCtrlUp);
    return TRUE;
}

void AgyHandleHotkey(void) {
    if (!AgyIsHotkeyEnabled()) {
        return;
    }

    DWORD agyPid = 0;
    DWORD parentPid = 0;
    if (!FindAgyProcess(&agyPid, &parentPid)) {
        AGY_LOG_INFO("F19 pressed: agy.exe is not running");
        return;
    }

    /*
     * 1. Preferred: Write the Enter and Ctrl+K key events directly into agy.exe's console input
     *    buffer (CONIN$) via AttachConsole + WriteConsoleInputW without switching windows.
     */
    if (SendKeysViaConsoleInput(agyPid)) {
        AGY_LOG_INFO("F19 pressed: sent Enter + Ctrl+K directly to agy.exe (PID %lu) via console input",
                     (unsigned long)agyPid);
        return;
    }

    /*
     * 2. Fallback (e.g., in debug builds that already own a console): Post WM_KEYDOWN/WM_KEYUP
     *    for VK_RETURN and Ctrl+K directly to agy.exe's window in the background without switching focus.
     */
    HWND hAgyWnd = FindAgyWindow(agyPid, parentPid);
    if (SendKeysViaWindowMessage(hAgyWnd)) {
        AGY_LOG_INFO("F19 pressed: posted Enter + Ctrl+K directly to agy.exe window (PID %lu, HWND=%p)",
                     (unsigned long)agyPid, (void*)hAgyWnd);
    } else {
        AGY_LOG_ERR("F19 pressed: found agy.exe (PID %lu), but could not send Enter + Ctrl+K",
                    (unsigned long)agyPid);
    }
}
