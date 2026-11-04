#include "hashmap.h"
#include <stdlib.h>
#include <string.h>

static unsigned int HashPid(DWORD pid) {
    /* Knuth multiplicative hash */
    return (unsigned int)((pid * 2654435761u) % HASHMAP_BUCKETS);
}

void HashMapInit(ProcessHashMap* map) {
    if (!map) return;
    memset(map->buckets, 0, sizeof(map->buckets));
    map->count = 0;
}

BOOL HashMapPut(ProcessHashMap* map, DWORD pid, DWORD hModule, BOOL is64Bit) {
    if (!map) return FALSE;
    unsigned int idx = HashPid(pid);
    HashEntry* cur = map->buckets[idx];
    while (cur) {
        if (cur->pid == pid) {
            cur->hModule = hModule;
            cur->is64Bit = is64Bit;
            return TRUE;
        }
        cur = cur->next;
    }

    HashEntry* entry = (HashEntry*)malloc(sizeof(HashEntry));
    if (!entry) return FALSE;
    entry->pid = pid;
    entry->hModule = hModule;
    entry->is64Bit = is64Bit;
    entry->next = map->buckets[idx];
    map->buckets[idx] = entry;
    map->count++;
    return TRUE;
}

HashEntry* HashMapGet(ProcessHashMap* map, DWORD pid) {
    if (!map) return NULL;
    unsigned int idx = HashPid(pid);
    HashEntry* cur = map->buckets[idx];
    while (cur) {
        if (cur->pid == pid) {
            return cur;
        }
        cur = cur->next;
    }
    return NULL;
}

BOOL HashMapRemove(ProcessHashMap* map, DWORD pid) {
    if (!map) return FALSE;
    unsigned int idx = HashPid(pid);
    HashEntry* cur = map->buckets[idx];
    HashEntry* prev = NULL;
    while (cur) {
        if (cur->pid == pid) {
            if (prev) {
                prev->next = cur->next;
            } else {
                map->buckets[idx] = cur->next;
            }
            free(cur);
            map->count--;
            return TRUE;
        }
        prev = cur;
        cur = cur->next;
    }
    return FALSE;
}

void HashMapForEach(ProcessHashMap* map, HashMapIterCallback callback, void* userData) {
    if (!map || !callback) return;
    for (unsigned int i = 0; i < HASHMAP_BUCKETS; ++i) {
        HashEntry* cur = map->buckets[i];
        while (cur) {
            HashEntry* next = cur->next;
            callback(cur->pid, cur->hModule, cur->is64Bit, userData);
            cur = next;
        }
    }
}

void HashMapClear(ProcessHashMap* map) {
    if (!map) return;
    for (unsigned int i = 0; i < HASHMAP_BUCKETS; ++i) {
        HashEntry* cur = map->buckets[i];
        while (cur) {
            HashEntry* next = cur->next;
            free(cur);
            cur = next;
        }
        map->buckets[i] = NULL;
    }
    map->count = 0;
}
