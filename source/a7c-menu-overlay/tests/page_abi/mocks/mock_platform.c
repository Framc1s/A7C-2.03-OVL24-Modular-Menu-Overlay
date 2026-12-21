/* mock_platform.c - fixed-table mock for storage, logs and resource blobs. */
#include <string.h>
#include "mock_platform.h"

#define MOCK_KV_MAX 16u
#define MOCK_LOG_MAX 64u
#define MOCK_PAGE_ID_CAP 48u
#define MOCK_KEY_CAP 32u
#define MOCK_MSG_CAP 96u

typedef struct mock_kv {
    char page_id[MOCK_PAGE_ID_CAP];
    char key[MOCK_KEY_CAP];
    int32_t value;
    uint32_t used;
} mock_kv_t;

static mock_kv_t g_kv[MOCK_KV_MAX];
static char g_log_page[MOCK_LOG_MAX][MOCK_PAGE_ID_CAP];
static char g_log_msg[MOCK_LOG_MAX][MOCK_MSG_CAP];
static uint32_t g_log_level[MOCK_LOG_MAX];
static uint32_t g_log_total;

static void mock_copy(char *dst, uint32_t cap, const char *src)
{
    uint32_t i = 0u;
    if (cap == 0u) {
        return;
    }
    if (src != (const char *)0) {
        while (src[i] != '\0' && i + 1u < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static int mock_str_eq(const char *a, const char *b)
{
    uint32_t i = 0u;
    if (a == (const char *)0 || b == (const char *)0) {
        return 0;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return a[i] == b[i];
}

static int mock_contains(const char *haystack, const char *needle)
{
    uint32_t i;
    uint32_t j;
    if (haystack == (const char *)0 || needle == (const char *)0) {
        return 0;
    }
    if (needle[0] == '\0') {
        return 1;
    }
    for (i = 0u; haystack[i] != '\0'; ++i) {
        for (j = 0u; needle[j] != '\0' && haystack[i + j] == needle[j]; ++j) {
        }
        if (needle[j] == '\0') {
            return 1;
        }
    }
    return 0;
}

void mock_platform_reset(void)
{
    memset(g_kv, 0, sizeof(g_kv));
    memset(g_log_page, 0, sizeof(g_log_page));
    memset(g_log_msg, 0, sizeof(g_log_msg));
    memset(g_log_level, 0, sizeof(g_log_level));
    g_log_total = 0u;
}

static int32_t mock_storage_get(void *ctx, const char *page_id,
                                const char *key, int32_t *out)
{
    uint32_t i;
    (void)ctx;
    if (page_id == (const char *)0 || key == (const char *)0 ||
        out == (int32_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    for (i = 0u; i < MOCK_KV_MAX; ++i) {
        if (g_kv[i].used != 0u &&
            mock_str_eq(g_kv[i].page_id, page_id) &&
            mock_str_eq(g_kv[i].key, key)) {
            *out = g_kv[i].value;
            return PAGE_RC_OK;
        }
    }
    return PAGE_RC_ERR_NOT_FOUND;
}

static int32_t mock_storage_set(void *ctx, const char *page_id,
                                const char *key, int32_t value)
{
    uint32_t i;
    uint32_t free_slot = MOCK_KV_MAX;
    (void)ctx;
    if (page_id == (const char *)0 || key == (const char *)0) {
        return PAGE_RC_ERR_ARG;
    }
    for (i = 0u; i < MOCK_KV_MAX; ++i) {
        if (g_kv[i].used != 0u &&
            mock_str_eq(g_kv[i].page_id, page_id) &&
            mock_str_eq(g_kv[i].key, key)) {
            g_kv[i].value = value;
            return PAGE_RC_OK;
        }
        if (g_kv[i].used == 0u && free_slot == MOCK_KV_MAX) {
            free_slot = i;
        }
    }
    if (free_slot == MOCK_KV_MAX) {
        return PAGE_RC_ERR_BUDGET;
    }
    mock_copy(g_kv[free_slot].page_id, MOCK_PAGE_ID_CAP, page_id);
    mock_copy(g_kv[free_slot].key, MOCK_KEY_CAP, key);
    g_kv[free_slot].value = value;
    g_kv[free_slot].used = 1u;
    return PAGE_RC_OK;
}

static void mock_log_write(void *ctx, uint32_t level, const char *page_id,
                           const char *message)
{
    uint32_t slot;
    (void)ctx;
    if (g_log_total < MOCK_LOG_MAX) {
        slot = g_log_total;
        mock_copy(g_log_page[slot], MOCK_PAGE_ID_CAP, page_id);
        mock_copy(g_log_msg[slot], MOCK_MSG_CAP, message);
        g_log_level[slot] = level;
    }
    g_log_total++;
}

static const uint8_t g_default_zero[1] = { (uint8_t)'0' };
static const uint8_t g_abc[3] = { (uint8_t)'a', (uint8_t)'b', (uint8_t)'c' };

static int32_t mock_resource_get(void *ctx, const char *resource_id,
                                 const uint8_t **data, uint32_t *size)
{
    (void)ctx;
    if (resource_id == (const char *)0 ||
        data == (const uint8_t **)0 || size == (uint32_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (mock_str_eq(resource_id, "demo.toggle.default")) {
        *data = g_default_zero;
        *size = 1u;
        return PAGE_RC_OK;
    }
    if (mock_str_eq(resource_id, "test.abc")) {
        *data = g_abc;
        *size = 3u;
        return PAGE_RC_OK;
    }
    return PAGE_RC_ERR_NOT_FOUND;
}

static const page_resource_provider_t g_resource_provider = {
    (void *)0,
    mock_resource_get
};

page_host_ops_t mock_platform_host_ops(void)
{
    page_host_ops_t ops;
    ops.ctx = (void *)0;
    ops.resources = &g_resource_provider;
    ops.storage_get = mock_storage_get;
    ops.storage_set = mock_storage_set;
    ops.log_write = mock_log_write;
    return ops;
}

const page_resource_provider_t *mock_platform_resource_provider(void)
{
    return &g_resource_provider;
}

int mock_platform_storage_get(const char *page_id, const char *key,
                              int32_t *out)
{
    return mock_storage_get((void *)0, page_id, key, out) == PAGE_RC_OK;
}

int mock_platform_storage_set(const char *page_id, const char *key,
                              int32_t value)
{
    return mock_storage_set((void *)0, page_id, key, value) == PAGE_RC_OK;
}

uint32_t mock_platform_log_total(void)
{
    return g_log_total;
}

uint32_t mock_platform_count_page_log(const char *page_id,
                                      const char *message)
{
    uint32_t i;
    uint32_t limit = (g_log_total < MOCK_LOG_MAX) ? g_log_total : MOCK_LOG_MAX;
    uint32_t count = 0u;
    for (i = 0u; i < limit; ++i) {
        if (mock_str_eq(g_log_page[i], page_id) &&
            mock_str_eq(g_log_msg[i], message)) {
            count++;
        }
    }
    return count;
}

uint32_t mock_platform_log_contains(const char *substr)
{
    uint32_t i;
    uint32_t limit = (g_log_total < MOCK_LOG_MAX) ? g_log_total : MOCK_LOG_MAX;
    uint32_t count = 0u;
    for (i = 0u; i < limit; ++i) {
        if (mock_contains(g_log_msg[i], substr)) {
            count++;
        }
    }
    return count;
}

const char *mock_platform_log_message_at(uint32_t index)
{
    uint32_t limit = (g_log_total < MOCK_LOG_MAX) ? g_log_total : MOCK_LOG_MAX;
    if (index >= limit) {
        return "";
    }
    return g_log_msg[index];
}