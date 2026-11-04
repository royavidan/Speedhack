#include "common.h"

typedef DWORD(WINAPI* GetTickCountType)(void);

static DWORD start = 0;
static DWORD base_scaled = 0;
static double last_speed = 2.0;
static GetTickCountType original;
static void* target_func;
static void* backup;

static DWORD WINAPI HookFunc(void) {
    LOG(GetTickCount);
    DWORD now = original();
    double cur_speed = speed;
    if (cur_speed != last_speed) {
        base_scaled = base_scaled + (DWORD)((now - start) * last_speed);
        start = now;
        last_speed = cur_speed;
    }
    return base_scaled + (DWORD)((now - start) * cur_speed);
}

static void attach() {
    start = GetTickCount();
    base_scaled = start;
    last_speed = speed;
    target_func = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount");
    original = (GetTickCountType)(void*)GetProcAddress(kernelbase, "GetTickCount");
    backup = HookFunction(target_func, HookFunc);
}

static void detach() {
    BackupHook(backup, target_func);
    free(backup);
    backup = NULL;
}

struct HOOK GetTickCountHook = { attach, detach };