/* page_abi_status.h - common return codes across page descriptors and services.
 *
 * PAGE_RC_OK / PAGE_RC_REDRAW / PAGE_RC_NOT_HANDLED are the only non-negative
 * results accepted from page callbacks. Unknown non-negative values are treated
 * by Menu Core as an illegal page result. Negative values are fixed error
 * codes; a page may propagate a negative service result or return one of its
 * own documented errors. Pages must not invent arbitrary positive results.
 *
 * v1.1 appends runtime rejection codes used by the strict path. All v1.0
 * values are unchanged.
 */
#ifndef PAGE_ABI_STATUS_H
#define PAGE_ABI_STATUS_H

#define PAGE_RC_OK 0
#define PAGE_RC_REDRAW 1
#define PAGE_RC_NOT_HANDLED 2

#define PAGE_RC_ERR_ARG (-1)
#define PAGE_RC_ERR_STATE (-2)
#define PAGE_RC_ERR_BUDGET (-3)
#define PAGE_RC_ERR_NOT_FOUND (-4)
#define PAGE_RC_ERR_NOT_DECLARED (-5)
#define PAGE_RC_ERR_UNSUPPORTED (-6)
#define PAGE_RC_ERR_IO (-7)
#define PAGE_RC_ERR_CORRUPT (-8)
#define PAGE_RC_ERR_INVALID_RESULT (-9)
#define PAGE_RC_ERR_INTERNAL (-10)

/* ---- v1.1 appended runtime rejection codes (strict path) ---- */
#define PAGE_RC_ERR_TEXT_TOO_LONG (-11)   /* pixel-width budget exceeded */
#define PAGE_RC_ERR_DRAW_REGION (-12)     /* outside archetype domain / chevron band */
#define PAGE_RC_ERR_USE_SUBMIT_ROW (-13)  /* raw ROW/OPTION_ROW/RADIO or row-band text */
#define PAGE_RC_ERR_LEGACY_STYLE_ONLY (-14) /* TOGGLE_TRACK / minor-only style on strict */
#define PAGE_RC_ERR_OUT_OF_FRAME (-15)    /* submit_row outside render (implicit frame) */
#define PAGE_RC_ERR_ABI_SIZE (-16)        /* exact V1_1 struct_size required */
#define PAGE_RC_ERR_ABI_VERSION (-17)     /* version mismatch / too new */
#define PAGE_RC_ERR_DUP_ID (-18)
#define PAGE_RC_ERR_BAD_PARENT (-19)
#define PAGE_RC_ERR_BUSY (-20)

#endif /* PAGE_ABI_STATUS_H */
