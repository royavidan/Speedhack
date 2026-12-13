#include "common.h"

typedef UINT(WINAPI* GetDoubleClickTimeType)(void);

static UINT start = 0;
static GetDoubleClickTimeType original;
static void* target_func;
static void* backup;

static DWORD WINAPI HookFunc(void) {
    double cur_speed = speed;
    LogSpeedChangeIfNeeded(cur_speed);
    return (DWORD)(start * cur_speed);
}

static void attach() {
    start = GetDoubleClickTime();
    target_func = (void*)GetProcAddress(GetModuleHandleA("user32.dll"), "GetDoubleClickTime");
    original = (GetDoubleClickTimeType)(void*)GetProcAddress(kernelbase, "GetDoubleClickTime");
    backup = HookFunction(target_func, HookFunc);
}

static void detach() {
    BackupHook(backup, target_func);
    free(backup);
    backup = NULL;
}

struct HOOK GetDoubleClickTimeHook = { attach, detach };