#include "STRING.H"

void *memset(void *d, int c, u64 n) {
    u8 *p = (u8 *)d;
    u8 v = (u8)c;
    while (n && ((u64)p & 3)) { *p++ = v; n--; }
    u32 w = (u32)v * 0x01010101u;
    u32 *wp = (u32 *)p;
    while (n >= 4) { *wp++ = w; n -= 4; }
    p = (u8 *)wp;
    while (n--) *p++ = v;
    return d;
}

void *memcpy(void *d, const void *s, u64 n) {
    u8 *dp = (u8 *)d;
    const u8 *sp = (const u8 *)s;
    while (n && (((u64)dp | (u64)sp) & 3)) { *dp++ = *sp++; n--; }
    u32 *wdp = (u32 *)dp;
    const u32 *wsp = (const u32 *)sp;
    while (n >= 4) { *wdp++ = *wsp++; n -= 4; }
    dp = (u8 *)wdp; sp = (const u8 *)wsp;
    while (n--) *dp++ = *sp++;
    return d;
}

void *memmove(void *d, const void *s, u64 n) {
    u8 *dp = (u8 *)d;
    const u8 *sp = (const u8 *)s;
    if (dp == sp || n == 0) return d;
    if (dp < sp) {
        memcpy(d, s, n);
    } else {
        dp += n;
        sp += n;
        while (n--) *--dp = *--sp;
    }
    return d;
}

int memcmp(const void *a, const void *b, u64 n) {
    const u8 *pa = (const u8 *)a, *pb = (const u8 *)b;
    while (n--) {
        if (*pa != *pb) return (int)*pa - (int)*pb;
        pa++; pb++;
    }
    return 0;
}

u64 strlen(const char *s) {
    u64 n = 0;
    while (*s++) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *(const unsigned char *)a - *(const unsigned char *)b;
}

int strncmp(const char *a, const char *b, u64 n) {
    while (n-- && *a && *a == *b) { a++; b++; }
    if (n == (u64)-1) return 0;
    return *(const unsigned char *)a - *(const unsigned char *)b;
}

char *strcpy(char *dst, const char *src) {
    char *d = dst;
    while ((*d++ = *src++)) { }
    return dst;
}

char *strncpy(char *dst, const char *src, u64 n) {
    char *d = dst;
    while (n && (*d = *src)) { d++; src++; n--; }
    while (n--) *d++ = 0;
    return dst;
}

char *strchr(const char *s, char c) {
    while (*s) {
        if (*s == c) return (char *)s;
        s++;
    }
    return (c == 0) ? (char *)s : NULL;
}
