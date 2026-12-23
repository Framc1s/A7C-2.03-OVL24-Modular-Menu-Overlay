/* page_resource.c - manifest resource presence/size/SHA-256 verification. */
#include "page_resource.h"
#include "page_sha256.h"

int page_resource_verify(const page_resource_provider_t *provider,
                         const page_resource_req_t *req)
{
    const uint8_t *data = (const uint8_t *)0;
    uint32_t size = 0u;
    uint8_t digest[32];
    uint32_t i;
    int32_t rc;

    if (req == (const page_resource_req_t *)0) {
        return PAGE_RES_VERIFY_PROVIDER_ERROR;
    }
    if (provider == (const page_resource_provider_t *)0 ||
        provider->get == 0) {
        return PAGE_RES_VERIFY_PROVIDER_MISSING;
    }

    rc = provider->get(provider->ctx, req->id, &data, &size);
    if (rc == PAGE_RC_ERR_NOT_FOUND || rc == PAGE_RC_ERR_NOT_DECLARED) {
        return PAGE_RES_VERIFY_NOT_FOUND;
    }
    if (rc != PAGE_RC_OK) {
        return PAGE_RES_VERIFY_PROVIDER_ERROR;
    }
    if (data == (const uint8_t *)0) {
        return PAGE_RES_VERIFY_NOT_FOUND;
    }
    if (size != req->size) {
        return PAGE_RES_VERIFY_SIZE_MISMATCH;
    }

    page_sha256(data, (size_t)size, digest);
    for (i = 0u; i < 32u; ++i) {
        if (digest[i] != req->sha256[i]) {
            return PAGE_RES_VERIFY_HASH_MISMATCH;
        }
    }
    return PAGE_RES_VERIFY_OK;
}