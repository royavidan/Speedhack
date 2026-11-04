#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

BOOL OverlayInit(HINSTANCE hInstance);
HWND OverlayGetWindow(void);
void OverlayShowAlert(const char* message, BOOL isError);
void OverlayCleanup(void);
