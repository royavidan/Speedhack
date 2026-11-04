#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <stdint.h>

#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif

typedef enum {
    INJ_SUCCESS_FREE       = 0,  /* Returned when FreeLibrary succeeds */
    INJ_ERR_ARGS           = 1,  /* Invalid command-line arguments */
    INJ_ERR_OPEN_PROCESS   = 2,  /* OpenProcess failed */
    INJ_ERR_ARCH_MISMATCH  = 3,  /* Target process bitness does not match injector */
    INJ_ERR_DLL_NOT_FOUND  = 4,  /* Speedhack DLL file could not be located */
    INJ_ERR_VIRTUAL_ALLOC  = 5,  /* VirtualAllocEx failed in target process */
    INJ_ERR_WRITE_MEMORY   = 6,  /* WriteProcessMemory failed in target process */
    INJ_ERR_GET_PROC       = 7,  /* Failed to resolve LoadLibraryA / FreeLibrary */
    INJ_ERR_CREATE_THREAD  = 8,  /* CreateRemoteThread failed */
    INJ_ERR_WAIT_THREAD    = 9,  /* WaitForSingleObject or GetExitCodeThread failed */
    INJ_ERR_REMOTE_FAILED  = 10  /* LoadLibraryA returned NULL or FreeLibrary returned FALSE */
} InjectorStatus;

/*
 * Valid Windows HMODULE base addresses are aligned to 64 KB (0x10000) and >= 0x10000,
 * whereas all InjectorStatus error codes are small integers in [0, 15].
 */
#define IS_VALID_INJECT_HANDLE(val) (((DWORD)(val) >= 0x10000u) && (((DWORD)(val) & 0xFFFFu) == 0u))
