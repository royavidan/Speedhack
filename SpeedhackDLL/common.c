#include "common.h"

#if !defined(WIN64) && !defined(_WIN64)

#define JMP_SIZE 5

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