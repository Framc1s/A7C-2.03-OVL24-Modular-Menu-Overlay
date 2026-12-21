/* mock_platform.h - bounded host storage/log/resource mocks for page ABI tests. */
#ifndef MOCK_PLATFORM_H
#define MOCK_PLATFORM_H

#include <stdint.h>
#include "page_core.h"

void mock_platform_reset(void);
page_host_ops_t mock_platform_host_ops(void);
const page_resource_provider_t *mock_platform_resource_provider(void);

int mock_platform_storage_get(const char *page_id, const char *key,
                              int32_t *out);
int mock_platform_storage_set(const char *page_id, const char *key,
                              int32_t value);
uint32_t mock_platform_log_total(void);
uint32_t mock_platform_count_page_log(const char *page_id,
                                      const char *message);
uint32_t mock_platform_log_contains(const char *substr);
const char *mock_platform_log_message_at(uint32_t index);

#endif /* MOCK_PLATFORM_H */