/* ovl5_trace.c - OVL7-FIX1 fork-local persistent trace writer.
 *
 * Forked from the original OVL7/OVL5A writer; device branch adds only an
 * fsync(118) after write so the sparse FIX1 ordering markers survive a
 * camera crash/reboot for the next confirmation run. Format, path and the
 * 256-line per-load cap are unchanged (not DIAG1 full logging).
 *
 * Device path: /tmp/jiritsu/ovl5_trace.log (persistent flash, append-only).
 * Format    : "OVLX <4-char tag> <8 lowercase hex>\n" = 19 bytes.
 * Bounds    : OVL5_TRACE_CAP lines per mod load (fixed 8-digit formatting loop
 *             only; no retry, no sleep, no unbounded loop, no touch callers).
 * Failure   : open/write/close errors are ignored (fail-closed, never blocks UI).
 */
#include <stdint.h>
#include "ovl5_trace.h"

#define OVL5_TRACE_PATH "/tmp/jiritsu/ovl5_trace.log"
#define OVL5_TRACE_CAP  256u

#ifdef OVL5A_HOST_TEST
#include <fcntl.h>
#include <unistd.h>
static const char *g_host_path = "ovl5_trace_host.log";
static unsigned g_tr_count;
static unsigned g_tr_dropped;

void ovl5a_trace_set_path(const char *p) { if (p) g_host_path = p; }
void ovl5a_trace_reset(void) { g_tr_count = 0; g_tr_dropped = 0; }
unsigned ovl5a_trace_count(void) { return g_tr_count; }
unsigned ovl5a_trace_dropped(void) { return g_tr_dropped; }
static int tr_open(void) { return open(g_host_path, O_WRONLY | O_CREAT | O_APPEND, 0644); }
static int tr_write(int fd, const void *b, unsigned n) { return (int)write(fd, b, n); }
static int tr_close(int fd) { return close(fd); }
#else
#if defined(OV_MOD_BUILD)
#define OVL5_DATA __attribute__((section(".text.ovdata"), used, aligned(4)))
#else
#define OVL5_DATA
#endif
OVL5_DATA static unsigned g_tr_count;
OVL5_DATA static unsigned g_tr_dropped;

static int tr_open(void)
{
    register long r0 asm("r0") = (long)OVL5_TRACE_PATH;
    register long r1 asm("r1") = 0x441; /* O_WRONLY|O_CREAT|O_APPEND */
    register long r2 asm("r2") = 0644;
    register long r7 asm("r7") = 5;     /* open */
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return (int)r0;
}

static int tr_write(int fd, const void *b, unsigned n)
{
    register long r0 asm("r0") = fd;
    register long r1 asm("r1") = (long)b;
    register long r2 asm("r2") = (long)n;
    register long r7 asm("r7") = 4;     /* write */
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return (int)r0;
}

static int tr_close(int fd)
{
    register long r0 asm("r0") = fd;
    register long r1 asm("r1") = 0;
    register long r2 asm("r2") = 0;
    register long r7 asm("r7") = 6;     /* close */
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return (int)r0;
}

/* ARM EABI __NR_fsync = 118; failures are ignored like open/write errors. */
static int tr_sync(int fd)
{
    register long r0 asm("r0") = fd;
    register long r1 asm("r1") = 0;
    register long r2 asm("r2") = 0;
    register long r7 asm("r7") = 118;   /* fsync */
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return (int)r0;
}
#endif

static unsigned ovl5a_fmt(char *b, uint32_t tag, uint32_t val)
{
    static const char hex[] = "0123456789abcdef";
    unsigned i = 0;
    int s;
    b[i++] = 'O'; b[i++] = 'V'; b[i++] = 'L'; b[i++] = '5'; b[i++] = ' ';
    b[i++] = (char)(tag & 0xffu);
    b[i++] = (char)((tag >> 8) & 0xffu);
    b[i++] = (char)((tag >> 16) & 0xffu);
    b[i++] = (char)((tag >> 24) & 0xffu);
    b[i++] = ' ';
    for (s = 28; s >= 0; s -= 4)
        b[i++] = hex[(val >> s) & 0xfu];
    b[i++] = '\n';
    return i;
}

void ovl5a_trace(uint32_t tag, uint32_t val)
{
    char buf[24];
    unsigned n;
    int fd;
    if (g_tr_count >= OVL5_TRACE_CAP) { g_tr_dropped++; return; }
    g_tr_count++;
    n = ovl5a_fmt(buf, tag, val);
    fd = tr_open();
    if (fd < 0) return;
    (void)tr_write(fd, buf, n);
#ifndef OVL5A_HOST_TEST
    (void)tr_sync(fd);
#endif
    (void)tr_close(fd);
}