/* ovl5_trace.h — OVL-5A persistent low-frequency life-stage trace.
 *
 * OVL-5A records ON/OFF lifecycle milestones directly to persistent flash
 *   /tmp/jiritsu/ovl5_trace.log
 * so a crash/auto-reboot cannot erase the last observed stage (unlike the
 * /tmp_bt tmpfs ovl_state.log used by OVL-4).  No touch path ever calls this.
 */
#ifndef OVL5_TRACE_H
#define OVL5_TRACE_H

#include <stdint.h>

/* Pack a 4-character tag into a little-endian uint32_t. */
#define OVL5_T4(a, b, c, d) \
    ((uint32_t)(unsigned char)(a) | ((uint32_t)(unsigned char)(b) << 8) | \
     ((uint32_t)(unsigned char)(c) << 16) | ((uint32_t)(unsigned char)(d) << 24))

#ifdef OVL5A_PRESENT_ONLY
/* Append one short line: "OVLX <4cc> <8hex>\n" (19 bytes, capped at 256/load). */
void ovl5a_trace(uint32_t tag, uint32_t val);
#else
#define ovl5a_trace(tag, val) ((void)0)
#endif

#endif /* OVL5_TRACE_H */