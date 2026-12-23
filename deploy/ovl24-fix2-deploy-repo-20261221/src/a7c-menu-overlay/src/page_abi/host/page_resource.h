/* page_resource.h - host resource provider boundary and manifest verification.
 *
 * This is host-side integration API, not part of the page-facing ABI. The
 * production adapter will map declared ids to SD-card asset bytes; the host
 * tests use static mock blobs. Providers return borrowed memory valid until the
 * next provider call and never allocate on behalf of a page.
 */
#ifndef PAGE_RESOURCE_H
#define PAGE_RESOURCE_H

#include <stdint.h>
#include <stddef.h>
#include "page_abi_page.h"

typedef struct page_resource_provider {
    void *ctx;
    /* Returns PAGE_RC_OK and fills *data and *size, or a negative PAGE_RC_* code.
     * PAGE_RC_ERR_NOT_FOUND means the id is absent. */
    int32_t (*get)(void *ctx, const char *resource_id,
                   const uint8_t **data, uint32_t *size);
} page_resource_provider_t;

enum {
    PAGE_RES_VERIFY_OK = 0,
    PAGE_RES_VERIFY_PROVIDER_MISSING = 1,
    PAGE_RES_VERIFY_NOT_FOUND = 2,
    PAGE_RES_VERIFY_SIZE_MISMATCH = 3,
    PAGE_RES_VERIFY_HASH_MISMATCH = 4,
    PAGE_RES_VERIFY_PROVIDER_ERROR = 5
};

int page_resource_verify(const page_resource_provider_t *provider,
                         const page_resource_req_t *req);

#endif /* PAGE_RESOURCE_H */