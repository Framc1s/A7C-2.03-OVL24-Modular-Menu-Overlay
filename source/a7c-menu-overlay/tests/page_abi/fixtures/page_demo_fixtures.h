/* page_demo_fixtures.h - declarations shared by the isolated host demo. */
#ifndef PAGE_DEMO_FIXTURES_H
#define PAGE_DEMO_FIXTURES_H

#include "page_abi.h"

/* Legacy v1.0 fixtures (compiled with frozen v1.0 headers -> minor=0). */
extern const page_descriptor_t g_page_demo_standard_list_desc;
extern const page_descriptor_t g_page_demo_standard_grid_desc;
extern const page_descriptor_t g_page_demo_custom_toggle_desc;
extern const page_ops_t g_page_demo_custom_toggle_ops;
extern const page_registry_image_t g_page_demo_registry;

/* v1.1 strict fixtures (compiled with current headers -> minor=1). */
extern const page_descriptor_t g_page_demo_option_dialog_desc;
extern const page_ops_t g_page_demo_option_dialog_ops;
extern const page_descriptor_t g_page_demo_rows_strict_desc;
extern const page_ops_t g_page_demo_rows_strict_ops;
extern const page_descriptor_t g_page_demo_adjust_desc;
extern const page_ops_t g_page_demo_adjust_ops;
extern const page_descriptor_t g_page_demo_progress_desc;
extern const page_ops_t g_page_demo_progress_ops;
extern const page_registry_image_t g_page_demo_v11_registry;
extern const page_registry_image_t g_page_demo_full_registry;

/* ---- test-only control/inspection hooks for the v1.1 fixtures ----------- */

/* MODAL_DIALOG option fixture. Phase 0/1 render normal rows; phase 2 runs
 * rejection probes and records their return codes. */
void page_demo_option_set_phase(uint32_t phase);
uint32_t page_demo_option_probe_count(void);
int32_t page_demo_option_probe_rc(uint32_t index);
const char *page_demo_option_probe_label(uint32_t index);

/* STANDARD_LIST_GRID rows fixture. */
void page_demo_rows_set_phase(uint32_t phase);
uint32_t page_demo_rows_probe_count(void);
int32_t page_demo_rows_probe_rc(uint32_t index);
const char *page_demo_rows_probe_label(uint32_t index);

/* ADJUST_FULLSCREEN fixture. */
void page_demo_adjust_set_phase(uint32_t phase);
void page_demo_adjust_set_level(uint32_t level);
uint32_t page_demo_adjust_level(void);
uint32_t page_demo_adjust_probe_count(void);
int32_t page_demo_adjust_probe_rc(uint32_t index);
const char *page_demo_adjust_probe_label(uint32_t index);

/* PROGRESS_RESULT + HOST_EVENTS fixture. */
void page_demo_progress_reset(void);
void page_demo_progress_set_phase(uint32_t phase);
void page_demo_progress_set_reply(int32_t mode);
uint32_t page_demo_progress_event_count(void);
int32_t page_demo_progress_event_kind(uint32_t index);
int32_t page_demo_progress_event_value(uint32_t index);
uint32_t page_demo_progress_event_seq(uint32_t index);
uint32_t page_demo_progress_event_abi_ok(uint32_t index);
uint32_t page_demo_progress_event_size_ok(uint32_t index);
uint32_t page_demo_progress_event_reserved_ok(uint32_t index);
uint32_t page_demo_progress_probe_rc_slots(void);
int32_t page_demo_progress_slot_rc(uint32_t slot);
uint32_t page_demo_progress_rprobe_count(void);
int32_t page_demo_progress_rprobe_rc(uint32_t index);
const char *page_demo_progress_rprobe_label(uint32_t index);
uint32_t page_demo_progress_bar_value(void);

#define PAGE_DEMO_PROGRESS_PROBE_INIT 0u
#define PAGE_DEMO_PROGRESS_PROBE_ENTER 1u
#define PAGE_DEMO_PROGRESS_PROBE_SUSPEND 2u
#define PAGE_DEMO_PROGRESS_PROBE_RESUME 3u
#define PAGE_DEMO_PROGRESS_PROBE_ACTION 4u
#define PAGE_DEMO_PROGRESS_PROBE_EVENT 5u
#define PAGE_DEMO_PROGRESS_PROBE_SLOTS 6u

#endif /* PAGE_DEMO_FIXTURES_H */
