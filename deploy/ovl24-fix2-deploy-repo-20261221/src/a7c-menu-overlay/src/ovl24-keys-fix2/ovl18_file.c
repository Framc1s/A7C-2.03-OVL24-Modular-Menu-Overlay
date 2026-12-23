/* ovl18_file.c - OVL18 guest pack file backend over libObj PLT imports
 * (open/read/lseek/close) with fail-closed bounds and short-read checks. */
#include "ovl18_file.h"
#include "ovl18_api.h"
#include "ovl18_sha256.h"

typedef int (*ovl17_open_fn)(const char *, int);
typedef long (*ovl17_read_fn)(int, void *, unsigned long);
typedef long (*ovl17_lseek_fn)(int, long, int);
typedef int (*ovl17_close_fn)(int);

static int g_open(const char *path, int flags)
{
    ovl17_open_fn fn = (ovl17_open_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_OPEN);
    return fn(path, flags);
}
static long g_read(int fd, void *buf, unsigned long n)
{
    ovl17_read_fn fn = (ovl17_read_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_READ);
    return fn(fd, buf, n);
}
static long g_lseek(int fd, long off, int whence)
{
    ovl17_lseek_fn fn = (ovl17_lseek_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_LSEEK);
    return fn(fd, off, whence);
}
static int g_close(int fd)
{
    ovl17_close_fn fn = (ovl17_close_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_CLOSE);
    return fn(fd);
}

int ovl18_file_open(ovl18_file *f, const char *path)
{
    long end_pos;
    int fd;
    if (!f || !path) return -100;
    f->fd = -1;
    f->size = 0;
    f->open_calls++;
    fd = g_open(path, 0 /* O_RDONLY */);
    if (fd < 0) {
        f->io_errors++;
        return -1;
    }
    f->fd = (int32_t)fd;
    f->lseek_calls++;
    end_pos = g_lseek(fd, 0L, 2 /* SEEK_END */);
    if (end_pos < 0L) {
        f->io_errors++;
        (void)g_close(fd);
        f->fd = -1;
        f->close_calls++;
        return -2;
    }
    f->lseek_calls++;
    if (g_lseek(fd, 0L, 0 /* SEEK_SET */) != 0L) {
        f->io_errors++;
        (void)g_close(fd);
        f->fd = -1;
        f->close_calls++;
        return -3;
    }
    f->size = (uint32_t)end_pos;
    return 0;
}

void ovl18_file_close(ovl18_file *f)
{
    if (!f) return;
    if (f->fd >= 0) {
        (void)g_close(f->fd);
        f->close_calls++;
        f->fd = -1;
    }
}

int ovl18_file_read_at(void *ctx, uint32_t offset, uint8_t *dst, uint32_t len)
{
    ovl18_file *f = (ovl18_file *)ctx;
    uint32_t done = 0;
    if (!f || f->fd < 0) return -1;
    if (len == 0u) return 0;
    if (!dst) return -2;
    if (offset > f->size || len > f->size - offset) {
        f->io_errors++;
        return -3;
    }
    f->lseek_calls++;
    if (g_lseek(f->fd, (long)offset, 0 /* SEEK_SET */) != (long)offset) {
        f->io_errors++;
        return -4;
    }
    f->read_calls++;
    f->read_bytes += len;
    while (done < len) {
        long n = g_read(f->fd, dst + done, (unsigned long)(len - done));
        if (n <= 0) {
            f->io_errors++;
            return -5;
        }
        done += (uint32_t)n;
    }
    return 0;
}

int ovl18_sha256_pack(ovl18_file *f, uint8_t out[32])
{
    ovl18_sha256_ctx ctx;
    uint8_t buf[256];
    uint32_t off = 0;
    if (!f || !out) return -1;
    ovl18_sha256_init(&ctx);
    while (off < f->size) {
        uint32_t n = f->size - off;
        if (n > (uint32_t)sizeof(buf)) n = (uint32_t)sizeof(buf);
        if (ovl18_file_read_at(f, off, buf, n) != 0) return -2;
        ovl18_sha256_update(&ctx, buf, (size_t)n);
        off += n;
    }
    ovl18_sha256_final(&ctx, out);
    return 0;
}