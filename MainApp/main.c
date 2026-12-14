#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hashmap.h"
#include "overlay.h"
#include "notify_icon.h"
#include "agy_helper.h"
#include "config.h"
#include "../Injector/injector.h"

#ifdef NDEBUG
#define DEBUG_SUFFIX ""
#define LOG_INFO(...) ((void)0)
#define LOG_ERR(...)  ((void)0)
#else
#define DEBUG_SUFFIX "-debug"
#define LOG_INFO(...) do { fprintf(stdout, "[INFO]  "); fprintf(stdout, __VA_ARGS__); fprintf(stdout, "\n"); fflush(stdout); } while (0)
#define LOG_ERR(...)  do { fprintf(stderr, "[ERROR] "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fflush(stderr); } while (0)
#endif

#define HOTKEY_F20_ID 1
#define HOTKEY_F21_ID 2
#define HOTKEY_F22_ID 3
#define HOTKEY_F19_ID 4

#define POLL_TIMER_ID 2001
#define POLL_INTERVAL_MS 25
#define DEBOUNCE_MS 180

#ifndef DEFAULT_SPEED_STEP
#define DEFAULT_SPEED_STEP 0.25
#endif

static ProcessHashMap g_processMap;
static AppConfig g_config;
static BOOL g_cleanedUp = FALSE;
static DWORD g_lastKeyTick[4] = { 0, 0, 0, 0 }; /* 0: Toggle, 1: SpeedUp, 2: SpeedDown, 3: AGY */
static BOOL g_wasKeyDown[4] = { FALSE, FALSE, FALSE, FALSE };
static double g_speedStep = DEFAULT_SPEED_STEP;

static BOOL FileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL ResolveComponentFile(const char* subDir, const char* fileName, char* outPath, size_t maxLen) {
    char exePath[MAX_PATH] = { 0 };
    char exeDir[MAX_PATH] = { 0 };
    char candidate[MAX_PATH * 2] = { 0 };

    if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0) {
        memcpy(exeDir, exePath, MAX_PATH);
        exeDir[MAX_PATH - 1] = '\0';
        char* lastSlash = strrchr(exeDir, '\\');
        if (!lastSlash) lastSlash = strrchr(exeDir, '/');
        if (lastSlash) *lastSlash = '\0';

        snprintf(candidate, sizeof(candidate), "%s\\..\\%s\\%s", exeDir, subDir, fileName);
        if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
            return TRUE;
        }

        snprintf(candidate, sizeof(candidate), "%s\\%s\\%s", exeDir, subDir, fileName);
        if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
            return TRUE;
        }

        snprintf(candidate, sizeof(candidate), "%s\\%s", exeDir, fileName);
        if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
            return TRUE;
        }
    }

    snprintf(candidate, sizeof(candidate), "%s\\%s", subDir, fileName);
    if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
        return TRUE;
    }

    snprintf(candidate, sizeof(candidate), "..\\%s\\%s", subDir, fileName);
    if (FileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
        return TRUE;
    }

    if (FileExists(fileName) && GetFullPathNameA(fileName, (DWORD)maxLen, outPath, NULL) > 0) {
        return TRUE;
    }

    return FALSE;
}

static DWORD RvaToFileOffset(PIMAGE_NT_HEADERS ntHeaders, DWORD rva) {
    PIMAGE_SECTION_HEADER section = IMAGE_FIRST_SECTION(ntHeaders);
    WORD numSections = ntHeaders->FileHeader.NumberOfSections;
    for (WORD i = 0; i < numSections; ++i, ++section) {
        DWORD secStart = section->VirtualAddress;
        DWORD secSize = section->Misc.VirtualSize ? section->Misc.VirtualSize : section->SizeOfRawData;
        if (rva >= secStart && rva < secStart + secSize) {
            return (rva - secStart) + section->PointerToRawData;
        }
    }
    return 0;
}

/*
 * Parses the PE Export Directory of either speedhack32.dll (PE32) or speedhack64.dll (PE32+)
 * to obtain the Relative Virtual Address (RVA) of an exported function.
 */
static DWORD GetDllExportRva(BOOL is64Bit, const char* funcName) {
    const char* dllName = is64Bit ? ("speedhack64" DEBUG_SUFFIX ".dll") : ("speedhack32" DEBUG_SUFFIX ".dll");
    char dllPath[MAX_PATH] = { 0 };
    if (!ResolveComponentFile("SpeedhackDLL", dllName, dllPath, sizeof(dllPath))) {
        LOG_ERR("Failed to locate DLL file: %s", dllName);
        return 0;
    }

    HANDLE hFile = CreateFileA(dllPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        LOG_ERR("Failed to open DLL file: %s (err=%lu)", dllPath, (unsigned long)GetLastError());
        return 0;
    }

    DWORD fileSize = GetFileSize(hFile, NULL);
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(IMAGE_DOS_HEADER)) {
        LOG_ERR("Invalid file size for DLL: %s", dllPath);
        CloseHandle(hFile);
        return 0;
    }

    BYTE* buffer = (BYTE*)malloc(fileSize);
    if (!buffer) {
        LOG_ERR("Out of memory reading DLL: %s", dllPath);
        CloseHandle(hFile);
        return 0;
    }

    DWORD bytesRead = 0;
    if (!ReadFile(hFile, buffer, fileSize, &bytesRead, NULL) || bytesRead != fileSize) {
        LOG_ERR("Failed to read DLL contents: %s", dllPath);
        free(buffer);
        CloseHandle(hFile);
        return 0;
    }
    CloseHandle(hFile);

    PIMAGE_DOS_HEADER dosHeader = (PIMAGE_DOS_HEADER)buffer;
    if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
        LOG_ERR("Invalid DOS header in DLL: %s", dllPath);
        free(buffer);
        return 0;
    }

    PIMAGE_NT_HEADERS ntHeaders = (PIMAGE_NT_HEADERS)(buffer + dosHeader->e_lfanew);
    if (ntHeaders->Signature != IMAGE_NT_SIGNATURE) {
        LOG_ERR("Invalid NT header in DLL: %s", dllPath);
        free(buffer);
        return 0;
    }

    DWORD exportDirRva = 0;
    if (ntHeaders->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        PIMAGE_NT_HEADERS64 nt64 = (PIMAGE_NT_HEADERS64)ntHeaders;
        exportDirRva = nt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    } else if (ntHeaders->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        PIMAGE_NT_HEADERS32 nt32 = (PIMAGE_NT_HEADERS32)ntHeaders;
        exportDirRva = nt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    }

    if (exportDirRva == 0) {
        LOG_ERR("No export directory found in DLL: %s", dllPath);
        free(buffer);
        return 0;
    }

    DWORD exportDirOffset = RvaToFileOffset(ntHeaders, exportDirRva);
    if (exportDirOffset == 0 || exportDirOffset + sizeof(IMAGE_EXPORT_DIRECTORY) > fileSize) {
        LOG_ERR("Invalid export directory offset in DLL: %s", dllPath);
        free(buffer);
        return 0;
    }

    PIMAGE_EXPORT_DIRECTORY exportDir = (PIMAGE_EXPORT_DIRECTORY)(buffer + exportDirOffset);
    DWORD namesOffset = RvaToFileOffset(ntHeaders, exportDir->AddressOfNames);
    DWORD ordinalsOffset = RvaToFileOffset(ntHeaders, exportDir->AddressOfNameOrdinals);
    DWORD funcsOffset = RvaToFileOffset(ntHeaders, exportDir->AddressOfFunctions);

    if (!namesOffset || !ordinalsOffset || !funcsOffset) {
        LOG_ERR("Invalid export table pointers in DLL: %s", dllPath);
        free(buffer);
        return 0;
    }

    DWORD* nameRvas = (DWORD*)(buffer + namesOffset);
    WORD* ordinals = (WORD*)(buffer + ordinalsOffset);
    DWORD* funcRvas = (DWORD*)(buffer + funcsOffset);

    DWORD foundRva = 0;
    for (DWORD i = 0; i < exportDir->NumberOfNames; ++i) {
        DWORD nameOffset = RvaToFileOffset(ntHeaders, nameRvas[i]);
        if (nameOffset && nameOffset < fileSize) {
            const char* name = (const char*)(buffer + nameOffset);
            if (strcmp(name, funcName) == 0) {
                WORD ordIndex = ordinals[i];
                if (ordIndex < exportDir->NumberOfFunctions) {
                    foundRva = funcRvas[ordIndex];
                    break;
                }
            }
        }
    }

    free(buffer);
    if (foundRva == 0) {
        LOG_ERR("Export '%s' not found in %s", funcName, dllPath);
    } else {
        LOG_INFO("Resolved export '%s' in %s -> RVA 0x%lX", funcName, dllName, (unsigned long)foundRva);
    }
    return foundRva;
}

static BOOL IsProcessAlive(DWORD pid) {
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    }
    if (!hProc) {
        return FALSE;
    }
    DWORD exitCode = 0;
    BOOL alive = GetExitCodeProcess(hProc, &exitCode) && (exitCode == STILL_ACTIVE);
    CloseHandle(hProc);
    return alive;
}

static BOOL IsTargetProcess64Bit(DWORD pid, BOOL* outIs64Bit) {
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    }
    if (!hProc) {
        LOG_ERR("OpenProcess failed for PID %lu while checking architecture (err=%lu)",
                (unsigned long)pid, (unsigned long)GetLastError());
        return FALSE;
    }

    BOOL isWow64 = FALSE;
    if (!IsWow64Process(hProc, &isWow64)) {
        LOG_ERR("IsWow64Process failed for PID %lu (err=%lu)",
                (unsigned long)pid, (unsigned long)GetLastError());
        CloseHandle(hProc);
        return FALSE;
    }
    CloseHandle(hProc);

    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    BOOL is64BitOS = (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
                      si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64);

    *outIs64Bit = is64BitOS ? (!isWow64) : FALSE;
    LOG_INFO("Target PID %lu detected as %s process", (unsigned long)pid, *outIs64Bit ? "64-bit" : "32-bit");
    return TRUE;
}

static BOOL RunInjector(BOOL is64Bit, DWORD pid, DWORD hModuleToFree, DWORD* outExitCode) {
    const char* injExe = is64Bit ? ("injector64" DEBUG_SUFFIX ".exe") : ("injector32" DEBUG_SUFFIX ".exe");
    char injPath[MAX_PATH] = { 0 };
    if (!ResolveComponentFile("Injector", injExe, injPath, sizeof(injPath))) {
        LOG_ERR("Failed to find injector binary: %s", injExe);
        return FALSE;
    }

    char cmdLine[MAX_PATH + 128] = { 0 };
    if (hModuleToFree == 0) {
        snprintf(cmdLine, sizeof(cmdLine), "\"%s\" %lu", injPath, (unsigned long)pid);
    } else {
        snprintf(cmdLine, sizeof(cmdLine), "\"%s\" %lu 0x%lX", injPath, (unsigned long)pid, (unsigned long)hModuleToFree);
    }

    LOG_INFO("Running injector command: %s", cmdLine);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);

    if (!CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        LOG_ERR("CreateProcessA failed for injector (err=%lu)", (unsigned long)GetLastError());
        return FALSE;
    }

    WaitForSingleObject(pi.hProcess, 10000);
    DWORD exitCode = INJ_ERR_WAIT_THREAD;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    LOG_INFO("Injector exited with code: 0x%lX (%lu)", (unsigned long)exitCode, (unsigned long)exitCode);

    if (outExitCode) {
        *outExitCode = exitCode;
    }
    return TRUE;
}

/*
 * Calls the exported speed modification function in the injected SpeedhackDLL
 * inside the target process using CreateRemoteThread, and retrieves the updated speed.
 */
static BOOL ModifyRemoteSpeed(DWORD pid, DWORD hModule, BOOL is64Bit, double delta, double* outNewSpeed) {
    DWORD rvaChange = GetDllExportRva(is64Bit, "RemoteChangeSpeed");
    if (rvaChange == 0) {
        return FALSE;
    }

    DWORD desiredAccess = PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                          PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ;
    HANDLE hProcess = OpenProcess(desiredAccess, FALSE, pid);
    if (!hProcess) {
        LOG_ERR("OpenProcess failed for PID %lu in ModifyRemoteSpeed (err=%lu)",
                (unsigned long)pid, (unsigned long)GetLastError());
        return FALSE;
    }

    LPVOID remoteDouble = VirtualAllocEx(hProcess, NULL, sizeof(double), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteDouble) {
        LOG_ERR("VirtualAllocEx failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        CloseHandle(hProcess);
        return FALSE;
    }

    if (!WriteProcessMemory(hProcess, remoteDouble, &delta, sizeof(double), NULL)) {
        LOG_ERR("WriteProcessMemory failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return FALSE;
    }

    LPTHREAD_START_ROUTINE remoteFunc = (LPTHREAD_START_ROUTINE)((uintptr_t)hModule + (uintptr_t)rvaChange);
    LOG_INFO("Calling RemoteChangeSpeed at %p (delta=%+.3f) in PID %lu", (void*)remoteFunc, delta, (unsigned long)pid);

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, remoteFunc, remoteDouble, 0, NULL);
    if (!hThread) {
        LOG_ERR("CreateRemoteThread failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return FALSE;
    }

    DWORD waitRes = WaitForSingleObject(hThread, 5000);
    DWORD threadExit = 0;
    BOOL ok = (waitRes == WAIT_OBJECT_0) && GetExitCodeThread(hThread, &threadExit) && (threadExit != 0);

    double updatedSpeed = 0.0;
    if (ok) {
        if (!ReadProcessMemory(hProcess, remoteDouble, &updatedSpeed, sizeof(double), NULL)) {
            LOG_ERR("ReadProcessMemory failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
            ok = FALSE;
        }
    } else {
        LOG_ERR("RemoteChangeSpeed thread failed or timed out in PID %lu (waitRes=%lu, exitCode=%lu)",
                (unsigned long)pid, (unsigned long)waitRes, (unsigned long)threadExit);
    }

    CloseHandle(hThread);
    VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
    CloseHandle(hProcess);

    if (ok) {
        LOG_INFO("PID %lu speed updated to %.3fx", (unsigned long)pid, updatedSpeed);
        if (outNewSpeed) {
            *outNewSpeed = updatedSpeed;
        }
    }
    return ok;
}

/*
 * Calls RemoteSetSpeed in the injected SpeedhackDLL to apply the configured initial speed.
 */
static BOOL SetRemoteSpeed(DWORD pid, DWORD hModule, BOOL is64Bit, double targetSpeed) {
    DWORD rvaSet = GetDllExportRva(is64Bit, "RemoteSetSpeed");
    if (rvaSet == 0) {
        return FALSE;
    }

    DWORD desiredAccess = PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                          PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ;
    HANDLE hProcess = OpenProcess(desiredAccess, FALSE, pid);
    if (!hProcess) {
        LOG_ERR("OpenProcess failed for PID %lu in SetRemoteSpeed (err=%lu)",
                (unsigned long)pid, (unsigned long)GetLastError());
        return FALSE;
    }

    LPVOID remoteDouble = VirtualAllocEx(hProcess, NULL, sizeof(double), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteDouble) {
        LOG_ERR("VirtualAllocEx failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        CloseHandle(hProcess);
        return FALSE;
    }

    if (!WriteProcessMemory(hProcess, remoteDouble, &targetSpeed, sizeof(double), NULL)) {
        LOG_ERR("WriteProcessMemory failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return FALSE;
    }

    LPTHREAD_START_ROUTINE remoteFunc = (LPTHREAD_START_ROUTINE)((uintptr_t)hModule + (uintptr_t)rvaSet);
    LOG_INFO("Calling RemoteSetSpeed at %p (speed=%.3f) in PID %lu", (void*)remoteFunc, targetSpeed, (unsigned long)pid);

    HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, remoteFunc, remoteDouble, 0, NULL);
    if (!hThread) {
        LOG_ERR("CreateRemoteThread failed in PID %lu (err=%lu)", (unsigned long)pid, (unsigned long)GetLastError());
        VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return FALSE;
    }

    DWORD waitRes = WaitForSingleObject(hThread, 5000);
    DWORD threadExit = 0;
    BOOL ok = (waitRes == WAIT_OBJECT_0) && GetExitCodeThread(hThread, &threadExit) && (threadExit != 0);

    CloseHandle(hThread);
    VirtualFreeEx(hProcess, remoteDouble, 0, MEM_RELEASE);
    CloseHandle(hProcess);

    if (!ok) {
        LOG_ERR("RemoteSetSpeed thread failed or timed out in PID %lu (waitRes=%lu, exitCode=%lu)",
                (unsigned long)pid, (unsigned long)waitRes, (unsigned long)threadExit);
    }
    return ok;
}

static BOOL GetForegroundTargetPid(DWORD* outPid) {
    HWND fgWnd = GetForegroundWindow();
    if (!fgWnd) {
        LOG_ERR("GetForegroundWindow returned NULL");
        return FALSE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fgWnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        LOG_ERR("Invalid or self foreground PID (%lu)", (unsigned long)pid);
        return FALSE;
    }
    *outPid = pid;
    return TRUE;
}

static void HandleToggleInject(void) {
    LOG_INFO("%s pressed: toggling injection for foreground window", g_config.keyToggleInject.label);
    DWORD pid = 0;
    if (!GetForegroundTargetPid(&pid)) {
        OverlayShowAlert("Error: No active target window", TRUE);
        return;
    }

    HashEntry* existing = HashMapGet(&g_processMap, pid);
    if (existing && !IsProcessAlive(pid)) {
        LOG_INFO("Removing stale hash map entry for terminated PID %lu", (unsigned long)pid);
        HashMapRemove(&g_processMap, pid);
        existing = NULL;
    }

    char msg[128];
    if (existing) {
        /* DLL already injected -> free it using the injector */
        LOG_INFO("PID %lu is already injected (HANDLE=0x%lX); freeing DLL...",
                 (unsigned long)pid, (unsigned long)existing->hModule);
        DWORD exitCode = 0;
        if (!RunInjector(existing->is64Bit, pid, existing->hModule, &exitCode) || exitCode != INJ_SUCCESS_FREE) {
            LOG_ERR("Failed to free DLL from PID %lu (injector exit code=%lu)",
                    (unsigned long)pid, (unsigned long)exitCode);
            snprintf(msg, sizeof(msg), "Free failed (PID %lu, err %lu)", (unsigned long)pid, (unsigned long)exitCode);
            OverlayShowAlert(msg, TRUE);
            return;
        }
        HashMapRemove(&g_processMap, pid);
        LOG_INFO("Successfully freed DLL from PID %lu", (unsigned long)pid);
        snprintf(msg, sizeof(msg), "Speedhack OFF (PID %lu)", (unsigned long)pid);
        OverlayShowAlert(msg, FALSE);
    } else {
        /* DLL not injected -> inject it using the injector */
        BOOL is64Bit = TRUE;
        if (!IsTargetProcess64Bit(pid, &is64Bit)) {
            snprintf(msg, sizeof(msg), "Cannot access PID %lu", (unsigned long)pid);
            OverlayShowAlert(msg, TRUE);
            return;
        }

        LOG_INFO("Injecting %s DLL into PID %lu...", is64Bit ? "64-bit" : "32-bit", (unsigned long)pid);
        DWORD exitCode = 0;
        if (!RunInjector(is64Bit, pid, 0, &exitCode) || !IS_VALID_INJECT_HANDLE(exitCode)) {
            LOG_ERR("Injection failed for PID %lu (injector exit code=%lu)",
                    (unsigned long)pid, (unsigned long)exitCode);
            snprintf(msg, sizeof(msg), "Inject failed (PID %lu, err %lu)", (unsigned long)pid, (unsigned long)exitCode);
            OverlayShowAlert(msg, TRUE);
            return;
        }

        if (!HashMapPut(&g_processMap, pid, exitCode, is64Bit)) {
            LOG_ERR("Failed to insert PID %lu into hash map (out of memory)", (unsigned long)pid);
            snprintf(msg, sizeof(msg), "Error: Out of memory");
            OverlayShowAlert(msg, TRUE);
            return;
        }

        double appliedSpeed = 2.0;
        if (g_config.initialSpeed != 2.0) {
            if (SetRemoteSpeed(pid, exitCode, is64Bit, g_config.initialSpeed)) {
                appliedSpeed = g_config.initialSpeed;
            }
        }

        LOG_INFO("Successfully injected into PID %lu (HANDLE=0x%lX, speed=%.3fx)",
                 (unsigned long)pid, (unsigned long)exitCode, appliedSpeed);
        snprintf(msg, sizeof(msg), "Speedhack ON: %.3fx (PID %lu)", appliedSpeed, (unsigned long)pid);
        OverlayShowAlert(msg, FALSE);
    }
}

static void HandleSpeedChange(double delta) {
    LOG_INFO("%s pressed: changing foreground process speed by %+.3f",
             (delta > 0.0) ? g_config.keySpeedUp.label : g_config.keySpeedDown.label, delta);
    DWORD pid = 0;
    if (!GetForegroundTargetPid(&pid)) {
        return;
    }

    HashEntry* existing = HashMapGet(&g_processMap, pid);
    if (existing && !IsProcessAlive(pid)) {
        LOG_INFO("Removing stale hash map entry for terminated PID %lu", (unsigned long)pid);
        HashMapRemove(&g_processMap, pid);
        existing = NULL;
    }

    if (!existing) {
        LOG_INFO("Ignoring speed change: DLL is not injected in foreground PID %lu", (unsigned long)pid);
        return;
    }

    double newSpeed = 0.0;
    if (!ModifyRemoteSpeed(pid, existing->hModule, existing->is64Bit, delta, &newSpeed)) {
        LOG_ERR("Failed to modify speed for PID %lu", (unsigned long)pid);
        OverlayShowAlert("Error: Failed to change speed", TRUE);
        return;
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "Speed: %.3fx (%+.3f)", newSpeed, delta);
    OverlayShowAlert(msg, FALSE);
}

static void TriggerKeyAction(int idx) {
    DWORD now = GetTickCount();
    if (now - g_lastKeyTick[idx] < g_config.debounceMs) {
        return;
    }
    g_lastKeyTick[idx] = now;

    if (idx == 0) {
        HandleToggleInject();
    } else if (idx == 1) {
        HandleSpeedChange(g_speedStep);
    } else if (idx == 2) {
        HandleSpeedChange(-g_speedStep);
    } else if (idx == 3) {
        AgyHandleHotkey();
    }
}

static void FreeInjectedCallback(DWORD pid, DWORD hModule, BOOL is64Bit, void* userData) {
    (void)userData;
    if (IsProcessAlive(pid)) {
        LOG_INFO("Cleaning up injected DLL (HANDLE=0x%lX) from PID %lu on exit...",
                 (unsigned long)hModule, (unsigned long)pid);
        DWORD exitCode = 0;
        RunInjector(is64Bit, pid, hModule, &exitCode);
    }
}

static void CleanupAllInjectedProcesses(void) {
    if (g_cleanedUp) return;
    g_cleanedUp = TRUE;
    LOG_INFO("Cleaning up all injected processes before exiting...");
    HashMapForEach(&g_processMap, FreeInjectedCallback, NULL);
    HashMapClear(&g_processMap);
}

static BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
    switch (ctrlType) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            LOG_INFO("Console control event (%lu) received; shutting down...", (unsigned long)ctrlType);
            CleanupAllInjectedProcesses();
            PostQuitMessage(0);
            return TRUE;
        default:
            return FALSE;
    }
}

static BOOL IsHotkeyDown(const HotkeyBinding* binding) {
    if (!binding || binding->vk == 0) {
        return FALSE;
    }
    if ((GetAsyncKeyState((int)binding->vk) & 0x8000) == 0) {
        return FALSE;
    }
    if ((binding->modifiers & MOD_CONTROL) && (GetAsyncKeyState(VK_CONTROL) & 0x8000) == 0) {
        return FALSE;
    }
    if ((binding->modifiers & MOD_ALT) && (GetAsyncKeyState(VK_MENU) & 0x8000) == 0) {
        return FALSE;
    }
    if ((binding->modifiers & MOD_SHIFT) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) == 0) {
        return FALSE;
    }
    if ((binding->modifiers & MOD_WIN) &&
        ((GetAsyncKeyState(VK_LWIN) & 0x8000) == 0 && (GetAsyncKeyState(VK_RWIN) & 0x8000) == 0)) {
        return FALSE;
    }
    return TRUE;
}

static void PollHotkeys(void) {
    const HotkeyBinding* bindings[4] = {
        &g_config.keyToggleInject,
        &g_config.keySpeedUp,
        &g_config.keySpeedDown,
        &g_config.keyAgyShortcut
    };
    int count = AgyIsHotkeyEnabled() ? 4 : 3;
    for (int i = 0; i < count; ++i) {
        BOOL down = IsHotkeyDown(bindings[i]);
        if (down && !g_wasKeyDown[i]) {
            g_wasKeyDown[i] = TRUE;
            TriggerKeyAction(i);
        } else if (!down) {
            g_wasKeyDown[i] = FALSE;
        }
    }
}

static void EnableDpiAwareness(void) {
    HMODULE hUser32 = GetModuleHandleA("user32.dll");
    if (hUser32) {
        typedef BOOL (WINAPI *SetProcessDpiAwarenessContext_t)(HANDLE);
        SetProcessDpiAwarenessContext_t fnSetDpiCtx =
            (SetProcessDpiAwarenessContext_t)(void*)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
        if (fnSetDpiCtx) {
            /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4 */
            if (fnSetDpiCtx((HANDLE)(LONG_PTR)-4)) {
                return;
            }
        }
        typedef BOOL (WINAPI *SetProcessDPIAware_t)(void);
        SetProcessDPIAware_t fnSetDpiAware =
            (SetProcessDPIAware_t)(void*)GetProcAddress(hUser32, "SetProcessDPIAware");
        if (fnSetDpiAware) {
            fnSetDpiAware();
        }
    }
}

static void CloseExistingInstances(void) {
    DWORD selfPid = GetCurrentProcessId();
    for (int attempt = 0; attempt < 5; ++attempt) {
        HWND hOldTray = FindWindowA("SpeedhackNotifyIconWndClass", NULL);
        if (!hOldTray) {
            break;
        }
        DWORD oldPid = 0;
        GetWindowThreadProcessId(hOldTray, &oldPid);
        if (oldPid == 0 || oldPid == selfPid) {
            break;
        }
        DWORD_PTR res = 0;
        SendMessageTimeoutA(hOldTray, WM_CLOSE, 0, 0, SMTO_ABORTIFHUNG, 400, &res);
        Sleep(100);
        if (IsProcessAlive(oldPid)) {
            HANDLE hOldProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, oldPid);
            if (hOldProc) {
                if (WaitForSingleObject(hOldProc, 300) != WAIT_OBJECT_0) {
                    TerminateProcess(hOldProc, 0);
                }
                CloseHandle(hOldProc);
            }
        }
    }
}

static void ParseCommandLine(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (!arg) continue;

        if (_stricmp(arg, "--overlay") == 0 ||
            _stricmp(arg, "-overlay") == 0 ||
            _stricmp(arg, "--overlay=true") == 0 ||
            _stricmp(arg, "--overlay=1") == 0 ||
            _stricmp(arg, "--overlay=on") == 0) {
            OverlaySetEnabled(TRUE);
        } else if (_stricmp(arg, "--no-overlay") == 0 ||
                   _stricmp(arg, "--overlay=false") == 0 ||
                   _stricmp(arg, "--overlay=0") == 0 ||
                   _stricmp(arg, "--overlay=off") == 0) {
            OverlaySetEnabled(FALSE);
        } else if (_strnicmp(arg, "--speed-step=", 13) == 0) {
            char* endPtr = NULL;
            double val = strtod(arg + 13, &endPtr);
            if (endPtr != (arg + 13) && *endPtr == '\0' && val > 0.0) {
                g_speedStep = val;
            }
        } else if (_stricmp(arg, "--speed-step") == 0 && (i + 1) < argc) {
            const char* nextArg = argv[++i];
            char* endPtr = NULL;
            double val = strtod(nextArg, &endPtr);
            if (endPtr != nextArg && *endPtr == '\0' && val > 0.0) {
                g_speedStep = val;
            }
        }
    }
}

int main(int argc, char* argv[]) {
    char configErr[512] = { 0 };
    if (!ConfigLoad(&g_config, configErr, sizeof(configErr))) {
        MessageBoxA(NULL, configErr, "Speedhack Configuration Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    g_speedStep = g_config.speedStep;
    OverlaySetEnabled(g_config.overlayEnabled);
    OverlayConfigure(
        g_config.overlayDurationMs,
        g_config.overlayAlpha,
        g_config.overlayWidth,
        g_config.overlayHeight,
        g_config.overlayTopOffset
    );
    AgySetHotkeyEnabled(g_config.agyHotkeyEnabled);

    ParseCommandLine(argc, argv);
    EnableDpiAwareness();
    CloseExistingInstances();

#ifndef NDEBUG
    if (!GetConsoleWindow()) {
        AllocConsole();
    }
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
    SetConsoleTitleA("Speedhack Debug Console");
    LOG_INFO("Speedhack MainApp (DEBUG) started (PID=%lu)", (unsigned long)GetCurrentProcessId());
    LOG_INFO("Loaded configuration from: %s", g_config.loadedPath);
#endif

    HINSTANCE hInstance = GetModuleHandleA(NULL);
    HashMapInit(&g_processMap);
    atexit(CleanupAllInjectedProcesses);
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    if (!OverlayInit(hInstance)) {
        LOG_ERR("OverlayInit failed");
        return 1;
    }
    LOG_INFO("Overlay alerts: %s", OverlayIsEnabled() ? "enabled" : "disabled");

    if (!NotifyIconInit(hInstance)) {
        LOG_ERR("NotifyIconInit failed");
        OverlayCleanup();
        return 1;
    }
    LOG_INFO("System tray NotifyIcon initialized");

    /* Register configured hotkeys and also run active polling timer */
    if (!RegisterHotKey(NULL, HOTKEY_F20_ID, g_config.keyToggleInject.modifiers, g_config.keyToggleInject.vk)) {
        LOG_ERR("RegisterHotKey(%s) failed (err=%lu), relying on active polling",
                g_config.keyToggleInject.label, (unsigned long)GetLastError());
    }
    if (!RegisterHotKey(NULL, HOTKEY_F21_ID, g_config.keySpeedUp.modifiers, g_config.keySpeedUp.vk)) {
        LOG_ERR("RegisterHotKey(%s) failed (err=%lu), relying on active polling",
                g_config.keySpeedUp.label, (unsigned long)GetLastError());
    }
    if (!RegisterHotKey(NULL, HOTKEY_F22_ID, g_config.keySpeedDown.modifiers, g_config.keySpeedDown.vk)) {
        LOG_ERR("RegisterHotKey(%s) failed (err=%lu), relying on active polling",
                g_config.keySpeedDown.label, (unsigned long)GetLastError());
    }
    BOOL agyEnabled = AgyIsHotkeyEnabled();
    if (agyEnabled) {
        if (!RegisterHotKey(NULL, HOTKEY_F19_ID, g_config.keyAgyShortcut.modifiers, g_config.keyAgyShortcut.vk)) {
            LOG_ERR("RegisterHotKey(%s) failed (err=%lu), relying on active polling",
                    g_config.keyAgyShortcut.label, (unsigned long)GetLastError());
        }
        LOG_INFO("Listening for hotkeys: %s (agy.exe Enter + Ctrl+K), %s (toggle inject, initial %.3gx), %s (+%.3gx), %s (-%.3gx)",
                 g_config.keyAgyShortcut.label,
                 g_config.keyToggleInject.label,
                 g_config.initialSpeed,
                 g_config.keySpeedUp.label, g_speedStep,
                 g_config.keySpeedDown.label, g_speedStep);
    } else {
        LOG_INFO("Listening for hotkeys: %s (toggle inject, initial %.3gx), %s (+%.3gx), %s (-%.3gx) [AGY shortcut disabled]",
                 g_config.keyToggleInject.label,
                 g_config.initialSpeed,
                 g_config.keySpeedUp.label, g_speedStep,
                 g_config.keySpeedDown.label, g_speedStep);
    }

    UINT_PTR pollTimer = SetTimer(NULL, POLL_TIMER_ID, g_config.pollIntervalMs, NULL);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_HOTKEY) {
            if (msg.wParam == HOTKEY_F20_ID) {
                TriggerKeyAction(0);
            } else if (msg.wParam == HOTKEY_F21_ID) {
                TriggerKeyAction(1);
            } else if (msg.wParam == HOTKEY_F22_ID) {
                TriggerKeyAction(2);
            } else if (msg.wParam == HOTKEY_F19_ID) {
                TriggerKeyAction(3);
            }
            continue;
        } else if (msg.message == WM_TIMER && msg.wParam == pollTimer) {
            PollHotkeys();
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    LOG_INFO("Exiting message loop...");

    if (pollTimer) {
        KillTimer(NULL, pollTimer);
    }
    UnregisterHotKey(NULL, HOTKEY_F20_ID);
    UnregisterHotKey(NULL, HOTKEY_F21_ID);
    UnregisterHotKey(NULL, HOTKEY_F22_ID);
    if (agyEnabled) {
        UnregisterHotKey(NULL, HOTKEY_F19_ID);
    }

    NotifyIconCleanup();
    OverlayCleanup();
    CleanupAllInjectedProcesses();
    LOG_INFO("Speedhack MainApp exited cleanly");
    return 0;
}
