#include "common.h"

#ifndef DEFAULT_SPEED_STEP
#define DEFAULT_SPEED_STEP 0.25
#endif

FILE* logfile;
HMODULE kernelbase;
SPEEDHACK_API volatile double speed = 2.0;
static volatile double g_lastLoggedSpeed = 2.0;

void LogSpeedChangeIfNeeded(double curSpeed) {
#ifndef NDEBUG
    if (curSpeed != g_lastLoggedSpeed) {
        double prevSpeed = g_lastLoggedSpeed;
        g_lastLoggedSpeed = curSpeed;
        LOGLINE_("Speed changed externally from %lf to %lf", prevSpeed, curSpeed);
    }
#else
    (void)curSpeed;
#endif
}

SPEEDHACK_API void __cdecl SetSpeed(double newSpeed) {
    LOG(SetSpeed);
    if (newSpeed >= 0.0) {
        double prev = speed;
        (void)prev;
        g_lastLoggedSpeed = newSpeed;
        speed = newSpeed;
        LOGLINE_("SetSpeed: speed changed from %lf to %lf", prev, speed);
    } else {
        LOGLINE_("SetSpeed: ignored negative speed %lf", newSpeed);
    }
}

SPEEDHACK_API double __cdecl ChangeSpeed(double delta) {
    LOG(ChangeSpeed);
    double prev = speed;
    double next = prev + delta;
    if (next < 0.0) {
        next = 0.0;
    }
    g_lastLoggedSpeed = next;
    speed = next;
    LOGLINE_("ChangeSpeed: speed changed by %lf from %lf to %lf", delta, prev, speed);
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
    double updated = ChangeSpeed(DEFAULT_SPEED_STEP);
    return (DWORD)(updated * 1000.0 + 0.5);
}

SPEEDHACK_API DWORD WINAPI DecreaseSpeed(LPVOID lpParam) {
    (void)lpParam;
    LOG(DecreaseSpeed);
    double updated = ChangeSpeed(-DEFAULT_SPEED_STEP);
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
        g_lastLoggedSpeed = speed;
#ifndef NDEBUG
        logfile = fopen("speedhack.log", "w");
        LOGLINE_("Speedhack DLL attached (speed=%lf)", speed);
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
