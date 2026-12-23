#ifndef OVL18_SHA256_H
#define OVL18_SHA256_H

#include <stdint.h>
#include <stddef.h>

typedef struct ovl18_sha256_ctx {
    uint32_t state[8];
    uint32_t bitlen;
    uint8_t  data[64];
    uint32_t datalen;
} ovl18_sha256_ctx;

void ovl18_sha256_init(ovl18_sha256_ctx *ctx);
void ovl18_sha256_update(ovl18_sha256_ctx *ctx, const uint8_t *data, size_t len);
void ovl18_sha256_final(ovl18_sha256_ctx *ctx, uint8_t out[32]);

#endif