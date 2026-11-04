#include "common.h"
#include <stdlib.h>
#include <string.h>

#define PERSIST_ENV_VAR "__SPEEDHACK_PERSIST_STATE__"

PersistentState* g_persistState = NULL;

#if defined(__GNUC__) && !defined(__clang__)
#define STUB_ATTR __attribute__((noinline, optimize("O2")))
#else
#define STUB_ATTR __attribute__((noinline))
#endif

static STUB_ATTR DWORD WINAPI Stub_GetTickCount(PersistentState* s) {
    return s->orig_GetTickCount() + s->tick_offset;
}

static STUB_ATTR ULONGLONG WINAPI Stub_GetTickCount64(PersistentState* s) {
    return s->orig_GetTickCount64() + s->tick64_offset;
}

static STUB_ATTR BOOL WINAPI Stub_QueryPerformanceCounter(PersistentState* s, PLARGE_INTEGER lpTime) {
    if (!s->orig_QueryPerformanceCounter(lpTime)) return 0;
    lpTime->QuadPart += s->qpc_offset;
    return 1;
}

static STUB_ATTR void WINAPI Stub_GetSystemTime(PersistentState* s, LPSYSTEMTIME lpSysTime) {
    SYSTEMTIME sys;
    FILETIME ft;
    ULARGE_INTEGER uli;
    s->orig_GetSystemTime(&sys);
    s->fn_SystemTimeToFileTime(&sys, &ft);
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    uli.QuadPart += (ULONGLONG)s->systime_offset;
    ft.dwLowDateTime = uli.LowPart;
    ft.dwHighDateTime = uli.HighPart;
    s->fn_FileTimeToSystemTime(&ft, lpSysTime);
}

static STUB_ATTR void WINAPI Stub_PaddingGuard(void) {
    __asm__ __volatile__(
        ".rept 256\n\t"
        "nop\n\t"
        ".endr\n\t"
    );
}

#if !defined(WIN64) && !defined(_WIN64)

#define JMP_SIZE 5

static void BuildThunk(uint8_t* thunk, PersistentState* state, void* codeAddr) {
    /*
     * 58                   pop eax
     * 68 xx xx xx xx       push state
     * 50                   push eax
     * B8 yy yy yy yy       mov eax, codeAddr
     * FF E0                jmp eax
     */
    uint32_t stateAddr = (uint32_t)(uintptr_t)state;
    uint32_t fnAddr = (uint32_t)(uintptr_t)codeAddr;
    thunk[0] = 0x58;
    thunk[1] = 0x68;
    memcpy(thunk + 2, &stateAddr, 4);
    thunk[6] = 0x50;
    thunk[7] = 0xB8;
    memcpy(thunk + 8, &fnAddr, 4);
    thunk[12] = 0xFF;
    thunk[13] = 0xE0;
}

void* HookFunction(void* target, void* hook) {
    void* backup = (void*)malloc(JMP_SIZE);
    if (!backup) {
        return NULL;
    }
    memcpy(backup, target, JMP_SIZE);

    DWORD oldProtect;
    uint8_t jmp[JMP_SIZE] = { 0xE9 };
    int32_t relAddr = (int32_t)(uintptr_t)hook - (int32_t)(uintptr_t)target - JMP_SIZE;
    memcpy(jmp + 1, &relAddr, sizeof relAddr);

    if (!VirtualProtect(target, JMP_SIZE, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        MessageBoxA(NULL, "Failed to hook function", "Error", MB_OK);
    }
    memcpy(target, jmp, JMP_SIZE);
    VirtualProtect(target, JMP_SIZE, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), target, JMP_SIZE);
    return backup;
}

#else

#define JMP_SIZE 12

static void BuildThunk(uint8_t* thunk, PersistentState* state, void* codeAddr) {
    /*
     * 48 89 CA                         mov rdx, rcx
     * 48 B9 xx xx xx xx xx xx xx xx    mov rcx, state
     * 48 B8 yy yy yy yy yy yy yy yy    mov rax, codeAddr
     * FF E0                            jmp rax
     */
    uint64_t stateAddr = (uint64_t)(uintptr_t)state;
    uint64_t fnAddr = (uint64_t)(uintptr_t)codeAddr;
    thunk[0] = 0x48;
    thunk[1] = 0x89;
    thunk[2] = 0xCA;
    thunk[3] = 0x48;
    thunk[4] = 0xB9;
    memcpy(thunk + 5, &stateAddr, 8);
    thunk[13] = 0x48;
    thunk[14] = 0xB8;
    memcpy(thunk + 15, &fnAddr, 8);
    thunk[23] = 0xFF;
    thunk[24] = 0xE0;
}

void* HookFunction(void* target, void* hook) {
    void* backup = (void*)malloc(JMP_SIZE);
    if (!backup) {
        return NULL;
    }
    memcpy(backup, target, JMP_SIZE);

    DWORD oldProtect;
    uint8_t jmp[JMP_SIZE] = { 0x48, 0xB8 };
    *(uint64_t*)(jmp + 2) = (uint64_t)(uintptr_t)hook;
    jmp[10] = 0xFF;
    jmp[11] = 0xE0;

    if (!VirtualProtect(target, JMP_SIZE, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        MessageBoxA(NULL, "Failed to hook function", "Error", MB_OK);
    }
    memcpy(target, jmp, JMP_SIZE);
    VirtualProtect(target, JMP_SIZE, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), target, JMP_SIZE);
    return backup;
}

#endif

void BackupHook(void* backup, void* target) {
    if (!backup || !target) return;
    DWORD oldProtect;
    if (!VirtualProtect(target, JMP_SIZE, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        MessageBoxA(NULL, "Failed to backup hook function", "Error", MB_OK);
    }
    memcpy(target, backup, JMP_SIZE);
    VirtualProtect(target, JMP_SIZE, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), target, JMP_SIZE);
}

PersistentState* GetOrInitPersistentState(void) {
    if (g_persistState) {
        return g_persistState;
    }

    /* Keep reference to Stub_PaddingGuard so the compiler does not strip it */
    (void)Stub_PaddingGuard;

    DWORD curPid = GetCurrentProcessId();
    char envName[64] = { 0 };
    snprintf(envName, sizeof(envName), "%s_%lu_%u", PERSIST_ENV_VAR, (unsigned long)curPid, (unsigned int)sizeof(void*));

    char envBuf[64] = { 0 };
    DWORD len = GetEnvironmentVariableA(envName, envBuf, sizeof(envBuf));
    if (len > 0 && len < sizeof(envBuf)) {
        uintptr_t addr = (uintptr_t)strtoull(envBuf, NULL, 16);
        if (addr != 0) {
            MEMORY_BASIC_INFORMATION mbi;
            if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) == sizeof(mbi) &&
                mbi.State == MEM_COMMIT &&
                (mbi.Protect & (PAGE_EXECUTE_READWRITE | PAGE_READWRITE))) {
                PersistentState* candidate = (PersistentState*)addr;
                if (candidate->magic == PERSIST_STATE_MAGIC &&
                    candidate->pid == curPid &&
                    candidate->ptrSize == (DWORD)sizeof(void*)) {
                    g_persistState = candidate;
                    return g_persistState;
                }
            }
        }
    }

    PersistentState* state = (PersistentState*)VirtualAlloc(
        NULL,
        sizeof(PersistentState),
        MEM_COMMIT | MEM_RESERVE,
        PAGE_EXECUTE_READWRITE
    );
    if (!state) {
        return NULL;
    }
    memset(state, 0, sizeof(PersistentState));
    state->magic = PERSIST_STATE_MAGIC;
    state->pid = curPid;
    state->ptrSize = (DWORD)sizeof(void*);

    HMODULE hKbase = GetModuleHandleA("kernelbase.dll");
    if (!hKbase) {
        hKbase = kernelbase;
    }
    HMODULE hK32 = GetModuleHandleA("kernel32.dll");

    state->orig_GetTickCount = (FnGetTickCount)(void*)GetProcAddress(hKbase, "GetTickCount");
    state->orig_GetTickCount64 = (FnGetTickCount64)(void*)GetProcAddress(hKbase, "GetTickCount64");
    state->orig_QueryPerformanceCounter = (FnQueryPerformanceCounter)(void*)GetProcAddress(hKbase, "QueryPerformanceCounter");
    state->orig_GetSystemTime = (FnGetSystemTime)(void*)GetProcAddress(hKbase, "GetSystemTime");

    state->fn_SystemTimeToFileTime = (FnSystemTimeToFileTime)(void*)GetProcAddress(hKbase, "SystemTimeToFileTime");
    if (!state->fn_SystemTimeToFileTime && hK32) {
        state->fn_SystemTimeToFileTime = (FnSystemTimeToFileTime)(void*)GetProcAddress(hK32, "SystemTimeToFileTime");
    }
    state->fn_FileTimeToSystemTime = (FnFileTimeToSystemTime)(void*)GetProcAddress(hKbase, "FileTimeToSystemTime");
    if (!state->fn_FileTimeToSystemTime && hK32) {
        state->fn_FileTimeToSystemTime = (FnFileTimeToSystemTime)(void*)GetProcAddress(hK32, "FileTimeToSystemTime");
    }

    memcpy(state->code_GetTickCount, (const void*)(uintptr_t)Stub_GetTickCount, sizeof(state->code_GetTickCount));
    memcpy(state->code_GetTickCount64, (const void*)(uintptr_t)Stub_GetTickCount64, sizeof(state->code_GetTickCount64));
    memcpy(state->code_QueryPerformanceCounter, (const void*)(uintptr_t)Stub_QueryPerformanceCounter, sizeof(state->code_QueryPerformanceCounter));
    memcpy(state->code_GetSystemTime, (const void*)(uintptr_t)Stub_GetSystemTime, sizeof(state->code_GetSystemTime));

    BuildThunk(state->thunk_GetTickCount, state, state->code_GetTickCount);
    BuildThunk(state->thunk_GetTickCount64, state, state->code_GetTickCount64);
    BuildThunk(state->thunk_QueryPerformanceCounter, state, state->code_QueryPerformanceCounter);
    BuildThunk(state->thunk_GetSystemTime, state, state->code_GetSystemTime);

    FlushInstructionCache(GetCurrentProcess(), state, sizeof(PersistentState));

    snprintf(envBuf, sizeof(envBuf), "%p", (void*)state);
    SetEnvironmentVariableA(envName, envBuf);

    g_persistState = state;
    return state;
}