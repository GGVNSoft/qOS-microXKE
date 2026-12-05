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

    if (base < 2) base = 2;
    if (base > 16) base = 16;

    char buf[32];
    int n = 0;
    if (v == 0) buf[n++] = '0';
    while (v && n < (int)sizeof(buf)) { buf[n++] = digits[v % base]; v /= base; }

    int num = n;
    if (width < 0) width = 0;
    int pads = width - num;
    while (pads-- > 0) f(pad);
    while (n--) f(buf[n]);
}

static void _out_int(putc_fn f, s64 v, int width, char pad) {
    u64 mag;
    if (v < 0) {
        f('-');
        mag = 0ull - (u64)v;
        if (width > 0) width--;
    } else {
        mag = (u64)v;
    }
    _out_uint(f, mag, 10, 0, width, pad);
}

static void _kvformat(putc_fn f, const char *fmt, va_list ap) {
    while (*fmt) {
        if (*fmt != '%') { f(*fmt++); continue; }
        fmt++;


        int width = 0;
        char pad = ' ';
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') {
            if (width < 1000000) width = width * 10 + (*fmt - '0');
            fmt++;
        }


        int is_long = 0;
        while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z' || *fmt == 't') {
            if (*fmt == 'l') is_long++;
            fmt++;
        }

        switch (*fmt) {
            case 'c': f((char)va_arg(ap, int)); fmt++; break;
            case 's': _out_str(f, va_arg(ap, const char *)); fmt++; break;
            case 'd':
                if (is_long) _out_int(f, (s64)va_arg(ap, s64), width, pad);
                else         _out_int(f, (s64)va_arg(ap, int), width, pad);
                fmt++; break;
            case 'u':
                if (is_long) _out_uint(f, va_arg(ap, u64), 10, 0, width, pad);
                else         _out_uint(f, (u64)va_arg(ap, unsigned), 10, 0, width, pad);
                fmt++; break;
            case 'x':
                if (is_long) _out_uint(f, va_arg(ap, u64), 16, 0, width, pad);
                else         _out_uint(f, (u64)va_arg(ap, unsigned), 16, 0, width, pad);
                fmt++; break;
            case 'X':
                if (is_long) _out_uint(f, va_arg(ap, u64), 16, 1, width, pad);
                else         _out_uint(f, (u64)va_arg(ap, unsigned), 16, 1, width, pad);
                fmt++; break;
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
