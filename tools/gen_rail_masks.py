#!/usr/bin/env python3
"""Generate ovl15 1 px reference-566 silhouette masks (no 2x2 downsampling).

Sidebar (8 x 48x48): trace the full-resolution 48x48 reference cell against
its dominant background at the OVL11 35% p99.5 distance threshold.  The
resulting 1 px binary mask is covered exactly by compact all-ones rectangles
(maximal-rectangle greedy set cover + redundancy prune); no per-pixel panels
and no runtime host image are generated.

Bottom bar: preserve the OVL11-passed L (wheel/page) and M1 (delete) traces;
for M2 keep only the three horizontal bar components of the reference and
exclude the adjacent question-mark component completely.  No ?/! glyph or
mask is emitted.

Dependencies: Python 3 + Pillow only (no numpy), deterministic byte output.
The reference frame is NOT included. Supply a locally obtained official UI
frame that you are entitled to use; generated headers are not for upload.
"""
from __future__ import annotations

import argparse
import hashlib
import math
from collections import Counter
from pathlib import Path

from PIL import Image



def percentile_nearest_linear(values, q):
    """Same linear percentile as numpy.percentile(values, q) for 1-D data."""
    s = sorted(values)
    if not s:
        return 0.0
    pos = (len(s) - 1) * q
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return float(s[lo])
    frac = pos - lo
    return float(s[lo]) * (1.0 - frac) + float(s[hi]) * frac


def greedy_row(mask):
    h = len(mask); w = len(mask[0])
    rem = [row[:] for row in mask]
    rects = []
    for y in range(h):
        x = 0
        while x < w:
            if not rem[y][x]:
                x += 1
                continue
            x2 = x
            while x2 + 1 < w and rem[y][x2 + 1]:
                x2 += 1
            y2 = y
            while y2 + 1 < h and all(rem[y2 + 1][xx] for xx in range(x, x2 + 1)):
                y2 += 1
            rects.append((x, y, x2 - x + 1, y2 - y + 1))
            for yy in range(y, y2 + 1):
                for xx in range(x, x2 + 1):
                    rem[yy][xx] = False
            x = x2 + 1
    return rects


def greedy_col(mask):
    h = len(mask); w = len(mask[0])
    rem = [row[:] for row in mask]
    rects = []
    for x in range(w):
        y = 0
        while y < h:
            if not rem[y][x]:
                y += 1
                continue
            y2 = y
            while y2 + 1 < h and rem[y2 + 1][x]:
                y2 += 1
            x2 = x
            while x2 + 1 < w and all(rem[yy][x2 + 1] for yy in range(y, y2 + 1)):
                x2 += 1
            rects.append((x, y, x2 - x + 1, y2 - y + 1))
            for yy in range(y, y2 + 1):
                for xx in range(x, x2 + 1):
                    rem[yy][xx] = False
            y = y2 + 1
    return rects


def best_greedy_strips(mask):
    a, b = greedy_row(mask), greedy_col(mask)
    return a if len(a) <= len(b) else b


def maximal_rects(mask):
    """All maximal axis-aligned all-ones rectangles inside mask."""
    h = len(mask); w = len(mask[0])
    rects = set()
    for y0 in range(h):
        minh = [0] * w
        for y in range(y0, h):
            row = mask[y]
            for x in range(w):
                minh[x] = (minh[x] + 1) if row[x] else 0
            for x1 in range(w):
                if not row[x1]:
                    continue
                mh = 10 ** 9
                for x2 in range(x1, w):
                    if not row[x2]:
                        break
                    if minh[x2] < mh:
                        mh = minh[x2]
                    top = y - mh + 1
                    # Keep only rectangles that cannot extend left/right/up.
                    if x1 > 0 and all(mask[yy][x1 - 1] for yy in range(top, y + 1)):
                        continue
                    if x2 + 1 < w and all(mask[yy][x2 + 1] for yy in range(top, y + 1)):
                        continue
                    if top > 0 and all(mask[top - 1][xx] for xx in range(x1, x2 + 1)):
                        continue
                    rects.add((x1, top, x2 - x1 + 1, mh))
    return sorted(rects, key=lambda r: (r[1], r[0], r[3], r[2]))


def compact_rect_cover(mask):
    """Greedy maximal-rectangle cover of a 1 px binary mask, then prune.

    Every returned rectangle lies wholly inside mask, and their union is
    pixel-exact equal to mask.  Panels are compact rectangles, never pixels.
    """
    h = len(mask); w = len(mask[0])
    rects = maximal_rects(mask)
    rem = [row[:] for row in mask]
    chosen = []
    remaining = sum(1 for row in rem for v in row if v)
    while remaining:
        best = None
        best_key = None
        for r in rects:
            x, y, rw, rh = r
            score = 0
            for yy in range(y, y + rh):
                rr = rem[yy]
                for xx in range(x, x + rw):
                    if rr[xx]:
                        score += 1
            if score <= 0:
                continue
            key = (score, rw * rh)
            if best_key is None or key > best_key:
                best_key = key
                best = r
        if best is None:
            raise RuntimeError("rect cover stalled")
        x, y, rw, rh = best
        chosen.append(best)
        for yy in range(y, y + rh):
            rr = rem[yy]
            for xx in range(x, x + rw):
                if rr[xx]:
                    rr[xx] = False
                    remaining -= 1
    # Remove any rectangle made redundant by later overlapping selections.
    changed = True
    while changed:
        changed = False
        for i in range(len(chosen)):
            cov = [[False] * w for _ in range(h)]
            for j, (x, y, rw, rh) in enumerate(chosen):
                if j == i:
                    continue
                for yy in range(y, y + rh):
                    for xx in range(x, x + rw):
                        cov[yy][xx] = True
            x, y, rw, rh = chosen[i]
            if all(cov[yy][xx] for yy in range(y, y + rh) for xx in range(x, x + rw)):
                chosen.pop(i)
                changed = True
                break
    # Exact union verification (fail closed if any algorithm error).
    cov = [[False] * w for _ in range(h)]
    for x, y, rw, rh in chosen:
        assert 0 <= x < w and 0 <= y < h and rw > 0 and rh > 0 and x + rw <= w and y + rh <= h
        for yy in range(y, y + rh):
            for xx in range(x, x + rw):
                assert mask[yy][xx], (x, y, rw, rh)
                cov[yy][xx] = True
    assert cov == mask, "rectangle cover is not pixel-exact"
    return sorted(chosen, key=lambda r: (r[1], r[0], r[3], r[2]))


def connected_components(mask):
    h = len(mask); w = len(mask[0])
    seen = [[False] * w for _ in range(h)]
    out = []
    for y in range(h):
        for x in range(w):
            if not mask[y][x] or seen[y][x]:
                continue
            stack = [(y, x)]
            seen[y][x] = True
            pts = []
            while stack:
                yy, xx = stack.pop()
                pts.append((yy, xx))
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        ny, nx = yy + dy, xx + dx
                        if 0 <= ny < h and 0 <= nx < w and mask[ny][nx] and not seen[ny][nx]:
                            seen[ny][nx] = True
                            stack.append((ny, nx))
            out.append(pts)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", type=Path, required=True,
                    help="your locally obtained 640x480 reference frame; not shipped")
    ap.add_argument("--out", type=Path, required=True,
                    help="output header path inside your working checkout")
    ap.add_argument("--factor", type=float, default=0.35,
                    help="distance threshold as fraction of per-cell p99.5 (OVL11 value 0.35)")
    a = ap.parse_args()
    im = Image.open(a.ref).convert("RGB")
    W, H = im.size
    if (W, H) != (640, 480):
        raise SystemExit(f"unexpected reference size {W}x{H}")
    px = im.load()
    arr = [[px[x, y] for x in range(W)] for y in range(H)]

    rail = []
    rail_masks = []
    for i in range(8):
        y0 = 43 + i * 48
        cell = [[arr[y0 + y][x] for x in range(48)] for y in range(48)]
        counts = Counter(c for row in cell for c in row)
        bg = sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[0][0]
        dist = [[math.sqrt(sum((cell[y][x][k] - bg[k]) ** 2 for k in range(3))) for x in range(48)] for y in range(48)]
        p995 = percentile_nearest_linear([dist[y][x] for y in range(48) for x in range(48)], 0.995)
        thr = p995 * a.factor
        mask = [[dist[y][x] > thr for x in range(48)] for y in range(48)]
        rects = compact_rect_cover(mask)
        rail.append((i, len(rects), thr, len([1 for row in mask for v in row if v])))
        rail_masks.append((mask, rects))

    # Bottom bar L/M1: unchanged from the OVL11 passing trace (bright > 64 on black).
    bot = {}
    for name, x0, y0, w, h in [("L", 278, 444, 31, 21), ("M1", 410, 442, 33, 26)]:
        mask = [[(sum(arr[y0 + y][x0 + x]) / 3.0) > 64.0 for x in range(w)] for y in range(h)]
        bot[name] = {"x": x0, "y": y0, "w": w, "h": h, "rects": best_greedy_strips(mask), "mask": mask}

    # Bottom M2: segment bright components in the reference ROI, keep only the
    # three horizontal bar components (height <= 4, within x449..465).  The
    # adjacent question-mark component (bbox x463..472, y448..468, height 21)
    # is excluded and never emitted.
    mx, my, mw, mh = 449, 443, 24, 25
    m2bright = [[(sum(arr[my + y][mx + x]) / 3.0) > 64.0 for x in range(mw)] for y in range(mh)]
    comps = connected_components(m2bright)
    bar_mask = [[False] * mw for _ in range(mh)]
    bar_info = []
    excluded_px = 0
    excluded_bbox = None
    for pts in comps:
        xs = [x for y, x in pts]; ys = [y for y, x in pts]
        bb = (min(xs), min(ys), max(xs), max(ys))
        width = bb[2] - bb[0] + 1; height = bb[3] - bb[1] + 1
        is_bar = (bb[2] <= 16 and height <= 4 and width >= 12)
        if is_bar:
            bar_info.append((bb, len(pts)))
            for yy, xx in pts:
                bar_mask[yy][xx] = True
        else:
            excluded_px += len(pts)
            if excluded_bbox is None:
                excluded_bbox = bb
            else:
                excluded_bbox = (min(excluded_bbox[0], bb[0]), min(excluded_bbox[1], bb[1]),
                                 max(excluded_bbox[2], bb[2]), max(excluded_bbox[3], bb[3]))
    if len(bar_info) != 3:
        raise SystemExit(f"M2 bar component filter found {len(bar_info)} bars, expected 3: {bar_info}")
    m2rects = best_greedy_strips(bar_mask)
    bot["M2"] = {"x": mx, "y": my, "w": mw, "h": mh, "rects": m2rects, "mask": bar_mask}

    names = ["L", "M1", "M2"]
    rail_total = sum(r[1] for r in rail)
    bot_total = sum(len(bot[n]["rects"]) for n in names)

    out = []
    out.append("/* Generated by tools/gen_rail_masks.py from reference page 566. */")
    out.append("/* Left: full 48x48, 1 px binary masks, no 2x2 downsampling, compact rectangles. */")
    out.append("/* Bottom M2: three horizontal bars only; adjacent reference question-mark component excluded. */")
    out.append("#ifndef ovl15_ICON_MASKS_H")
    out.append("#define ovl15_ICON_MASKS_H")
    out.append("#include <stdint.h>")
    out.append("typedef struct { int8_t x, y, w, h; } ovl15_mask_rect_t;")
    out.append(f"#define OVL15_RAIL_RECT_COUNT {rail_total}")
    out.append(f"#define OVL15_BOT_TRACE_COUNT {bot_total}")
    starts = []; cnts = []; pos = 0
    for _, n, _, _ in rail:
        starts.append(pos); cnts.append(n); pos += n
    out.append("static const short g_ovl15_rail_rect_start[8] = {" + ", ".join(map(str, starts)) + "};")
    out.append("static const unsigned char g_ovl15_rail_rect_count[8] = {" + ", ".join(map(str, cnts)) + "};")
    out.append("__attribute__((used, aligned(4))) static const ovl15_mask_rect_t g_ovl15_rail_rects[OVL15_RAIL_RECT_COUNT] = {")
    for i, n, thr, npix in rail:
        out.append(f"    /* cell {i}: {n} rects, {npix} px, full 48x48 1px trace, thr={thr:.2f} */")
        rects = rail_masks[i][1]
        for k in range(0, len(rects), 8):
            out.append("    " + ", ".join(f"{{{x},{y},{w},{h}}}" for x, y, w, h in rects[k:k+8]) + ",")
    out.append("};")
    bstarts = []; bcnts = []; pos = 0
    for nm in names:
        bstarts.append(pos); bcnts.append(len(bot[nm]["rects"])); pos += bcnts[-1]
    out.append("static const short g_ovl15_bot_rect_start[3] = {" + ", ".join(map(str, bstarts)) + "};")
    out.append("static const unsigned char g_ovl15_bot_rect_count[3] = {" + ", ".join(map(str, bcnts)) + "};")
    out.append("static const short g_ovl15_bot_origin_x[3] = {" + ", ".join(str(bot[n]["x"]) for n in names) + "};")
    out.append("static const short g_ovl15_bot_origin_y[3] = {" + ", ".join(str(bot[n]["y"]) for n in names) + "};")
    out.append("__attribute__((used, aligned(4))) static const ovl15_mask_rect_t g_ovl15_bot_rects[OVL15_BOT_TRACE_COUNT] = {")
    for nm in names:
        out.append(f"    /* {nm}: {len(bot[nm]['rects'])} rects, 1 px bright trace */")
        rects = bot[nm]["rects"]
        for k in range(0, len(rects), 8):
            out.append("    " + ", ".join(f"{{{x},{y},{w},{h}}}" for x, y, w, h in rects[k:k+8]) + ",")
    out.append("};")
    out.append("#endif")
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")

    print(f"wrote {a.out}: rail_rects={rail_total} bot_rects={bot_total} factor={a.factor}")
    for i, n, thr, npix in rail:
        print(f"  rail cell {i}: {n} rects, {npix} px, thr {thr:.2f}")
    for nm in names:
        print(f"  bot {nm}: {len(bot[nm]['rects'])} rects at ({bot[nm]['x']},{bot[nm]['y']})")
    print(f"  M2 bars={bar_info} excluded_question_px={excluded_px} excluded_bbox={excluded_bbox}")
    print("ref_sha256", hashlib.sha256(a.ref.read_bytes()).hexdigest())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
