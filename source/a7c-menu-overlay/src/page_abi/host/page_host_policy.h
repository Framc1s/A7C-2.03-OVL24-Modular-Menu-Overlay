/* page_host_policy.h - host-internal tunable policy values (NOT page ABI).
 *
 * These values are default host policy, approved as adjustable initial values;
 * they are not stable ABI promises. Changing them does not raise the ABI minor.
 * The ABI fixes the mechanism (measure text with backend font metrics, reject
 * over-budget/out-of-region commands and log), not these numbers.
 */
#ifndef PAGE_HOST_POLICY_H
#define PAGE_HOST_POLICY_H

#define PAGE_HOST_POLICY_SNAP_TOL_PX          2u    /* rect snap tolerance to template grid */
#define PAGE_HOST_POLICY_OPTION_PITCH         50u   /* option row pitch initial (1x recheck) */
#define PAGE_HOST_POLICY_OPTION_ROWS_MAX      6u    /* rows fitting dialog panel */
#define PAGE_HOST_POLICY_OPTION_RADIO_SLOT_W  44u   /* row left slot reserved for radio + gap */
#define PAGE_HOST_POLICY_OPTION_RIGHT_PAD     8u    /* right inner padding of option row */
#define PAGE_HOST_POLICY_TEXT_BUDGET_LABEL    300u  /* row label px */
#define PAGE_HOST_POLICY_TEXT_BUDGET_VALUE    150u  /* row value px */
#define PAGE_HOST_POLICY_TEXT_BUDGET_TITLE    400u  /* top bar title px (incl breadcrumb) */
#define PAGE_HOST_POLICY_TEXT_BUDGET_DIALOG   300u  /* dialog title px (= slot width) */
#define PAGE_HOST_POLICY_TEXT_BUDGET_ADJUST   220u  /* adjust page title/item/value */
#define PAGE_HOST_POLICY_TEXT_BUDGET_HINT     560u  /* empty-state / result hint single line */
#define PAGE_HOST_POLICY_TEXT_BUDGET_BUTTON   150u  /* button label */
#define PAGE_HOST_POLICY_ROW_GAP_MIN_PX       10u   /* min gap label/arrow */
#define PAGE_HOST_POLICY_ROW_INNER_W          480u  /* LIST row usable text width initial */
#define PAGE_HOST_POLICY_EVENT_MAX_HZ         10u   /* event reference rate cap */

/* Option row usable text width = 473 - radio slot - right padding. */
#define PAGE_HOST_POLICY_OPTION_TEXT_W \
    (PAGE_ABI_OPTION_W - PAGE_HOST_POLICY_OPTION_RADIO_SLOT_W - \
     PAGE_HOST_POLICY_OPTION_RIGHT_PAD)

#endif /* PAGE_HOST_POLICY_H */
