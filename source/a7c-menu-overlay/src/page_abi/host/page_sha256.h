/* page_sha256.h - self-contained SHA-256 used for resource manifest checks. */
#ifndef PAGE_SHA256_H
#define PAGE_SHA256_H

#include <stdint.h>
#include <stddef.h>

void page_sha256(const uint8_t *data, size_t size, uint8_t out[32]);

#endif /* PAGE_SHA256_H */