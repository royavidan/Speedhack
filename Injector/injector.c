#include "injector.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NDEBUG
#define DEBUG_SUFFIX ""
#else
#define DEBUG_SUFFIX "-debug"
#endif

#if defined(WIN64) || defined(_WIN64)
#define DLL_FILENAME "speedhack64" DEBUG_SUFFIX ".dll"
#define IS_64BIT_INJECTOR 1
#else
#define DLL_FILENAME "speedhack32" DEBUG_SUFFIX ".dll"
#define IS_64BIT_INJECTOR 0
#endif

static BOOL FileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL ResolveDllPath(char* outFullPath, size_t maxLen) {
    char exePath[MAX_PATH] = { 0 };
    char exeDir[MAX_PATH] = { 0 };
    char candidate[MAX_PATH * 2] = { 0 };

    if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0) {
        memcpy(exeDir, exePath, MAX_PATH);
        exeDir[MAX_PATH - 1] = '\0';
        char* lastSlash = strrchr(exeDir, '\\');
        if (!lastSlash) lastSlash = strrchr(exeDir, '/');
        if (lastSlash) *lastSlash = '\0';

        /* Check <exeDir>\..\SpeedhackDLL\<DLL_FILENAME> */
        snprintf(candidate, sizeof(candidate), "%s\\..\\SpeedhackDLL\\%s", exeDir, DLL_FILENAME);
        if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outFullPath, NULL) > 0) {
            return TRUE;
        }

        /* Check <exeDir>\<DLL_FILENAME> */
        snprintf(candidate, sizeof(candidate), "%s\\%s", exeDir, DLL_FILENAME);
        if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outFullPath, NULL) > 0) {
            return TRUE;
        }
    }

    /* Check relative to CWD */
    const char* relCandidates[] = {
        "SpeedhackDLL\\" DLL_FILENAME,
        "..\\SpeedhackDLL\\" DLL_FILENAME,
        DLL_FILENAME
    };
    for (size_t i = 0; i < sizeof(relCandidates) / sizeof(relCandidates[0]); ++i) {
        if (FileExists(relCandidates[i]) && GetFullPathNameA(relCandidates[i], (DWORD)maxLen, outFullPath, NULL) > 0) {
            return TRUE;
        }
    }

    return FALSE;
}

static BOOL CheckTargetArchitecture(HANDLE hProcess) {
    BOOL isTargetWow64 = FALSE;
    if (!IsWow64Process(hProcess, &isTargetWow64)) {
        return TRUE; /* Proceed if query unsupported */
    }

    /* Check if running on 64-bit OS */
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    BOOL is64BitOS = (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
                      si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64);

    if (is64BitOS) {
        BOOL isTarget64 = !isTargetWow64;
        return (isTarget64 == (IS_64BIT_INJECTOR != 0));
    } else {
        return (IS_64BIT_INJECTOR == 0);
    }
}

static DWORD InjectDll(HANDLE hProcess) {
    char dllPath[MAX_PATH] = { 0 };
    if (!ResolveDllPath(dllPath, sizeof(dllPath))) {
        return INJ_ERR_DLL_NOT_FOUND;
    }

    size_t pathLen = strlen(dllPath) + 1;
    LPVOID remoteBuf = VirtualAllocEx(hProcess, NULL, pathLen, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteBuf) {
        return INJ_ERR_VIRTUAL_ALLOC;
    }

    if (!WriteProcessMemory(hProcess, remoteBuf, dllPath, pathLen, NULL)) {
        VirtualFreeEx(hProcess, remoteBuf, 0, MEM_RELEASE);
        return INJ_ERR_WRITE_MEMORY;
    }

    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPTHREAD_START_ROUTINE pLoadLibraryA = hKernel32
        ? (LPTHREAD_START_ROUTINE)(uintptr_t)GetProcAddress(hKernel32, "LoadLibraryA")
        : NULL;
    if (!pLoadLibraryA) {
        VirtualFreeEx(hProcess, remoteBuf, 0, MEM_RELEASE);
        return INJ_ERR_GET_PROC;
    }

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, pLoadLibraryA, remoteBuf, 0, NULL);
    if (!hThread) {
        VirtualFreeEx(hProcess, remoteBuf, 0, MEM_RELEASE);
        return INJ_ERR_CREATE_THREAD;
    }

    DWORD waitRes = WaitForSingleObject(hThread, 10000);
    DWORD exitCode = 0;
    BOOL gotCode = (waitRes == WAIT_OBJECT_0) && GetExitCodeThread(hThread, &exitCode);

    CloseHandle(hThread);
    VirtualFreeEx(hProcess, remoteBuf, 0, MEM_RELEASE);

    if (!gotCode) {
        return INJ_ERR_WAIT_THREAD;
    }
    if (exitCode == 0 || !IS_VALID_INJECT_HANDLE(exitCode)) {
        return INJ_ERR_REMOTE_FAILED;
    }

    return exitCode;
}

static DWORD EjectDll(HANDLE hProcess, uintptr_t moduleHandle) {
    if (!IS_VALID_INJECT_HANDLE((DWORD)moduleHandle)) {
        return INJ_ERR_ARGS;
    }

    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPTHREAD_START_ROUTINE pFreeLibrary = hKernel32
        ? (LPTHREAD_START_ROUTINE)(uintptr_t)GetProcAddress(hKernel32, "FreeLibrary")
        : NULL;
    if (!pFreeLibrary) {
        return INJ_ERR_GET_PROC;
    }

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, pFreeLibrary, (LPVOID)moduleHandle, 0, NULL);
    if (!hThread) {
        return INJ_ERR_CREATE_THREAD;
    }

    DWORD waitRes = WaitForSingleObject(hThread, 10000);
    DWORD exitCode = 0;
    BOOL gotCode = (waitRes == WAIT_OBJECT_0) && GetExitCodeThread(hThread, &exitCode);

    CloseHandle(hThread);

    if (!gotCode) {
        return INJ_ERR_WAIT_THREAD;
    }
    if (exitCode == 0) {
        return INJ_ERR_REMOTE_FAILED;
    }

    return INJ_SUCCESS_FREE;
}

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 3) {
        return INJ_ERR_ARGS;
    }

    char* endPid = NULL;
    unsigned long pid = strtoul(argv[1], &endPid, 0);
    if (endPid == argv[1] || *endPid != '\0' || pid == 0) {
        return INJ_ERR_ARGS;
    }

    DWORD desiredAccess = PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                          PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ;
    HANDLE hProcess = OpenProcess(desiredAccess, FALSE, (DWORD)pid);
    if (!hProcess) {
        return INJ_ERR_OPEN_PROCESS;
    }

    if (!CheckTargetArchitecture(hProcess)) {
        CloseHandle(hProcess);
        return INJ_ERR_ARCH_MISMATCH;
    }

    DWORD result;
    if (argc == 2) {
        result = InjectDll(hProcess);
    } else {
        char* endHandle = NULL;
        unsigned long long hModVal = strtoull(argv[2], &endHandle, 0);
        if (endHandle == argv[2] || *endHandle != '\0' || hModVal == 0) {
            CloseHandle(hProcess);
            return INJ_ERR_ARGS;
        }
        result = EjectDll(hProcess, (uintptr_t)hModVal);
    }

    CloseHandle(hProcess);
    return (int)result;
}
