#include "common.h"

typedef ULONGLONG(WINAPI* GetTickCount64Type)(void);

static ULONGLONG start = 0;
static ULONGLONG base_scaled = 0;
static double last_speed = 2.0;
static GetTickCount64Type original;
static GetTickCount64Type target_GetTickCount64;
static void* backup;

static ULONGLONG WINAPI HookFunc(void) {
    ULONGLONG now = original();
    double cur_speed = speed;
    if (cur_speed != last_speed) {
        LogSpeedChangeIfNeeded(cur_speed);
        base_scaled = base_scaled + (ULONGLONG)((now - start) * last_speed);
        start = now;
        last_speed = cur_speed;
    }
    return base_scaled + (ULONGLONG)((now - start) * cur_speed);
}

static void attach() {
    HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
    target_GetTickCount64 = (GetTickCount64Type)(void*)GetProcAddress(kernel32, "GetTickCount64");
    original = (GetTickCount64Type)(void*)GetProcAddress(kernelbase, "GetTickCount64");
    if (target_GetTickCount64 && original) {
        ULONGLONG now = original();
        start = now;
        base_scaled = now + (g_persistState ? g_persistState->tick64_offset : 0);
        last_speed = speed;
        backup = HookFunction((void*)target_GetTickCount64, HookFunc);
    }
}

static void detach() {
    if (backup && target_GetTickCount64) {
        if (g_persistState && original) {
            ULONGLONG now = original();
            ULONGLONG cur_scaled = base_scaled + (ULONGLONG)((now - start) * speed);
            g_persistState->tick64_offset = cur_scaled - now;
            void* tmp = HookFunction((void*)target_GetTickCount64, g_persistState->thunk_GetTickCount64);
            free(tmp);
        } else {
            BackupHook(backup, (void*)target_GetTickCount64);
        }
        free(backup);
        backup = NULL;
    }
}

struct HOOK GetTickCount64Hook = { attach, detach };