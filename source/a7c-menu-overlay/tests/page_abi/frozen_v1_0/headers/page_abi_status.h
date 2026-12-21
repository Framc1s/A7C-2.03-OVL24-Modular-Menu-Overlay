/* page_abi_status.h - common return codes across page descriptors and services.
 *
 * PAGE_RC_OK / PAGE_RC_REDRAW / PAGE_RC_NOT_HANDLED are the only non-negative
 * results accepted from page callbacks. Unknown non-negative values are treated
 * by Menu Core as an illegal page result. Negative values are fixed error
 * codes; a page may propagate a negative service result or return one of its
 * own documented errors. Pages must not invent arbitrary positive results.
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

#endif /* PAGE_ABI_STATUS_H */