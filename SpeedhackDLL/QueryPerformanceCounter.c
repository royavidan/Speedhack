#include "common.h"

typedef BOOL(WINAPI* QueryPerformanceCounterType)(PLARGE_INTEGER);

static LARGE_INTEGER start = { .QuadPart = 0 };
static LONGLONG base_scaled = 0;
static double last_speed = 2.0;
static QueryPerformanceCounterType original;
static void* target_func;
static void* backup;

static BOOL WINAPI HookFunc(PLARGE_INTEGER time) {
    LOG(QueryPerformanceCounter);
    LARGE_INTEGER now;
    if (!original(&now)) return 0;
    double cur_speed = speed;
    if (cur_speed != last_speed) {
        base_scaled = base_scaled + (LONGLONG)((now.QuadPart - start.QuadPart) * last_speed);
        start.QuadPart = now.QuadPart;
        last_speed = cur_speed;
    }
    time->QuadPart = base_scaled + (LONGLONG)((now.QuadPart - start.QuadPart) * cur_speed);
    return 1;
}

static void attach() {
    QueryPerformanceCounter(&start);
    base_scaled = start.QuadPart;
    last_speed = speed;
    target_func = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryPerformanceCounter");
    original = (QueryPerformanceCounterType)(void*)GetProcAddress(kernelbase, "QueryPerformanceCounter");
    backup = HookFunction(target_func, HookFunc);
}

static void detach() {
    BackupHook(backup, target_func);
    free(backup);
    backup = NULL;
}

struct HOOK QueryPerformanceCounterHook = { attach, detach };