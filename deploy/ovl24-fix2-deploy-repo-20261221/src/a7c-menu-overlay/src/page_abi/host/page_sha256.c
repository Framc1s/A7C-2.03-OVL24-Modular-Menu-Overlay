/* page_sha256.c - FIPS 180-4 SHA-256, no libc allocation or I/O. */
#include "page_sha256.h"

typedef struct page_sha256_ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    uint32_t datalen;
} page_sha256_ctx_t;

static const uint32_t g_page_sha256_k[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static uint32_t page_rotr32(uint32_t x, uint32_t n)
{
    return (x >> n) | (x << (32u - n));
}

static void page_sha256_transform(page_sha256_ctx_t *ctx,
                                  const uint8_t data[64])
{
    uint32_t m[64];
    uint32_t a, b, c, d, e, f, g, h;
    uint32_t i;

    for (i = 0u; i < 16u; ++i) {
        m[i] = ((uint32_t)data[i * 4u] << 24) |
               ((uint32_t)data[i * 4u + 1u] << 16) |
               ((uint32_t)data[i * 4u + 2u] << 8) |
               (uint32_t)data[i * 4u + 3u];
    }
    for (i = 16u; i < 64u; ++i) {
        uint32_t s0 = page_rotr32(m[i - 15u], 7u) ^
                      page_rotr32(m[i - 15u], 18u) ^ (m[i - 15u] >> 3);
        uint32_t s1 = page_rotr32(m[i - 2u], 17u) ^
                      page_rotr32(m[i - 2u], 19u) ^ (m[i - 2u] >> 10);
        m[i] = m[i - 16u] + s0 + m[i - 7u] + s1;
    }

    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

    for (i = 0u; i < 64u; ++i) {
        uint32_t s1 = page_rotr32(e, 6u) ^ page_rotr32(e, 11u) ^
                      page_rotr32(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t s0 = page_rotr32(a, 2u) ^ page_rotr32(a, 13u) ^
                      page_rotr32(a, 22u);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t1 = h + s1 + ch + g_page_sha256_k[i] + m[i];
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void page_sha256_init(page_sha256_ctx_t *ctx)
{
    ctx->datalen = 0u;
    ctx->bitlen = 0u;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void page_sha256_update(page_sha256_ctx_t *ctx, const uint8_t *data,
                               size_t len)
{
    size_t i;
    for (i = 0u; i < len; ++i) {
        ctx->data[ctx->datalen] = data[i];
        ctx->datalen++;
        if (ctx->datalen == 64u) {
            page_sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512u;
            ctx->datalen = 0u;
        }
    }
}

static void page_sha256_final(page_sha256_ctx_t *ctx, uint8_t out[32])
{
    uint32_t i = ctx->datalen;
    uint64_t bits;

    if (ctx->datalen < 56u) {
        ctx->data[i++] = 0x80u;
        while (i < 56u) {
            ctx->data[i++] = 0x00u;
        }
    } else {
        ctx->data[i++] = 0x80u;
        while (i < 64u) {
            ctx->data[i++] = 0x00u;
        }
        page_sha256_transform(ctx, ctx->data);
        for (i = 0u; i < 56u; ++i) {
            ctx->data[i] = 0x00u;
        }
    }

    bits = ctx->bitlen + ((uint64_t)ctx->datalen * 8u);
    ctx->data[56] = (uint8_t)(bits >> 56);
    ctx->data[57] = (uint8_t)(bits >> 48);
    ctx->data[58] = (uint8_t)(bits >> 40);
    ctx->data[59] = (uint8_t)(bits >> 32);
    ctx->data[60] = (uint8_t)(bits >> 24);
    ctx->data[61] = (uint8_t)(bits >> 16);
    ctx->data[62] = (uint8_t)(bits >> 8);
    ctx->data[63] = (uint8_t)bits;
    page_sha256_transform(ctx, ctx->data);

    for (i = 0u; i < 8u; ++i) {
        out[i * 4u] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4u + 1u] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4u + 2u] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4u + 3u] = (uint8_t)ctx->state[i];
    }
}

void page_sha256(const uint8_t *data, size_t size, uint8_t out[32])
{
    page_sha256_ctx_t ctx;
    page_sha256_init(&ctx);
    if (size > 0u) {
        page_sha256_update(&ctx, data, size);
    }
    page_sha256_final(&ctx, out);
}