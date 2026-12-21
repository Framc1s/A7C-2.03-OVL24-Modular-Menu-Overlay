/* mock_render.h - common symbols exported by mock backend A or B. */
#ifndef MOCK_RENDER_H
#define MOCK_RENDER_H

#include <stdint.h>
#include "page_backend.h"

/* Exactly one of mock_render_a.c / mock_render_b.c is linked into a test
 * binary; both export these same symbols so the unchanged test and page
 * fixture objects can be linked against either backend. */
const page_render_backend_t *page_mock_backend(void);
void page_mock_reset(void);
const char *page_mock_trace(void);
uint32_t page_mock_draw_ops_count(void);
uint32_t page_mock_decl_calls(void);
uint32_t page_mock_frames(void);
uint32_t page_mock_visible(void);

/* Shared deterministic mock font metric (identical in backend A and B).
 * Widths are logical pixels; style does not change glyph advances in the
 * mock, but characters do (narrow i/l/. = 3px, wide W/M/m/w/@ = 15px, CJK or
 * other non-ASCII code points = 14px). Used by both the strict runtime and
 * the registry validator through page_render_backend_t::measure_text. */
static inline uint32_t mock_measure_font(uint32_t style, const char *utf8)
{
    const unsigned char *p = (const unsigned char *)utf8;
    uint32_t total = 0u;
    (void)style;
    if (p == (const unsigned char *)0) {
        return 0u;
    }
    while (*p != 0u) {
        unsigned char c = *p;
        if (c < 0x80u) {
            if (c == (unsigned char)'i' || c == (unsigned char)'l' ||
                c == (unsigned char)'I' || c == (unsigned char)'j' ||
                c == (unsigned char)'.' || c == (unsigned char)',' ||
                c == (unsigned char)':' || c == (unsigned char)';' ||
                c == (unsigned char)'\'' || c == (unsigned char)'!' ||
                c == (unsigned char)'|') {
                total += 3u;
            } else if (c == (unsigned char)' ') {
                total += 4u;
            } else if (c == (unsigned char)'(' || c == (unsigned char)')' ||
                       c == (unsigned char)'[' || c == (unsigned char)']' ||
                       c == (unsigned char)'-' || c == (unsigned char)'/') {
                total += 5u;
            } else if (c == (unsigned char)'W' || c == (unsigned char)'M' ||
                       c == (unsigned char)'m' || c == (unsigned char)'w' ||
                       c == (unsigned char)'@') {
                total += 15u;
            } else if (c >= (unsigned char)'A' && c <= (unsigned char)'Z') {
                total += 11u;
            } else if (c >= (unsigned char)'0' && c <= (unsigned char)'9') {
                total += 9u;
            } else if (c >= (unsigned char)'a' && c <= (unsigned char)'z') {
                total += 8u;
            } else {
                total += 9u;
            }
            p++;
        } else {
            uint32_t n = 1u;
            if ((c & 0xE0u) == 0xC0u) {
                n = 2u;
            } else if ((c & 0xF0u) == 0xE0u) {
                n = 3u;
            } else if ((c & 0xF8u) == 0xF0u) {
                n = 4u;
            }
            total += 14u;
            while (n > 0u && *p != 0u) {
                p++;
                n--;
            }
        }
    }
    return total;
}

#endif /* MOCK_RENDER_H */