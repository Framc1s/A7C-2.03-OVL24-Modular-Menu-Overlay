#!/usr/bin/env python3
"""Offline structural + RLC1 + budget audit of build/ovl24-parent-context/MenuOverlay_ovl24_parent_context.mod."""
from __future__ import annotations
import argparse, hashlib, json, re, struct
from pathlib import Path

SMOD_MAGIC = 0x444F4D53
RLC_MAGIC = 0x31434C52
EXPECT_OVL15_API = [
    0x06313789, 0x063137A5, 0x05E15629, 0x05E15603,
    0x05E155DD, 0x05E1572B, 0x0631376D,
]
# OVL18 verified relocated API table (same order as ovl18_api.S in this tree).
EXPECT_OVL18_API = [
    0x06317025,0x0631723d,0x06315423,0x0631544d,0x06327629,0x0633cbfd,
    0x06313801,0x06313751,0x063137c1,0x06313a77,0x06313d1d,0x0632cc49,
    0x0632c8eb,0x05e2ec95,0x05e2ebf3,0x05e2e971,0x05e2eb75,0x05e2e9bb,
    0x05e2eb65,0x0655df3b,0x0631086d,0x06310b51,0x0655a717,0x0655a857,
    0x0655a95b,0x0655aa07,0x0655a9eb,0x0655a881,0x0655a785,0x0634118d,
    0x06384ea5,0x06384eb5,0x05e0daf0,0x05e0fa40,0x05e0e3d0,0x05e09808,
    0x05e085f0,0x05e0faac,0x05e0a1ac,0x05e0d74c,0x05e4ce0d,0x05e4d423,
    0x05e4d3d5,0x15dcbb21,0x15dcbab9,0x15dcba49,0x15dcba25,0x06312dcb,
]
FORBIDDEN = {0x0631730D, 0x05E08C44, 0x065A02E9, 0x065A1895, 0x0718D210, 0x06318040, 0x0631804D}
OVL15F1_BASELINE = {
    0x06317025,0x0631723D,0x06315423,0x0631544D,0x06327629,0x0633CBFD,
    0x05E64271,0x05E646B3,0x05E641A9,0x05E64697,0x05E64173,0x05E159E1,
    0x05E16021,0x05E1556F,0x05E1564F,0x06313801,0x06313751,0x063138A1,
    0x0632CC49,0x0632C8EB,0x15A8A87D,0x15A8A025,0x0632CB0D,0x16158540,
    0x15A8A7E1,0x15A8A3BD,0x065C2361,0x065C2AC1,0x0659FFE1,0x062F05EF,
}

def fnv1a32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h

def parse_layout(path: Path) -> dict[str, int]:
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        m = re.match(r"#define\s+([A-Z0-9_]+)\s+0x([0-9a-fA-F]+)u", line)
        if m: out[m.group(1)] = int(m.group(2), 16)
    return out

def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mod", type=Path, required=True)
    ap.add_argument("--layout", type=Path, required=True)
    ap.add_argument("--bss", type=int, default=491520)
    a = ap.parse_args()
    errs: list[str] = []
    data = a.mod.read_bytes()
    lay = parse_layout(a.layout)
    magic, ver, flags, name, code_size, code_fnv, bss_size, on_off, off_off, hook_count = struct.unpack_from("<III32s6I", data, 0)
    code_start = 68 + hook_count * 40
    code_end = code_start + code_size
    if magic != SMOD_MAGIC or ver != 2: errs.append("SMOD magic/version")
    if flags != 4: errs.append(f"flags != RELOC only: {flags:#x}")
    if hook_count != 1: errs.append(f"hook_count != 1: {hook_count}")
    if bss_size != a.bss: errs.append(f"bss {bss_size} != {a.bss}")
    if a.bss != 491520: errs.append(f"OVL24 BSS reservation expected 491520, got {a.bss}")
    if code_size > 524288 or bss_size > 491520 or code_size + bss_size >= 614400:
        errs.append(f"budget gate exceeded code={code_size} bss={bss_size}")
    if on_off != off_off or not (on_off & 1) or on_off >= code_size: errs.append("bad on/off offsets")
    if code_end > len(data): errs.append("code exceeds file")
    if errs:
        print(json.dumps({"ok": False, "errors": errs}, indent=2)); return 1
    code = data[code_start:code_end]
    if fnv1a32(code) != code_fnv: errs.append("code FNV mismatch")
    modname = name.split(b"\0",1)[0].decode("ascii", "replace")
    if modname != "A7CII OVL24 Parent Context": errs.append(f"unexpected mod name {modname!r}")
    target, psz, fix, orig, tmpl = struct.unpack_from("<IBB2x16s16s", data, 68)
    if target != 0x0659FFD6: errs.append(f"hook target {target:#x}")
    if psz != 10 or orig[:10].hex() != "90b583b000af04467960": errs.append("hook original bytes / size")
    if fix != 6: errs.append(f"hook fixup {fix}")
    q = code_end
    rlc = None
    if q + 8 <= len(data):
        rm, nlib, nrel = struct.unpack_from("<IHH", data, q); q += 8
        if rm != RLC_MAGIC: errs.append("RLC1 magic")
        libs = []
        for _ in range(nlib):
            lo, hi, nm = struct.unpack_from("<II24s", data, q); q += 32
            libs.append((lo, hi, nm.split(b"\0")[0].decode("ascii", "replace")))
        rels = {}
        for _ in range(nrel):
            (w,) = struct.unpack_from("<I", data, q); q += 4
            rels[w & 0xFFFFFF] = {"lib": w >> 24, "value": struct.unpack_from("<I", code, w & 0xFFFFFF)[0]}
        rlc = {"nlib": nlib, "nrel": nrel, "libs": libs, "rels": rels}
        if q + 4 > len(data): errs.append("RLC1 truncated")
        else:
            (rfnv,) = struct.unpack_from("<I", data, q); q += 4
            if rfnv != fnv1a32(data[code_end:q-4]): errs.append("RLC1 FNV mismatch")
            if q != len(data): errs.append(f"trailing bytes after RLC1: {len(data)-q}")
    else:
        errs.append("missing RLC1")
    if rlc:
        if rlc["nlib"] != 2 or rlc["nrel"] != 88:
            errs.append(f"RLC1 expected nlib=2 nrel=88 (85 OVL22 baseline + 3 OVL24 TextSprite API words), got nlib={rlc['nlib']} nrel={rlc['nrel']}")
        values = [r["value"] for r in rlc["rels"].values()]
        for off, r in rlc["rels"].items():
            if r["value"] in FORBIDDEN: errs.append(f"forbidden reloc value at {off:#x}: {r['value']:#x}")
            if not any(lo <= r["value"] < hi for lo, hi, _ in rlc["libs"]):
                errs.append(f"reloc value outside libraries at {off:#x}: {r['value']:#x}")
        missing_base = sorted(OVL15F1_BASELINE - set(values))
        if missing_base: errs.append(f"missing OVL15F1 baseline reloc words: {[hex(x) for x in missing_base]}")
        # OVL20 widget API table
        widget_off = lay.get("OVL15_WIDGET_API_ELF_OFF")
        if widget_off is None: errs.append("layout missing OVL15_WIDGET_API_ELF_OFF")
        else:
            for i, want in enumerate(EXPECT_OVL15_API):
                got = rlc["rels"].get(widget_off + 4*i, {}).get("value")
                if got != want: errs.append(f"ovl15_widget_api[{i}] ref VA {got} != {want:#x}")
        # OVL18 relocated native API table
        native_off = lay.get("OVL21_NATIVE_API_ELF_OFF")
        if native_off is None: errs.append("layout missing OVL21_NATIVE_API_ELF_OFF")
        else:
            for i, want in enumerate(EXPECT_OVL18_API):
                got = rlc["rels"].get(native_off + 4*i, {}).get("value")
                if got != want: errs.append(f"ovl18_api[{i}] at {native_off+4*i:#x}: {got} != {want:#x}")
            for i in range(len(EXPECT_OVL18_API)):
                if native_off + 4*i not in rlc["rels"]: errs.append(f"ovl18_api[{i}] not relocated")
        # OVL24 synchronous text rasterisation API table (libObj).
        text_off = lay.get("OVL24_TEXT_API_ELF_OFF")
        if text_off is None: errs.append("layout missing OVL24_TEXT_API_ELF_OFF")
        else:
            for i, want in enumerate ((0x06326A23, 0x06325883, 0x063263B5)):
                got = rlc["rels"].get(text_off + 4*i, {}).get("value")
                if got != want: errs.append(f"ovl24_text_api[{i}] at {text_off+4*i:#x}: {got} != {want:#x}")
        # Internal data/address words must never be relocated.
        for sym in ("OVL15_IMAGE_ELF_OFF", "OVL15_GRID_TILES_ELF_OFF", "OVL15_GRID_DESCS_ELF_OFF",
                    "OVL15_BOT_RECTS_ELF_OFF", "OVL21_KEYS_ELF_OFF", "OVL21_PACK_SHA_ELF_OFF",
                    "OVL21_SHA_K_ELF_OFF", "OVL21_NATIVE_RT_BYTES_OFF"):
            off = lay.get(sym)
            if off is not None and off in rlc["rels"]:
                errs.append(f"{sym} address/data word was relocated (internal pointer leakage)")
    rt_bytes = None
    rt_off = lay.get("OVL21_NATIVE_RT_BYTES_OFF")
    if rt_off is not None and rt_off + 4 <= len(code):
        rt_bytes = struct.unpack_from("<I", code, rt_off)[0]
        if rt_bytes != 43712:
            errs.append(f"native runtime sizeof mismatch: {rt_bytes} != 43712")
        if rt_bytes + 8 > 65536:
            errs.append(f"native runtime {rt_bytes}+8 exceeds 64 KiB carve-out")
    else:
        errs.append("could not read g_ovl21_native_rt_bytes")
    br_bytes = None
    br_off = lay.get("OVL24_BRIDGE_RT_BYTES_OFF")
    if br_off is not None and br_off + 4 <= len(code):
        br_bytes = struct.unpack_from("<I", code, br_off)[0]
        if br_bytes + 8 > 32768:
            errs.append(f"bridge runtime {br_bytes}+8 exceeds 32 KiB carve-out")
    else:
        errs.append("could not read g_ovl22_bridge_rt_bytes")
    print(json.dumps({
        "ok": not errs, "errors": errs, "mod_size": len(data),
        "mod_sha256": hashlib.sha256(data).hexdigest(), "name": modname,
        "code_size": code_size, "code_fnv1a32": f"{code_fnv:08x}",
        "bss_size": bss_size, "legacy_ovl20_bss": 393216,
        "ovl21_native_bss_reserved": 65536,
        "ovl21_native_runtime_bytes": rt_bytes,
        "ovl21_native_bss_headroom": (65536 - rt_bytes - 8) if rt_bytes is not None else None,
        "ovl24_bridge_bss_reserved": 32768,
        "ovl24_bridge_runtime_bytes": br_bytes,
        "ovl24_bridge_bss_headroom": (32768 - br_bytes - 8) if br_bytes is not None else None,
        "code_plus_bss": code_size + bss_size, "budget_max": 614400,
        "rlc1": None if not rlc else {
            "nlib": rlc["nlib"], "nrel": rlc["nrel"],
            "libs": [{"name": n, "lo": f"{lo:08x}", "hi": f"{hi:08x}"} for lo, hi, n in rlc["libs"]],
            "ovl18_api_relocated": [rlc["rels"].get((lay.get("OVL21_NATIVE_API_ELF_OFF") or 0) + 4*i, {}).get("value") for i in range(len(EXPECT_OVL18_API))],
        },
    }, indent=2))
    return 0 if not errs else 1

if __name__ == "__main__":
    raise SystemExit(main())