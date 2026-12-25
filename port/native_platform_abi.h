#ifndef RGDS_PLATFORM_ABI_H
#define RGDS_PLATFORM_ABI_H

/* Load before any donor headers, including their relative includes. The
 * guest word size is independent of the Linux compiler's sizeof(long). */
#if !defined(PORT_RGDS_NATIVE) || !defined(_LANGUAGE_C) || defined(ULTRA64_ULTRATYPES_H)
#error Native platform ABI must precede donor C headers
#endif
#define ULTRA64_ULTRATYPES_H
typedef signed char s8;
typedef unsigned char u8;
typedef short s16;
typedef unsigned short u16;
typedef int s32;
typedef unsigned int u32;
typedef long long s64;
typedef unsigned long long u64;
typedef volatile s8 vs8;
typedef volatile s16 vs16;
typedef volatile s32 vs32;
typedef volatile s64 vs64;
typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile u64 vu64;
typedef float f32;
typedef double f64;

typedef f32 MtxF_t[4][4];
typedef union MtxF {
    MtxF_t mf;
    struct {
        f32 xx, yx, zx, wx;
        f32 xy, yy, zy, wy;
        f32 xz, yz, zz, wz;
        f32 xw, yw, zw, ww;
    };
} MtxF;
_Static_assert(sizeof(u32) == 4 && sizeof(void *) == 8 && sizeof(MtxF) == 64 &&
               __builtin_offsetof(MtxF, xw) == 48, "unexpected RG DS LP64 ABI");

/* Keep donor clock and register constants. Native mappings are already
 * process addresses, without KSEG translation. Narrow only for PI/GBI. */
#include "ultra64/R4300.h"
#include "ultra64/convert.h"
#undef K0_TO_K1
#undef K1_TO_K0
#undef K0_TO_PHYS
#undef K1_TO_PHYS
#undef KDM_TO_PHYS
#undef PHYS_TO_K0
#undef PHYS_TO_K1
#define K0_TO_K1(x) ((__UINTPTR_TYPE__)(x))
#define K1_TO_K0(x) ((__UINTPTR_TYPE__)(x))
#define K0_TO_PHYS(x) ((__UINTPTR_TYPE__)(x))
#define K1_TO_PHYS(x) ((__UINTPTR_TYPE__)(x))
#define KDM_TO_PHYS(x) ((__UINTPTR_TYPE__)(x))
#define PHYS_TO_K0(x) ((__UINTPTR_TYPE__)(x))
#define PHYS_TO_K1(x) ((__UINTPTR_TYPE__)(x))
#undef OS_K0_TO_PHYSICAL
#undef OS_K1_TO_PHYSICAL
#undef OS_PHYSICAL_TO_K0
#undef OS_PHYSICAL_TO_K1
static inline u32 rgds_physical_address(__UINTPTR_TYPE__ address) {
    if (address >= 0x80000000u) __builtin_trap();
    return (u32)address;
}
#define RGDS_PHYSICAL(x) rgds_physical_address((__UINTPTR_TYPE__)(x))
#include "native_audio_commands.h"
#define OS_K0_TO_PHYSICAL(x) RGDS_PHYSICAL(x)
#define OS_K1_TO_PHYSICAL(x) RGDS_PHYSICAL(x)
#define OS_PHYSICAL_TO_K0(x) ((void *)(__UINTPTR_TYPE__)(x))
#define OS_PHYSICAL_TO_K1(x) ((void *)(__UINTPTR_TYPE__)(x))

/* The donor exposes its interpolation packet macros under this selector.
 * The header is self-contained; no target selector escapes this include. */
#define __3DS__ 1
#include "port_interp.h"
#undef __3DS__
#endif
