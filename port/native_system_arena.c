#include "libc64/malloc.h"
#include "native_lowmem.h"
#include <string.h>

/* Only SystemArena clients may retire their allocations. Direct low-memory
 * users (including the CPU framebuffers) share the same underlying heap. */
enum { CAPACITY = 65536 };
static void *owners[CAPACITY];
static u32 live;
static char retired;

static void **slot(void *ptr, int insert) {
    u32 index = ((u32)((uintptr_t)ptr >> 4) * 2654435761u) >> 16;
    u32 left = CAPACITY;
    while (left--) {
        void **entry = owners + index;
        if (insert ? (!*entry || *entry == &retired) : (*entry == ptr)) return entry;
        if (!*entry) break;
        index = (index + 1) % CAPACITY;
    }
    return NULL;
}

void *SystemArena_Malloc(u32 size) {
    void *ptr;
    if (live == CAPACITY) return NULL;
    ptr = PortRgds_LowAlloc(size ? size : 1);
    if (ptr) {
        *slot(ptr, 1) = ptr;
        ++live;
    }
    return ptr;
}

void SystemArena_Free(void *ptr) {
    void **entry = ptr && ptr != &retired ? slot(ptr, 0) : NULL;
    if (!entry) return;
    *entry = &retired;
    --live;
    PortRgds_LowFree(ptr);
}

void *SystemArena_Realloc(void *ptr, u32 size) {
    void **entry = ptr && ptr != &retired ? slot(ptr, 0) : NULL;
    void *next;
    if (!entry) return SystemArena_Malloc(size);
    next = PortRgds_LowRealloc(ptr, size ? size : 1);
    /* A failed resize keeps the previous owner and contents intact. */
    if (next && next != ptr) {
        *entry = &retired;
        *slot(next, 1) = next;
    }
    return next;
}

void *SystemArena_Calloc(u32 count, u32 size) {
    void *ptr;
    if (size && count > (u32)-1 / size) return NULL;
    ptr = SystemArena_Malloc(count * size);
    if (ptr) memset(ptr, 0, count * size);
    return ptr;
}

void SystemArena_GetSizes(u32 *largest, u32 *available, u32 *used) {
    PortRgds_LowStats(largest, available, used);
}
void *SystemArena_MallocR(u32 size) { return SystemArena_Malloc(size); }
void *SystemArena_MallocDebug(u32 size, const char *file, int line) {
    (void)file; (void)line; return SystemArena_Malloc(size);
}
void *SystemArena_MallocRDebug(u32 size, const char *file, int line) {
    return SystemArena_MallocDebug(size, file, line);
}
void *SystemArena_ReallocDebug(void *ptr, u32 size, const char *file, int line) {
    (void)file; (void)line; return SystemArena_Realloc(ptr, size);
}
void SystemArena_FreeDebug(void *ptr, const char *file, int line) {
    (void)file; (void)line; SystemArena_Free(ptr);
}
void SystemArena_CheckPointer(void *ptr, u32 size, const char *name, const char *action) {
    (void)ptr; (void)size; (void)name; (void)action;
}
void SystemArena_Init(void *start, u32 size) { (void)start; (void)size; }
void SystemArena_Cleanup(void) {}
void SystemArena_Display(void) {}
void SystemArena_Check(void) {}
s32 SystemArena_IsInitialized(void) { return 1; }
