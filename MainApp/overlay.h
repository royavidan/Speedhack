#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

/*
 * Compile-time macro to control whether overlay alert messages are enabled by default.
 * Set to 1 to enable, or 0 to disable (disabled by default).
 * Can also be overridden at runtime via OverlaySetEnabled(), CLI flag (--overlay),
 * or the environment variable SPEEDHACK_OVERLAY ("1"/"true"/"on" or "0"/"false"/"off").
 */
#ifndef ENABLE_OVERLAY
#define ENABLE_OVERLAY 0
#endif

#define OVERLAY_ENV_VAR "SPEEDHACK_OVERLAY"

BOOL OverlayInit(HINSTANCE hInstance);
BOOL OverlayIsEnabled(void);
void OverlaySetEnabled(BOOL enabled);
void OverlayConfigure(DWORD durationMs, BYTE maxAlpha, int width, int height, int topOffset);
HWND OverlayGetWindow(void);
void OverlayShowAlert(const char* message, BOOL isError);
void OverlayCleanup(void);
