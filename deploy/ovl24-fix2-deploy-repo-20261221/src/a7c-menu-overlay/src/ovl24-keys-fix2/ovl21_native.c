/* ovl21_native.c - OVL21 stock-composite image / SD-pack backend.
 *
 * Provenance: the native ImageData/GEN_Icon/PAS_FooterGuide creation, layout,
 * fill, draw invalidation and teardown path is a focused port of the accepted
 * OVL18 code in src/ovl18/ovl18_probe.c (P0/P2/P3).  The standalone probe's
 * EventQueue hook, UP resume trigger, pump ticker and screen-centre probe
 * layout are intentionally NOT carried over: OVL21 has one OVL20 full-menu
 * state machine / ticker and places eight native hosts in the real 48x48 rail
 * cells x=0..47, y=43+48*i.  Resource failures close all native objects and
 * report a positive error code; the caller atomically keeps the verified
 * OVL20 glyph rail instead of publishing a partial native UI.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "a7c2_pack.h"
#include "ovl18_api.h"
#include "ovl18_file.h"
#include "ovl21_native.h"
#include "ovl15_bss.h"

#define OVL21_NATIVE_MAGIC      0x4F564C21u /* OVL! */
#define OVL21_PACK_PATH         "/tmp/images/a7c2_ui.pack"
#define OVL21_PACK_SIZE         84032u
#define OVL21_IMG_W             54u
#define OVL21_IMG_H             48u
#define OVL21_ROW_BYTES         108u
#define OVL21_RECORD_BYTES      5184u
#define OVL21_NATIVE_SLOTS      16u
#define OVL21_ICON_HOSTS        8u
#define OVL21_FOOTER_BYTES      0x790u
#define OVL21_FOOTER_ICON_OFF   0x1d8u
#define OVL21_FOOTER_LABEL_OFF  0x3f8u
#define OVL21_LOG_PATH          "/tmp/jiritsu/ovl21_events.log"
#define OVL21_NO_CATEGORY       0xFFFFFFFFu
#define OVL21_RAIL_Y0           43.0f
#define OVL21_RAIL_STEP         48.0f

struct ovl21_img_slot {
    uint32_t impl, pad;
    uint32_t res_id, gfx, bmp;
    uint32_t img_w, img_h, img_fmt, row_bytes, bmp_w, bmp_h, bmp_fmt, vt, phys;
    uint32_t lock_rc, unlock_rc, create_rc, created, kv, fill_crc, frames;
};

struct ovl21_native_rt {
    uint32_t magic;
    uint32_t active, visible, layer_created, layer_activated, abi_check_ok;
    uint32_t on_count, off_count, fail_count, last_fail;
    uint32_t comp_creates, comp_destroys, comp_count;
    uint32_t img_creates, img_releases, img_count;
    uint32_t pack_opens, pack_closes, pack_valid, pack_size_ok, pack_sha_ok;
    uint32_t pack_open_rc, pack_sha_rc, pack_parse_rc, pack_index_rc;
    uint32_t last_category, last_rail_cat, last_rail_sel;
    uint32_t layer_id;
    void *overlay_layer;
    void *comp[OVL21_ICON_HOSTS];
    void *system;
    ovl18_file file;
    a7c2_pack pack;
    a7c2_pack_cache cache;
    uint8_t pack_sha[32];
    struct ovl21_img_slot img[OVL21_NATIVE_SLOTS] __attribute__((aligned(8)));
};
_Static_assert(sizeof(struct ovl21_native_rt) + 8u <= OVL21_NATIVE_BSS_SIZE,
               "OVL21 native runtime exceeds 64 KiB BSS carve-out");

/* Exported for the offline build/evidence audit (read from ELF .text data). */
__attribute__((used)) const uint32_t g_ovl21_native_rt_bytes = (uint32_t)sizeof(struct ovl21_native_rt);

/* Pack record order in a7c2_ui.pack / OVL18 g_keys[16] (even selected, odd normal). */
static const char g_keys[16][16] = {
    "rail.g02.i0476", "rail.g02.i0477", "rail.g02.i0480", "rail.g02.i0481",
    "rail.g02.i0484", "rail.g02.i0485", "rail.g02.i0486", "rail.g02.i0487",
    "rail.g02.i0488", "rail.g02.i0489", "rail.g02.i0490", "rail.g02.i0491",
    "rail.g02.i0516", "rail.g02.i0517", "rail.g02.i0520", "rail.g02.i0521"
};

static const uint8_t g_pack_sha256[32] = {
    0x55,0xb4,0xcc,0xba,0xbe,0xfc,0xd6,0xb3,0x6b,0xf7,0x7a,0x82,0x5d,0x10,0xff,0x66,
    0x04,0xad,0x0d,0x92,0xf5,0x6a,0x3b,0x05,0xdd,0x5e,0xca,0x45,0x51,0xb9,0x38,0xfc
};

/* OVL20 category order -> pack record indices.  Derived from the official
 * RGBA4444 rail colours / category glyphs and audited in the OVL21 evidence:
 *   0 My Menu star  -> 6/7     1 Main home     -> 4/5
 *   2 Shooting cam  -> 14/15   3 Exposure      -> 0/1
 *   4 Focus AF/MF   -> 2/3     5 Playback      -> 10/11
 *   6 Network globe -> 8/9     7 Setup bag     -> 12/13
 * Each pair is {selected, normal}. */
struct ovl21_cat_pair { uint8_t selected; uint8_t normal; };
static const struct ovl21_cat_pair g_cat_pair[8] = {
    {6u, 7u}, {4u, 5u}, {14u, 15u}, {0u, 1u},
    {2u, 3u}, {10u, 11u}, {8u, 9u}, {12u, 13u}
};

static struct ovl21_native_rt *s_state(void)
{
    return (struct ovl21_native_rt *)(void *)OVL15_BSS_PTR(OVL21_NATIVE_BSS_OFF);
}

static void s_zero(void *p, unsigned n)
{
    unsigned char *d = (unsigned char *)p;
    while (n--) *d++ = 0;
}

/* ---------------- compact structured logger -------------------------------- */
struct o21_lb { char b[232]; unsigned n; };

static void lb_c(struct o21_lb *l, char c) { if (l->n + 1u < sizeof(l->b)) l->b[l->n++] = c; }
static void lb_s(struct o21_lb *l, const char *s) { if (!s) return; while (*s) lb_c(l, *s++); }
static void lb_u(struct o21_lb *l, uint32_t v)
{
    char t[12]; int n = 0;
    if (v == 0u) { lb_c(l, '0'); return; }
    while (v && n < 10) { t[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n > 0) lb_c(l, t[--n]);
}
static void lb_x(struct o21_lb *l, uint32_t v)
{
    static const char hx[] = "0123456789abcdef";
    int i;
    lb_s(l, "0x");
    for (i = 28; i >= 0; i -= 4) lb_c(l, hx[(v >> i) & 0xfu]);
}
static void lb_pair_u(struct o21_lb *l, const char *k, uint32_t v)
{
    if (!k) return;
    lb_c(l, ' '); lb_s(l, k); lb_c(l, '='); lb_u(l, v);
}
static void lb_pair_x(struct o21_lb *l, const char *k, uint32_t v)
{
    if (!k) return;
    lb_c(l, ' '); lb_s(l, k); lb_c(l, '='); lb_x(l, v);
}
static void lb_hexbuf(struct o21_lb *l, const uint8_t *p, unsigned n)
{
    static const char hx[] = "0123456789abcdef";
    unsigned i;
    for (i = 0; i < n; ++i) { lb_c(l, hx[p[i] >> 4]); lb_c(l, hx[p[i] & 0xfu]); }
}
static void lb_emit(struct o21_lb *l)
{
    typedef int (*open3_fn)(const char *, int, int);
    typedef long (*write_fn)(int, const void *, unsigned long);
    typedef int (*close_fn)(int);
    open3_fn f_open = (open3_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_OPEN);
    write_fn f_write = (write_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_WRITE);
    close_fn f_close = (close_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_CLOSE);
    int fd; unsigned off = 0;
    lb_c(l, '\n');
    fd = f_open(OVL21_LOG_PATH, 0x441 /* O_WRONLY|O_CREAT|O_APPEND */, 0644);
    if (fd < 0) return;
    while (off < l->n) {
        long n = f_write(fd, l->b + off, (unsigned long)(l->n - off));
        if (n <= 0) break;
        off += (unsigned)n;
    }
    (void)f_close(fd);
}

void ovl21_log(const char *tag,
               const char *k1, uint32_t v1, const char *k2, uint32_t v2,
               const char *k3, uint32_t v3, const char *k4, uint32_t v4)
{
    struct o21_lb l;
    l.n = 0;
    lb_s(&l, "OVL21 "); lb_s(&l, tag ? tag : "?");
    lb_pair_u(&l, k1, v1); lb_pair_u(&l, k2, v2);
    lb_pair_u(&l, k3, v3); lb_pair_u(&l, k4, v4);
    lb_emit(&l);
}

/* ---------------- relocated stock API wrappers ----------------------------- */
static void *ui_sys_get_instance(void)
{ return ((void *(*)(void))(uintptr_t)OVL18_API_PTR(OVL18_API_SYS_GET_INSTANCE))(); }
static void *ui_create_layer(void *sys, const uint32_t *id)
{ return ((void *(*)(void *, const uint32_t *))(uintptr_t)OVL18_API_PTR(OVL18_API_CREATE_LAYER))(sys, id); }
static void ui_layer_set_active(void *layer, int on)
{ ((void (*)(void *, int))(uintptr_t)OVL18_API_PTR(OVL18_API_LAYER_SET_ACTIVE))(layer, on); }
static void ui_layer_set_clear(void *layer, int on)
{ ((void (*)(void *, int))(uintptr_t)OVL18_API_PTR(OVL18_API_LAYER_SET_CLEAR))(layer, on); }
static void ui_layer_move_last(void *layer)
{ ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_LAYER_MOVE_LAST))(layer); }
static uint32_t ui_id_gen(const char *s)
{ return ((uint32_t (*)(const char *))(uintptr_t)OVL18_API_PTR(OVL18_API_ID_GEN))(s); }
static void ui_widget_set_layer(void *w, const uint32_t *id)
{ ((void (*)(void *, const uint32_t *))(uintptr_t)OVL18_API_PTR(OVL18_API_WIDGET_SET_LAYER))(w, id); }
static void ui_widget_set_pos(void *w, const float *pos)
{ ((void (*)(void *, const float *))(uintptr_t)OVL18_API_PTR(OVL18_API_WIDGET_SET_POS))(w, pos); }
static void ui_widget_set_mode(void *w, int mode)
{ ((void (*)(void *, int))(uintptr_t)OVL18_API_PTR(OVL18_API_WIDGET_SET_MODE))(w, mode); }
static void ui_icon_set_invalid(void *w)
{ ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_ICON_SET_INVALID))(w); }
static void ui_footer_ctor(void *p)
{ ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_FOOTER_CTOR))(p); }
static void ui_footer_dtor(void *p)
{ ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_FOOTER_DTOR))(p); }
static void ui_footer_layout(void *p, float w, float h)
{ ((void (*)(void *, float, float))(uintptr_t)OVL18_API_PTR(OVL18_API_FOOTER_LAYOUT))(p, w, h); }
static void ui_footer_set_image(void *p, uint32_t res)
{ ((void (*)(void *, uint32_t))(uintptr_t)OVL18_API_PTR(OVL18_API_FOOTER_SET_IMAGE))(p, res); }
static void *ui_malloc(uint32_t n)
{ return ((void *(*)(uint32_t))(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_MALLOC))(n); }
static void ui_free(void *p)
{ if (p) ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_FREE))(p); }
static void ui_graphics_update_resource(void)
{ ((void (*)(void))(uintptr_t)OVL18_API_PTR(OVL18_API_GFX_UPDATE_RESOURCE))(); }

/* ---------------- native ImageData slot path (OVL18 verified) -------------- */
static int native_ensure_slot(struct ovl21_native_rt *s, uint32_t i)
{
    struct ovl21_img_slot *sl;
    uint8_t param[28] __attribute__((aligned(4)));
    uint32_t *vt;
    uint16_t rb = 0, bw = 0, bh = 0;
    uint32_t fmt = 0, res, w, h, pfmt, gfx, bmp, phys = 0;
    void *cret;
    if (i >= OVL21_NATIVE_SLOTS) return -1;
    sl = &s->img[i];
    if (sl->created) return 0;
    s_zero(sl, (unsigned)sizeof(*sl));
    ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_CTOR))(sl);
    ((void (*)(void *, uint16_t, uint16_t, int))(uintptr_t)OVL18_API_PTR(OVL18_API_CREATE_IMAGE_PARAM_CTOR))
        (param, (uint16_t)OVL21_IMG_W, (uint16_t)OVL21_IMG_H, 7);
    cret = ((void *(*)(const void *, void *))(uintptr_t)OVL18_API_PTR(OVL18_API_RESMGR_CREATE_IMAGE))(param, sl);
    sl->create_rc = (uint32_t)(uintptr_t)cret;
    if (!cret) { sl->lock_rc = 0xFFFFFFFFu; return -2; }
    res  = ((uint32_t (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_RESID))(sl);
    w    = ((uint32_t (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_WIDTH))(sl);
    h    = ((uint32_t (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_HEIGHT))(sl);
    pfmt = ((uint32_t (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_PIXFMT))(sl);
    gfx  = (uint32_t)(uintptr_t)((void *(*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_GFX))(sl);
    bmp = 0;
    if (gfx) bmp = (uint32_t)(uintptr_t)((void *(*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_GFX_GET_INTERNAL))((void *)(uintptr_t)gfx);
    sl->res_id = res; sl->img_w = w; sl->img_h = h; sl->img_fmt = pfmt;
    sl->gfx = gfx; sl->bmp = bmp;
    if (res == 0xFFFFFFFFu || !gfx || !bmp) {
        ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_DTOR))(sl);
        return -3;
    }
    vt = *(uint32_t **)(uintptr_t)bmp;
    if (vt) {
        ((void (*)(void *, uint16_t *))(uintptr_t)vt[0x20u / 4u])((void *)(uintptr_t)bmp, &rb);
        ((void (*)(void *, uint16_t *, uint16_t *))(uintptr_t)vt[0x1cu / 4u])((void *)(uintptr_t)bmp, &bw, &bh);
        ((void (*)(void *, uint32_t *))(uintptr_t)vt[0x28u / 4u])((void *)(uintptr_t)bmp, &fmt);
        ((void (*)(void *, uint32_t *))(uintptr_t)vt[0x30u / 4u])((void *)(uintptr_t)bmp, &phys);
    }
    sl->row_bytes = rb; sl->bmp_w = bw; sl->bmp_h = bh; sl->bmp_fmt = fmt; sl->phys = phys;
    sl->vt = (uint32_t)(uintptr_t)vt; sl->created = 1u;
    s->img_creates++;
    s->img_count++;
    return 0;
}

static int native_fill_slot(struct ovl21_native_rt *s, uint32_t i, const a7c2_resource_view *v, uint32_t key_idx)
{
    struct ovl21_img_slot *sl = &s->img[i];
    void *dst = 0; uint8_t *d;
    uint32_t rb, y, crc; int lrc, urc;
    struct o21_lb lb;
    if (!sl->created || !v || !v->data) return -1;
    if (v->width != OVL21_IMG_W || v->height != OVL21_IMG_H ||
        v->data_size != OVL21_RECORD_BYTES || v->pixel_format != A7C2_PIXFMT_RGBA4444_LE)
        return -2;
    rb = sl->row_bytes;
    if (rb < OVL21_ROW_BYTES || rb > 512u) return -3;
    lrc = ((int (*)(void *, int, void **))(uintptr_t)OVL18_API_PTR(OVL18_API_BMP_WRITE_LOCK))
        ((void *)(uintptr_t)sl->bmp, -1, &dst);
    sl->lock_rc = (uint32_t)lrc;
    if (lrc != 0 || !dst) return -4;
    d = (uint8_t *)dst;
    for (y = 0; y < OVL21_IMG_H; ++y) {
        memcpy(d + y * rb, v->data + y * OVL21_ROW_BYTES, OVL21_ROW_BYTES);
        if (rb > OVL21_ROW_BYTES) memset(d + y * rb + OVL21_ROW_BYTES, 0, rb - OVL21_ROW_BYTES);
    }
    urc = ((int (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_BMP_WRITE_UNLOCK))((void *)(uintptr_t)sl->bmp);
    sl->unlock_rc = (uint32_t)urc;
    if (urc != 0) return -5;
    crc = a7c2_crc32(v->data, (size_t)OVL21_RECORD_BYTES);
    sl->kv = key_idx; sl->fill_crc = crc; sl->frames++;
    lb.n = 0; lb_s(&lb, "OVL21 IMG_FILL"); lb_pair_u(&lb,"slot",i); lb_pair_u(&lb,"key",key_idx);
    lb_pair_x(&lb,"res",sl->res_id); lb_pair_x(&lb,"bmp",sl->bmp); lb_pair_u(&lb,"rb",rb);
    lb_pair_u(&lb,"lock",(uint32_t)lrc); lb_pair_u(&lb,"unlock",(uint32_t)urc);
    lb_pair_x(&lb,"crc",crc); lb_pair_u(&lb,"hit",v->hit); lb_pair_u(&lb,"io",v->io_calls);
    lb_emit(&lb);
    return 0;
}

static void native_release_all(struct ovl21_native_rt *s)
{
    uint32_t i; struct o21_lb lb;
    for (i = 0; i < OVL21_NATIVE_SLOTS; ++i) {
        struct ovl21_img_slot *sl = &s->img[i];
        if (!sl->created) continue;
        {
            uint32_t old_res = sl->res_id, after_res;
            uint16_t gw = 0, gh = 0; int gret;
            ((void (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_DTOR))(sl);
            after_res = ((uint32_t (*)(void *))(uintptr_t)OVL18_API_PTR(OVL18_API_IMAGEDATA_GET_RESID))(sl);
            gret = ((int (*)(uint32_t, uint16_t *, uint16_t *))(uintptr_t)OVL18_API_PTR(OVL18_API_RESMGR_GET_IMAGE_SIZE))(old_res, &gw, &gh);
            s->img_releases++;
            lb.n = 0; lb_s(&lb, "OVL21 IMG_RELEASE"); lb_pair_u(&lb,"slot",i);
            lb_pair_x(&lb,"old_res",old_res); lb_pair_x(&lb,"after_res",after_res);
            lb_pair_u(&lb,"size_ret",(uint32_t)gret); lb_pair_u(&lb,"gw",gw); lb_pair_u(&lb,"gh",gh);
            lb_pair_u(&lb,"frames",sl->frames); lb_emit(&lb);
        }
        s_zero(sl, (unsigned)sizeof(*sl));
    }
    s->img_count = 0u;
    (void)a7c2_pack_cache_init(&s->cache);
}

/* ---------------- native layer + PAS_FooterGuide hosts --------------------- */
static int ensure_native_layer(struct ovl21_native_rt *s)
{
    struct o21_lb lb;
    if (!s->overlay_layer) {
        s->system = ui_sys_get_instance();
        if (!s->system) return -1;
        s->layer_id = ui_id_gen("A7CII_OVL21_NATIVE_IMG");
        if (!s->layer_id) return -2;
        s->overlay_layer = ui_create_layer(s->system, &s->layer_id);
        if (!s->overlay_layer) return -3;
        ui_layer_set_clear(s->overlay_layer, 0);
        s->layer_created = 1u;
        lb.n = 0; lb_s(&lb, "OVL21 LAYER_CREATE"); lb_pair_x(&lb,"layer",(uint32_t)(uintptr_t)s->overlay_layer);
        lb_pair_x(&lb,"id",s->layer_id); lb_emit(&lb);
    }
    return 0;
}

static int composite_create(struct ovl21_native_rt *s, uint32_t idx)
{
    uint8_t *p; uintptr_t *vt; uint32_t abi_ok = 0; struct o21_lb lb;
    p = (uint8_t *)ui_malloc(OVL21_FOOTER_BYTES);
    if (!p) return -1;
    s_zero(p, OVL21_FOOTER_BYTES);
    ui_footer_ctor(p);
    vt = *(uintptr_t **)p;
    if (vt && vt[0x2cu / 4u] == OVL18_API_PTR(OVL18_API_FOOTER_LAYOUT) &&
        vt[0x1b4u / 4u] == OVL18_API_PTR(OVL18_API_FOOTER_SET_IMAGE))
        abi_ok = 1u;
    ui_widget_set_mode(p + OVL21_FOOTER_LABEL_OFF, 3);
    ui_icon_set_invalid(p + OVL21_FOOTER_ICON_OFF);
    ui_footer_layout(p, (float)OVL21_IMG_W, (float)OVL21_IMG_H);
    ui_widget_set_mode(p, 0);
    {
        float pos[2];
        pos[0] = 0.0f;
        pos[1] = OVL21_RAIL_Y0 + OVL21_RAIL_STEP * (float)idx;
        ui_widget_set_pos(p, pos);
    }
    ui_widget_set_layer(p, &s->layer_id);
    s->comp[idx] = p;
    s->comp_count++;
    s->comp_creates++;
    s->abi_check_ok = abi_ok;
    lb.n = 0; lb_s(&lb, "OVL21 WGT_CREATE"); lb_pair_u(&lb,"kind",1u); lb_pair_u(&lb,"idx",idx);
    lb_pair_x(&lb,"comp",(uint32_t)(uintptr_t)p);
    lb_pair_x(&lb,"icon",(uint32_t)(uintptr_t)(p + OVL21_FOOTER_ICON_OFF));
    lb_pair_x(&lb,"label",(uint32_t)(uintptr_t)(p + OVL21_FOOTER_LABEL_OFF));
    lb_pair_u(&lb,"abi",abi_ok); lb_pair_x(&lb,"val",(uint32_t)(uintptr_t)vt);
    lb_pair_u(&lb,"x",0u); lb_pair_u(&lb,"y",(uint32_t)(43u + 48u * idx)); lb_emit(&lb);
    return abi_ok ? 0 : -2;
}

static int create_hosts(struct ovl21_native_rt *s)
{
    uint32_t i; int rc;
    for (i = 0; i < OVL21_ICON_HOSTS; ++i) {
        rc = composite_create(s, i);
        if (rc != 0) return rc;
    }
    return 0;
}

static void destroy_composites(struct ovl21_native_rt *s)
{
    uint32_t i; struct o21_lb lb;
    for (i = 0; i < OVL21_ICON_HOSTS; ++i) {
        uint8_t *p = (uint8_t *)s->comp[i];
        if (!p) continue;
        ui_footer_dtor(p);
        ui_free(p);
        s->comp[i] = 0;
        s->comp_destroys++;
        s->comp_count--;
        lb.n = 0; lb_s(&lb, "OVL21 WGT_DESTROY"); lb_pair_u(&lb,"kind",1u); lb_pair_u(&lb,"idx",i); lb_emit(&lb);
    }
    s->comp_count = 0u;
}

static int preload_all_native(struct ovl21_native_rt *s)
{
    uint32_t i; a7c2_resource_view v; a7c2_status rc;
    struct o21_lb lb;
    for (i = 0; i < OVL21_NATIVE_SLOTS; ++i) {
        if (native_ensure_slot(s, i) != 0) return -10;
        s_zero(&v, (unsigned)sizeof(v));
        rc = a7c2_pack_cache_get(&s->pack, &s->cache, g_keys[i], &v);
        if (rc != A7C2_OK || !v.data) return -20;
        if (native_fill_slot(s, i, &v, i) != 0) return -30;
    }
    {
        a7c2_cache_stats cs;
        a7c2_pack_cache_get_stats(&s->cache, &cs);
        lb.n = 0; lb_s(&lb, "OVL21 NATIVE_CACHE");
        lb_pair_u(&lb,"native_slots",OVL21_NATIVE_SLOTS);
        lb_pair_u(&lb,"lookups",(uint32_t)cs.lookups); lb_pair_u(&lb,"hits",(uint32_t)cs.hits);
        lb_pair_u(&lb,"misses",(uint32_t)cs.misses); lb_pair_u(&lb,"evict",(uint32_t)cs.evictions);
        lb_pair_u(&lb,"valid",cs.valid_count); lb_pair_u(&lb,"maxvalid",cs.max_valid_count);
        lb_emit(&lb);
    }
    return 0;
}

static int native_fail_cleanup(struct ovl21_native_rt *s, uint32_t code)
{
    struct o21_lb lb;
    s->fail_count++; s->last_fail = code;
    destroy_composites(s);
    native_release_all(s);
    if (s->file.fd >= 0) { ovl18_file_close(&s->file); s->pack_closes++; }
    if (s->pack_valid) { a7c2_pack_close(&s->pack); s->pack_valid = 0u; }
    s_zero(&s->pack, (unsigned)sizeof(s->pack));
    s->active = 0u; s->visible = 0u; s->last_category = OVL21_NO_CATEGORY;
    lb.n = 0; lb_s(&lb, "OVL21 NATIVE_FAIL_CLOSED"); lb_pair_u(&lb,"code",code);
    lb_pair_u(&lb,"fails",s->fail_count); lb_pair_u(&lb,"comp_creates",s->comp_creates);
    lb_pair_u(&lb,"comp_destroys",s->comp_destroys); lb_pair_u(&lb,"img_creates",s->img_creates);
    lb_pair_u(&lb,"img_releases",s->img_releases); lb_pair_u(&lb,"opens",s->pack_opens);
    lb_pair_u(&lb,"closes",s->pack_closes); lb_pair_u(&lb,"fallback",1u);
    lb_emit(&lb);
    return (int)code;
}

/* ---------------- public integration API ----------------------------------- */
int ovl21_native_on(uint32_t unused_menu_layer_id, void *unused_menu_layer)
{
    struct ovl21_native_rt *s = s_state();
    struct o21_lb lb;
    a7c2_pack_io io; a7c2_status rc; int irc;
    (void)unused_menu_layer_id; (void)unused_menu_layer;
    if (s->magic != OVL21_NATIVE_MAGIC) {
        s_zero(s, (unsigned)sizeof(*s));
        s->magic = OVL21_NATIVE_MAGIC;
        s->last_category = OVL21_NO_CATEGORY;
        s->last_rail_cat = OVL21_NO_CATEGORY;
        s->file.fd = -1;
    }
    if (s->active) {
        lb.n = 0; lb_s(&lb, "OVL21 NATIVE_ON_DUP"); lb_pair_u(&lb,"cycle",s->on_count); lb_emit(&lb);
        return 0;
    }
    s->on_count++;
    s->visible = 0u; s->abi_check_ok = 0u;
    s->pack_valid = 0u; s->pack_size_ok = 0u; s->pack_sha_ok = 0u;
    s->pack_open_rc = s->pack_sha_rc = s->pack_parse_rc = s->pack_index_rc = 0xFFFFFFFFu;
    s->last_category = OVL21_NO_CATEGORY;
    lb.n = 0; lb_s(&lb, "OVL21 NATIVE_ON_BEGIN"); lb_pair_u(&lb,"cycle",s->on_count);
    lb_pair_u(&lb,"comp_creates",s->comp_creates); lb_pair_u(&lb,"comp_destroys",s->comp_destroys);
    lb_pair_u(&lb,"img_creates",s->img_creates); lb_pair_u(&lb,"img_releases",s->img_releases); lb_emit(&lb);

    if (s->file.fd >= 0) { ovl18_file_close(&s->file); s->pack_closes++; }
    s_zero(&s->file, (unsigned)sizeof(s->file)); s->file.fd = -1;
    s_zero(&s->pack, (unsigned)sizeof(s->pack));
    (void)a7c2_pack_cache_init(&s->cache);

    irc = ovl18_file_open(&s->file, OVL21_PACK_PATH);
    s->pack_open_rc = (uint32_t)irc;
    lb.n = 0; lb_s(&lb, "OVL21 FILE_OPEN"); lb_pair_u(&lb,"rc",(uint32_t)irc);
    lb_pair_u(&lb,"fd",(uint32_t)s->file.fd); lb_pair_u(&lb,"size",s->file.size);
    lb_pair_u(&lb,"errors",s->file.io_errors); lb_emit(&lb);
    if (irc != 0) return native_fail_cleanup(s, 1001u);
    s->pack_opens++;
    if (s->file.size != OVL21_PACK_SIZE) return native_fail_cleanup(s, 1010u);
    s->pack_size_ok = 1u;
    irc = ovl18_sha256_pack(&s->file, s->pack_sha);
    s->pack_sha_rc = (uint32_t)irc;
    lb.n = 0; lb_s(&lb, "OVL21 PACK_SHA"); lb_pair_u(&lb,"rc",(uint32_t)irc);
    lb_s(&lb," sha="); lb_hexbuf(&lb, s->pack_sha, 32u);
    lb_pair_u(&lb,"reads",s->file.read_calls); lb_pair_u(&lb,"bytes",s->file.read_bytes); lb_emit(&lb);
    if (irc != 0 || memcmp(s->pack_sha, g_pack_sha256, 32u) != 0) return native_fail_cleanup(s, 1011u);
    s->pack_sha_ok = 1u;

    io.ctx = &s->file; io.read_at = ovl18_file_read_at;
    rc = a7c2_pack_open(&s->pack, &io, s->file.size);
    s->pack_parse_rc = (uint32_t)(int32_t)rc;
    lb.n = 0; lb_s(&lb, "OVL21 PACK_OPEN"); lb_pair_u(&lb,"rc",(uint32_t)(int32_t)rc);
    lb_pair_u(&lb,"reads",s->file.read_calls); lb_pair_u(&lb,"bytes",s->file.read_bytes); lb_emit(&lb);
    if (rc != A7C2_OK) return native_fail_cleanup(s, 1020u);
    rc = a7c2_pack_validate_index(&s->pack);
    s->pack_index_rc = (uint32_t)(int32_t)rc;
    lb.n = 0; lb_s(&lb, "OVL21 PACK_INDEX"); lb_pair_u(&lb,"rc",(uint32_t)(int32_t)rc);
    lb_pair_u(&lb,"records",s->pack.header.record_count); lb_pair_u(&lb,"total",s->pack.header.total_size);
    lb_pair_x(&lb,"packcrc",s->pack.header.pack_crc32); lb_emit(&lb);
    if (rc != A7C2_OK) return native_fail_cleanup(s, 1021u);
    s->pack_valid = 1u;

    irc = ensure_native_layer(s);
    if (irc != 0) return native_fail_cleanup(s, 1100u + (uint32_t)(-irc));
    irc = create_hosts(s);
    if (irc != 0) return native_fail_cleanup(s, 1120u + (uint32_t)(-irc));
    irc = preload_all_native(s);
    if (irc != 0) return native_fail_cleanup(s, 1130u + (uint32_t)(-irc));

    if (!s->layer_activated) {
        ui_layer_set_active(s->overlay_layer, 1);
        s->layer_activated = 1u;
    }
    s->active = 1u; s->visible = 1u; s->last_category = OVL21_NO_CATEGORY;
    {
        a7c2_cache_stats cs;
        a7c2_pack_cache_get_stats(&s->cache, &cs);
        lb.n = 0; lb_s(&lb, "OVL21 NATIVE_ON_OK"); lb_pair_u(&lb,"on_count",s->on_count);
        lb_pair_u(&lb,"stage",0u); lb_pair_u(&lb,"comps",s->comp_count); lb_pair_u(&lb,"slots",s->img_count);
        lb_pair_u(&lb,"img_creates",s->img_creates); lb_pair_u(&lb,"img_releases",s->img_releases);
        lb_pair_u(&lb,"comp_creates",s->comp_creates); lb_pair_u(&lb,"comp_destroys",s->comp_destroys);
        lb_pair_u(&lb,"opens",s->pack_opens); lb_pair_u(&lb,"closes",s->pack_closes);
        lb_pair_u(&lb,"cache_valid",cs.valid_count); lb_pair_u(&lb,"cache_evict",(uint32_t)cs.evictions);
        lb_emit(&lb);
    }
    return 0;
}

void ovl21_native_off(const char *reason)
{
    struct ovl21_native_rt *s = s_state();
    struct o21_lb lb;
    (void)reason;
    if (s->magic != OVL21_NATIVE_MAGIC) return;
    if (!s->active && s->comp_count == 0u && s->img_count == 0u &&
        s->file.fd < 0 && !s->pack_valid) {
        lb.n = 0; lb_s(&lb, "OVL21 NATIVE_OFF_IDLE"); lb_pair_u(&lb,"off_count",s->off_count);
        lb_pair_u(&lb,"fails",s->fail_count); lb_emit(&lb);
        return;
    }
    s->off_count++;
    lb.n = 0; lb_s(&lb, "OVL21 NATIVE_OFF_BEGIN"); lb_pair_u(&lb,"off_count",s->off_count);
    lb_pair_u(&lb,"active",s->active); lb_pair_u(&lb,"comps",s->comp_count); lb_pair_u(&lb,"slots",s->img_count);
    lb_emit(&lb);
    destroy_composites(s);
    native_release_all(s);
    if (s->file.fd >= 0) { ovl18_file_close(&s->file); s->pack_closes++; }
    if (s->pack_valid) { a7c2_pack_close(&s->pack); s->pack_valid = 0u; }
    s_zero(&s->pack, (unsigned)sizeof(s->pack));
    s->active = 0u; s->visible = 0u; s->last_category = OVL21_NO_CATEGORY;
    {
        a7c2_cache_stats cs;
        a7c2_pack_cache_get_stats(&s->cache, &cs);
        lb.n = 0; lb_s(&lb, "OVL21 NATIVE_OFF_OK"); lb_pair_u(&lb,"off_count",s->off_count);
        lb_pair_u(&lb,"on_count",s->on_count); lb_pair_u(&lb,"img_creates",s->img_creates);
        lb_pair_u(&lb,"img_releases",s->img_releases); lb_pair_u(&lb,"comp_creates",s->comp_creates);
        lb_pair_u(&lb,"comp_destroys",s->comp_destroys); lb_pair_u(&lb,"opens",s->pack_opens);
        lb_pair_u(&lb,"closes",s->pack_closes); lb_pair_u(&lb,"fails",s->fail_count);
        lb_pair_u(&lb,"cache_valid",cs.valid_count); lb_pair_u(&lb,"cache_evict",(uint32_t)cs.evictions);
        lb_emit(&lb);
    }
}

void ovl21_native_hide(uint32_t why)
{
    struct ovl21_native_rt *s = s_state();
    uint32_t i; struct o21_lb lb;
    if (s->magic != OVL21_NATIVE_MAGIC || !s->active) return;
    for (i = 0; i < OVL21_ICON_HOSTS; ++i)
        if (s->comp[i]) ui_widget_set_mode(s->comp[i], 3);
    s->visible = 0u;
    lb.n = 0; lb_s(&lb, "OVL21 NATIVE_HIDE"); lb_pair_u(&lb,"why",why);
    lb_pair_u(&lb,"cat",s->last_category == OVL21_NO_CATEGORY ? 99u : s->last_category);
    lb_pair_u(&lb,"comps",s->comp_count); lb_emit(&lb);
}

int ovl21_native_resume(uint32_t why)
{
    struct ovl21_native_rt *s = s_state();
    uint32_t i; struct o21_lb lb;
    if (s->magic != OVL21_NATIVE_MAGIC || !s->active) return 0;
    if (s->comp_count != OVL21_ICON_HOSTS) return -1;
    for (i = 0; i < OVL21_ICON_HOSTS; ++i)
        if (s->comp[i]) ui_widget_set_mode(s->comp[i], 0);
    s->visible = 1u;
    if (s->overlay_layer) {
        ui_layer_set_clear(s->overlay_layer, 0);
        ui_layer_move_last(s->overlay_layer);
    }
    lb.n = 0; lb_s(&lb, "OVL21 NATIVE_RESUME"); lb_pair_u(&lb,"why",why);
    lb_pair_u(&lb,"cat",s->last_category == OVL21_NO_CATEGORY ? 99u : s->last_category);
    lb_pair_u(&lb,"comps",s->comp_count); lb_emit(&lb);
    return 0;
}

int ovl21_native_set_category(int category)
{
    struct ovl21_native_rt *s = s_state();
    uint32_t i, cat; struct o21_lb lb;
    if (s->magic != OVL21_NATIVE_MAGIC || !s->active || s->comp_count != OVL21_ICON_HOSTS) return -1;
    if (category < 0 || category > 7) return -2;
    cat = (uint32_t)category;
    if (cat == s->last_category) return 0;
    for (i = 0; i < OVL21_ICON_HOSTS; ++i) {
        const struct ovl21_cat_pair *p = &g_cat_pair[i];
        uint32_t idx = (i == cat) ? (uint32_t)p->selected : (uint32_t)p->normal;
        if (idx >= OVL21_NATIVE_SLOTS || !s->img[idx].created || !s->comp[i]) return -3;
        ui_footer_set_image(s->comp[i], s->img[idx].res_id);
    }
    s->last_category = cat;
    if (s->overlay_layer) {
        ui_layer_set_clear(s->overlay_layer, 0);
        ui_layer_move_last(s->overlay_layer);
    }
    (void)ui_graphics_update_resource;
    lb.n = 0; lb_s(&lb, "OVL21 RAIL_APPLY"); lb_pair_u(&lb,"cat",cat);
    lb_pair_u(&lb,"sel_key",(uint32_t)g_cat_pair[cat].selected);
    lb_pair_u(&lb,"nor_key",(uint32_t)g_cat_pair[cat].normal);
    lb_pair_u(&lb,"hosts",OVL21_ICON_HOSTS); lb_pair_u(&lb,"layer",s->layer_id); lb_emit(&lb);
    return 0;
}

void ovl21_native_raise(void)
{
    struct ovl21_native_rt *s = s_state();
    if (s->magic == OVL21_NATIVE_MAGIC && s->overlay_layer && s->layer_activated && s->active)
        ui_layer_move_last(s->overlay_layer);
}

int ovl21_native_is_active(void) { return s_state()->magic == OVL21_NATIVE_MAGIC && s_state()->active != 0u; }
int ovl21_native_is_visible(void) { return s_state()->magic == OVL21_NATIVE_MAGIC && s_state()->visible != 0u; }
uint32_t ovl21_native_last_fail(void) { return s_state()->magic == OVL21_NATIVE_MAGIC ? s_state()->last_fail : 0u; }
uint32_t ovl21_native_runtime_size(void) { return (uint32_t)sizeof(struct ovl21_native_rt); }