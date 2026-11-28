#include "PRINTF.H"
#include "SERIAL.H"
#include "CONSOLE.H"
#include <stdarg.h>

 
typedef void (*putc_fn)(char c);

static void _out_str(putc_fn f, const char *s) { while (*s) f(*s++); }

static void _out_uint(putc_fn f, u64 v, u32 base, int upper, int width, char pad) {
    static const char L[] = "0123456789abcdef";
    static const char U[] = "0123456789ABCDEF";
    const char *digits = upper ? U : L;

    char buf[32];
    int n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { buf[n++] = digits[v % base]; v /= base; }

    while (n < width) buf[n++] = pad;
    while (n--) f(buf[n]);
}

static void _out_int(putc_fn f, s64 v, int width, char pad) {
    if (v < 0) {
        f('-');
        v = -v;
        if (width > 0) width--;
    }
    _out_uint(f, (u64)v, 10, 0, width, pad);
}

static void _kvformat(putc_fn f, const char *fmt, va_list ap) {
    while (*fmt) {
        if (*fmt != '%') { f(*fmt++); continue; }
        fmt++;

         
        int width = 0;
        char pad = ' ';
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt++ - '0'); }

         
        int is_long = 0;
        while (*fmt == 'l' || *fmt == 'h') {
            if (*fmt == 'l') is_long = 1;
            fmt++;
        }
        UNUSED(is_long);

        switch (*fmt) {
            case 'c': f((char)va_arg(ap, int)); fmt++; break;
            case 's': _out_str(f, va_arg(ap, const char *)); fmt++; break;
            case 'd': _out_int(f, (s64)va_arg(ap, int), width, pad); fmt++; break;
            case 'u': _out_uint(f, (u64)va_arg(ap, unsigned), 10, 0, width, pad); fmt++; break;
            case 'x': _out_uint(f, (u64)va_arg(ap, unsigned), 16, 0, width, pad); fmt++; break;
            case 'X': _out_uint(f, (u64)va_arg(ap, unsigned), 16, 1, width, pad); fmt++; break;
            case 'p': {
                f('0'); f('x');
                _out_uint(f, (u64)(uintptr_t)va_arg(ap, void *), 16, 0, 16, '0');
                fmt++;
            } break;
            case '%': f('%'); fmt++; break;
            case 0:   f('%'); goto done;
            default:  f('%'); f(*fmt++); break;
        }
    }
done:
    ;
}

 
static void _sc(char c) { serial_putc(c); }
void kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    _kvformat(_sc, fmt, ap);
    va_end(ap);
}

 
static void _cc(char c) { console_putc(c); }
void kcprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    _kvformat(_cc, fmt, ap);
    va_end(ap);
}