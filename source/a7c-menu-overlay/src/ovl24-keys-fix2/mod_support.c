/* mod_support.c — SMOD v2 freestanding 运行时最小支撑（无 libc 链接）
 * memcpy/memset/memmove + ARM __aeabi_{i,u}div(mod)（手写二进制长除法，除数0按1处理 fail-closed）。
 */
#include <stddef.h>
#include <stdint.h>

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else if (d > s) {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

static uint32_t udivmod32(uint32_t n, uint32_t d, uint32_t *rem)
{
    uint32_t q = 0, r = 0;
    int i;
    if (d == 0) { d = 1; }      /* fail-closed：除零按 1（ARM 约定由调用方避免） */
    for (i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    if (rem) *rem = r;
    return q;
}

int __aeabi_idiv(int a, int b)
{
    int sign = ((a < 0) ^ (b < 0)) ? -1 : 1;
    uint32_t ua = (uint32_t)(a < 0 ? -a : a);
    uint32_t ub = (uint32_t)(b < 0 ? -b : b);
    return sign * (int)udivmod32(ua, ub, 0);
}

/* ARM AAPCS/EABI __aeabi_idivmod: return r0 = quotient, r1 = remainder.
 * A normal uint64_t return is carried in the r0:r1 register pair by AAPCS
 * (low word r0, high word r1), so no hidden sret pointer is passed in r0 and
 * the caller's r0=a / r1=b input registers are never treated as an address.
 * The quotient/remainder arithmetic and fail-closed divide-by-zero behavior
 * (d==0 treated as 1) are preserved; unsigned arithmetic avoids new UB at
 * INT_MIN and negative-remainder boundaries. */
uint64_t __aeabi_idivmod(int a, int b)
{
    uint32_t ua = (a < 0) ? (0u - (uint32_t)a) : (uint32_t)a;
    uint32_t ub = (b < 0) ? (0u - (uint32_t)b) : (uint32_t)b;
    uint32_t rem = 0;
    uint32_t q = udivmod32(ua, ub, &rem);
    if ((a < 0) ^ (b < 0)) q = 0u - q;
    if (a < 0) rem = 0u - rem;
    return ((uint64_t)rem << 32) | (uint64_t)q;
}

unsigned __aeabi_uidiv(unsigned a, unsigned b)
{
    return udivmod32(a, b, 0);
}

/* ARM AAPCS/EABI __aeabi_uidivmod: return r0 = quotient, r1 = remainder.
 * Normal uint64_t return gives low word (quotient) in r0 and high word
 * (remainder) in r1.  No struct, no hidden sret pointer, no inline asm. */
uint64_t __aeabi_uidivmod(unsigned a, unsigned b)
{
    uint32_t rem = 0;
    uint32_t q = udivmod32(a, b, &rem);
    return ((uint64_t)rem << 32) | (uint64_t)q;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    while (n--) {
        if (*x != *y) return (int)*x - (int)*y;
        ++x; ++y;
    }
    return 0;
}
int strncmp(const char *a, const char *b, size_t n)
{
    while (n--) {
        unsigned char x = (unsigned char)*a++;
        unsigned char y = (unsigned char)*b++;
        if (x != y) return (int)x - (int)y;
        if (!x) return 0;
    }
    return 0;
}