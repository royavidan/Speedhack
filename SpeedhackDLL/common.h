#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <stdint.h>
#include <stdio.h>

#pragma comment(lib, "user32.lib")

#ifdef BUILDING_SPEEDHACK_DLL
#define SPEEDHACK_API __declspec(dllexport)
#else
#define SPEEDHACK_API __declspec(dllimport)
#endif

extern FILE* logfile;
extern SPEEDHACK_API volatile double speed;
extern HMODULE kernelbase;

SPEEDHACK_API void __cdecl SetSpeed(double newSpeed);
SPEEDHACK_API double __cdecl ChangeSpeed(double delta);
SPEEDHACK_API double __cdecl GetSpeed(void);

SPEEDHACK_API DWORD WINAPI IncreaseSpeed(LPVOID lpParam);
SPEEDHACK_API DWORD WINAPI DecreaseSpeed(LPVOID lpParam);
SPEEDHACK_API DWORD WINAPI RemoteSetSpeed(LPVOID lpParam);
SPEEDHACK_API DWORD WINAPI RemoteChangeSpeed(LPVOID lpParam);
SPEEDHACK_API DWORD WINAPI RemoteGetSpeed(LPVOID lpParam);

typedef void(*ROUTINE)();

struct HOOK {
    ROUTINE attach, detach;
};

typedef volatile BOOL FLAG, * LPFLAG;

typedef struct {
    HANDLE hThread;
    FLAG bFlag;
} ABORTABLE_THREAD;

void* HookFunction(void* target, void* hook);
void BackupHook(void* backup, void* target);

static inline BOOL IsKeyPressed(int nVirtualKey) { return (GetAsyncKeyState(nVirtualKey) & 0x8000) != 0; }

extern struct HOOK GetTickCountHook, GetTickCount64Hook, GetSystemTimeHook, QueryPerformanceCounterHook, GetDoubleClickTimeHook;

#ifndef NDEBUG
#define LOG(func) do { if (logfile) { fprintf(logfile, "[%u]: " #func "\n", (unsigned int)GetCurrentProcessId()); fflush(logfile); } } while (0)
#define LOGLINE(str) do { if (logfile) { fprintf(logfile, "[%u]: " str "\n", (unsigned int)GetCurrentProcessId()); fflush(logfile); } } while (0)
#define LOGLINE_(str, ...) do { if (logfile) { fprintf(logfile, "[%u]: " str "\n", (unsigned int)GetCurrentProcessId(), __VA_ARGS__); fflush(logfile); } } while (0)
#define IS_DEBUG TRUE
#else
#define LOG(func) ((void)0)
#define LOGLINE(str) ((void)0)
#define LOGLINE_(str, ...) ((void)0)
#define IS_DEBUG FALSE
#endif