#ifndef OVL18_FILE_H
#define OVL18_FILE_H

#include <stdint.h>
#include "a7c2_pack.h"

typedef struct ovl18_file {
    int32_t fd;
    uint32_t size;
    uint32_t open_calls;
    uint32_t close_calls;
    uint32_t lseek_calls;
    uint32_t read_calls;
    uint32_t read_bytes;
    uint32_t io_errors;
} ovl18_file;

int ovl18_file_open(ovl18_file *f, const char *path);
void ovl18_file_close(ovl18_file *f);
int ovl18_file_read_at(void *ctx, uint32_t offset, uint8_t *dst, uint32_t len) __attribute__((visibility("hidden")));
int ovl18_sha256_pack(ovl18_file *f, uint8_t out[32]);

#endif