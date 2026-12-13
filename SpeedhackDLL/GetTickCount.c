#include "common.h"

typedef DWORD(WINAPI* GetTickCountType)(void);

static DWORD start = 0;
static DWORD base_scaled = 0;
static double last_speed = 2.0;
static GetTickCountType original;
static void* target_func;
static void* backup;

static DWORD WINAPI HookFunc(void) {
    DWORD now = original();
    double cur_speed = speed;
    if (cur_speed != last_speed) {
        LogSpeedChangeIfNeeded(cur_speed);
        base_scaled = base_scaled + (DWORD)((now - start) * last_speed);
        start = now;
        last_speed = cur_speed;
    }
    return base_scaled + (DWORD)((now - start) * cur_speed);
}

static void attach() {
    target_func = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount");
    original = (GetTickCountType)(void*)GetProcAddress(kernelbase, "GetTickCount");
    DWORD now = original();
    start = now;
    base_scaled = now + (g_persistState ? g_persistState->tick_offset : 0);
    last_speed = speed;
    backup = HookFunction(target_func, HookFunc);
}

static void detach() {
    if (g_persistState && target_func && original) {
        DWORD now = original();
        DWORD cur_scaled = base_scaled + (DWORD)((now - start) * speed);
        g_persistState->tick_offset = cur_scaled - now;
        void* tmp = HookFunction(target_func, g_persistState->thunk_GetTickCount);
        free(tmp);
    } else {
        BackupHook(backup, target_func);
    }
    free(backup);
    backup = NULL;
}

struct HOOK GetTickCountHook = { attach, detach };