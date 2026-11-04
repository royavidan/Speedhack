#include "common.h"

FILE* logfile;
HMODULE kernelbase;
SPEEDHACK_API volatile double speed = 2.0;

SPEEDHACK_API void __cdecl SetSpeed(double newSpeed) {
    LOG(SetSpeed);
    if (newSpeed >= 0.0) {
        speed = newSpeed;
        LOGLINE_("SetSpeed: speed set to %lf", speed);
    } else {
        LOGLINE_("SetSpeed: ignored negative speed %lf", newSpeed);
    }
}

SPEEDHACK_API double __cdecl ChangeSpeed(double delta) {
    LOG(ChangeSpeed);
    double next = speed + delta;
    if (next < 0.0) {
        next = 0.0;
    }
    speed = next;
    LOGLINE_("ChangeSpeed: speed changed by %lf to %lf", delta, speed);
    return speed;
}

SPEEDHACK_API double __cdecl GetSpeed(void) {
    LOG(GetSpeed);
    double current = speed;
    LOGLINE_("GetSpeed: returning %lf", current);
    return current;
}

SPEEDHACK_API DWORD WINAPI IncreaseSpeed(LPVOID lpParam) {
    (void)lpParam;
    LOG(IncreaseSpeed);
    double updated = ChangeSpeed(0.125);
    return (DWORD)(updated * 1000.0 + 0.5);
}

SPEEDHACK_API DWORD WINAPI DecreaseSpeed(LPVOID lpParam) {
    (void)lpParam;
    LOG(DecreaseSpeed);
    double updated = ChangeSpeed(-0.125);
    return (DWORD)(updated * 1000.0 + 0.5);
}

SPEEDHACK_API DWORD WINAPI RemoteSetSpeed(LPVOID lpParam) {
    LOG(RemoteSetSpeed);
    if (!lpParam) {
        LOGLINE("RemoteSetSpeed: error, lpParam is NULL");
        return 0;
    }
    SetSpeed(*(volatile double*)lpParam);
    return 1;
}

SPEEDHACK_API DWORD WINAPI RemoteChangeSpeed(LPVOID lpParam) {
    LOG(RemoteChangeSpeed);
    if (!lpParam) {
        LOGLINE("RemoteChangeSpeed: error, lpParam is NULL");
        return 0;
    }
    double delta = *(volatile double*)lpParam;
    double updated = ChangeSpeed(delta);
    *(volatile double*)lpParam = updated;
    return 1;
}

SPEEDHACK_API DWORD WINAPI RemoteGetSpeed(LPVOID lpParam) {
    LOG(RemoteGetSpeed);
    double current = GetSpeed();
    if (lpParam) {
        *(volatile double*)lpParam = current;
    }
    return (DWORD)(current * 1000.0 + 0.5);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)hinst;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        kernelbase = LoadLibraryA("kernelbase.dll");
        GetOrInitPersistentState();
#ifndef NDEBUG
        logfile = fopen("speedhack.log", "w");
        LOGLINE("Speedhack DLL attached");
#endif
        GetTickCountHook.attach();
        GetTickCount64Hook.attach();
        GetSystemTimeHook.attach();
        QueryPerformanceCounterHook.attach();
        GetDoubleClickTimeHook.attach();
    } else if (reason == DLL_PROCESS_DETACH) {
        GetTickCountHook.detach();
        GetTickCount64Hook.detach();
        GetSystemTimeHook.detach();
        QueryPerformanceCounterHook.detach();
        GetDoubleClickTimeHook.detach();
#ifndef NDEBUG
        if (logfile) {
            fclose(logfile);
            logfile = NULL;
        }
#endif
        if (kernelbase) {
            FreeLibrary(kernelbase);
            kernelbase = NULL;
        }
    }
    return TRUE;
}
