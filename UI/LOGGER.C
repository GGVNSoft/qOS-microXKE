#include "LOGGER.H"
#include "SERIAL.H"

static const char *prog_msg = 0;
static int prog_pos = 0;
static int prog_dir = 1;

static void lp(const char *s) { serial_puts(s); }
static void lc(char c)        { serial_putc(c); }

static void tag(const char *t) { lc('['); lp(t); lc(']'); lc(' '); }

void log_ok(const char *m)   { tag("   OK   "); lp(m); lc('\n'); }
void log_err(const char *m)  { tag(" ERROR! "); lp(m); lc('\n'); }
void log_warn(const char *m) { tag("  WARN  "); lp(m); lc('\n'); }
void log_info(const char *m) { tag("  Info  "); lp(m); lc('\n'); }
void log_raw(const char *m)  { lp(m); }

static void draw_progress(void) {
    lc('\r');
    lc('[');
    for (int i = 0; i < prog_pos; i++) lc(' ');
    lc('<'); lc('>');
    for (int i = 0; i < 6 - prog_pos; i++) lc(' ');
    lc(']'); lc(' ');
    if (prog_msg) lp(prog_msg);
}

void log_progress_start(const char *m) {
    prog_msg = m; prog_pos = 0; prog_dir = 1;
    draw_progress();
}
void log_progress_tick(void) {
    prog_pos += prog_dir;
    if (prog_pos >= 6) { prog_pos = 6; prog_dir = -1; }
    if (prog_pos <= 0) { prog_pos = 0; prog_dir =  1; }
    draw_progress();
}
void log_progress_ok(const char *m) {
    lc('\r'); lp("[   OK   ] "); lp(m); lp("                    \n"); prog_msg = 0;
}
void log_progress_fail(const char *m, const char *e) {
    lc('\r'); lp("[ ERROR! ] "); lp(m);
    if (e) { lp(": "); lp(e); }
    lp("                    \n"); prog_msg = 0;
}
