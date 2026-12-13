#include "common.h"

typedef void(WINAPI* GetSystemTimeType)(LPSYSTEMTIME);

static uint64_t start;
static uint64_t base_scaled;
static double last_speed = 2.0;
static GetSystemTimeType original;
static void* target_func;
static void* backup;

static uint64_t SystemTimeToNumber(LPSYSTEMTIME lpSystemTime) {
    FILETIME file;
    SystemTimeToFileTime(lpSystemTime, &file);
    ULARGE_INTEGER uLarge = { .LowPart = file.dwLowDateTime, .HighPart = file.dwHighDateTime };
    return uLarge.QuadPart;
}

static void NumberToSystemTime(uint64_t num, LPSYSTEMTIME lpSystemTime) {
    ULARGE_INTEGER uLarge = { .QuadPart = num };
    FILETIME file = { .dwLowDateTime = uLarge.LowPart, .dwHighDateTime = uLarge.HighPart };
    FileTimeToSystemTime(&file, lpSystemTime);
}

static void WINAPI HookFunc(LPSYSTEMTIME time) {
    SYSTEMTIME sys;
    original(&sys);
    uint64_t now = SystemTimeToNumber(&sys);
    double cur_speed = speed;
    if (cur_speed != last_speed) {
        LogSpeedChangeIfNeeded(cur_speed);
        base_scaled = base_scaled + (uint64_t)((now - start) * last_speed);
        start = now;
        last_speed = cur_speed;
    }
    NumberToSystemTime(base_scaled + (uint64_t)((now - start) * cur_speed), time);
}

static void attach() {
    target_func = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemTime");
    original = (GetSystemTimeType)(void*)GetProcAddress(kernelbase, "GetSystemTime");
    SYSTEMTIME sys;
    original(&sys);
    uint64_t now = SystemTimeToNumber(&sys);
    start = now;
    base_scaled = (uint64_t)((int64_t)now + (g_persistState ? g_persistState->systime_offset : 0));
    last_speed = speed;
    backup = HookFunction(target_func, HookFunc);
}

static void detach() {
    if (g_persistState && target_func && original) {
        SYSTEMTIME sys;
        original(&sys);
        uint64_t now = SystemTimeToNumber(&sys);
        uint64_t cur_scaled = base_scaled + (uint64_t)((now - start) * speed);
        g_persistState->systime_offset = (int64_t)(cur_scaled - now);
        void* tmp = HookFunction(target_func, g_persistState->thunk_GetSystemTime);
        free(tmp);
    } else {
        BackupHook(backup, target_func);
    }
    free(backup);
    backup = NULL;
}

struct HOOK GetSystemTimeHook = { attach, detach };