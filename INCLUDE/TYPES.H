#pragma once

 
typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed char        s8;
typedef signed short       s16;
typedef signed int         s32;
typedef signed long long   s64;

 
typedef u64 uintptr_t;
typedef s64 intptr_t;

 
#ifndef NULL
#define NULL ((void *)0)
#endif

 
#define __packed      __attribute__((packed))
#define __aligned(n)  __attribute__((aligned(n)))
#define __noreturn    __attribute__((noreturn))
#define __unused      __attribute__((unused))
#define __used        __attribute__((used))
#define __section(s)  __attribute__((section(s)))
#define __inline      inline __attribute__((always_inline))

 
#define likely(x)     __builtin_expect(!!(x), 1)
#define unlikely(x)   __builtin_expect(!!(x), 0)

 
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define min(a, b)     ((a) < (b) ? (a) : (b))
#define max(a, b)     ((a) > (b) ? (a) : (b))
#define UNUSED(x)     ((void)(x))

 
#define KiB(x) ((u64)(x) * 1024ULL)
#define MiB(x) ((u64)(x) * 1024ULL * 1024ULL)
#define GiB(x) ((u64)(x) * 1024ULL * 1024ULL * 1024ULL)