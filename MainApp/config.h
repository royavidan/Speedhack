#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

#define CONFIG_FILENAME "speedhack.properties"

typedef struct {
    UINT vk;
    UINT modifiers; /* Win32 MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN */
    char label[64];
} HotkeyBinding;

typedef struct {
    char loadedPath[MAX_PATH];

    /* Action hotkeys */
    HotkeyBinding keyToggleInject;
    HotkeyBinding keySpeedUp;
    HotkeyBinding keySpeedDown;
    HotkeyBinding keyAgyShortcut;

    /* Speed settings */
    double speedStep;
    double initialSpeed;

    /* Overlay settings */
    BOOL overlayEnabled;
    DWORD overlayDurationMs;
    BYTE overlayAlpha;
    int overlayWidth;
    int overlayHeight;
    int overlayTopOffset;

    /* AGY helper settings */
    BOOL agyHotkeyEnabled;

    /* Hotkey timing */
    DWORD debounceMs;
    DWORD pollIntervalMs;
} AppConfig;

void ConfigSetDefaults(AppConfig* cfg);
BOOL ConfigLoad(AppConfig* cfg, char* errBuf, size_t errBufSize);
