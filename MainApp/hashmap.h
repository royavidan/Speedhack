#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

#define HASHMAP_BUCKETS 256

typedef struct HashEntry {
    DWORD pid;
    DWORD hModule;
    BOOL is64Bit;
    struct HashEntry* next;
} HashEntry;

typedef struct {
    HashEntry* buckets[HASHMAP_BUCKETS];
    size_t count;
} ProcessHashMap;

typedef void (*HashMapIterCallback)(DWORD pid, DWORD hModule, BOOL is64Bit, void* userData);

void HashMapInit(ProcessHashMap* map);
BOOL HashMapPut(ProcessHashMap* map, DWORD pid, DWORD hModule, BOOL is64Bit);
HashEntry* HashMapGet(ProcessHashMap* map, DWORD pid);
BOOL HashMapRemove(ProcessHashMap* map, DWORD pid);
void HashMapForEach(ProcessHashMap* map, HashMapIterCallback callback, void* userData);
void HashMapClear(ProcessHashMap* map);
