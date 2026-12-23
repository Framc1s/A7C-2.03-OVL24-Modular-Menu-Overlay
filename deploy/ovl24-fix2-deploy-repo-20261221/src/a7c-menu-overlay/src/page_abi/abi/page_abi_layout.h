/* page_abi_layout.h - A7C II 640x480 reference template geometry (v1.1).
 *
 * Template geometry constants only (logical pixels). No pitch, no behavior
 * rules, no text budget values: option pitch and pixel budgets are host policy
 * (host/page_host_policy.h), not stable ABI constants.
 */
#ifndef PAGE_ABI_LAYOUT_H
#define PAGE_ABI_LAYOUT_H

#define PAGE_ABI_FRAME_W            640u
#define PAGE_ABI_FRAME_H            480u
#define PAGE_ABI_TOPBAR_H           43u
#define PAGE_ABI_CONTENT_X          136u
#define PAGE_ABI_CONTENT_Y          43u
#define PAGE_ABI_CONTENT_W          504u
#define PAGE_ABI_CONTENT_H          383u
#define PAGE_ABI_LIST_ROW_H         53u
#define PAGE_ABI_LIST_VISIBLE_ROWS  7u
#define PAGE_ABI_GRID_COLS          4u
#define PAGE_ABI_GRID_ROWS          5u
#define PAGE_ABI_BOTTOMBAR_Y        427u
#define PAGE_ABI_BOTTOMBAR_H        53u

/* ---- MODAL_DIALOG template slots (host template owns outer shell) ---- */
#define PAGE_ABI_DIALOG_X           65u
#define PAGE_ABI_DIALOG_Y           73u
#define PAGE_ABI_DIALOG_W           512u
#define PAGE_ABI_DIALOG_H           331u
#define PAGE_ABI_DIALOG_TITLE_X     77u    /* unique title slot start */
#define PAGE_ABI_DIALOG_TITLE_Y     28u
#define PAGE_ABI_DIALOG_TITLE_W     300u   /* title pixel budget = slot width */
#define PAGE_ABI_DIALOG_TITLE_H     38u
#define PAGE_ABI_OPTION_X           82u
#define PAGE_ABI_OPTION_Y0          95u
#define PAGE_ABI_OPTION_W           473u
#define PAGE_ABI_OPTION_H           48u
#define PAGE_ABI_RADIO_X            90u    /* radio disc within option row left slot */
#define PAGE_ABI_RADIO_Y_OFFSET     12u
#define PAGE_ABI_RADIO_W            24u
#define PAGE_ABI_RADIO_H            24u
#define PAGE_ABI_OPTION_BOX_W       240u
#define PAGE_ABI_OPTION_BOX_H       54u

/* ---- ADJUST_FULLSCREEN granted domain ---- */
#define PAGE_ABI_ADJUST_X           0u
#define PAGE_ABI_ADJUST_Y           0u
#define PAGE_ABI_ADJUST_W           640u
#define PAGE_ABI_ADJUST_H           427u
#define PAGE_ABI_ADJUST_STRIP_W     112u   /* left tick strip x0..111 */
#define PAGE_ABI_ADJUST_BODY_X      132u

/* ---- Static scroll chevron geometry (backend-owned; pages must not draw) ---- */
#define PAGE_ABI_SCROLL_CHEVRON_W   18u
#define PAGE_ABI_SCROLL_CHEVRON_H   6u
#define PAGE_ABI_SCROLL_TOP_X       378u
#define PAGE_ABI_SCROLL_TOP_Y       43u
#define PAGE_ABI_SCROLL_BOTTOM_X    378u
#define PAGE_ABI_SCROLL_BOTTOM_Y    421u
#define PAGE_ABI_SCROLL_CX          387u
#define PAGE_ABI_SUBTAB_SCROLL_X    86u
#define PAGE_ABI_SUBTAB_SCROLL_Y    421u

#endif /* PAGE_ABI_LAYOUT_H */
