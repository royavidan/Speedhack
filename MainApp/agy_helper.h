#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

/*
 * Compile-time macro to control whether the F19 agy.exe hotkey is enabled by default.
 * Set to 1 to enable, or 0 to disable.
 * Can also be overridden at runtime via the environment variable SPEEDHACK_AGY_HOTKEY (or AGY_HOTKEY)
 * set to "1"/"true"/"on" or "0"/"false"/"off".
 */
#ifndef ENABLE_AGY_HOTKEY
#define ENABLE_AGY_HOTKEY 1
#endif

#define AGY_HOTKEY_ENV_VAR     "SPEEDHACK_AGY_HOTKEY"
#define AGY_HOTKEY_ENV_VAR_ALT "AGY_HOTKEY"

BOOL AgyIsHotkeyEnabled(void);
void AgySetHotkeyEnabled(BOOL enabled);
void AgyHandleHotkey(void);
