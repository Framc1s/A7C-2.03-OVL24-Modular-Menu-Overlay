#!/usr/bin/env python3
"""Read-only integrity, hygiene, link and image-metadata check for this release.

Run from anywhere:  python tools/verify_release.py
Exit 0 only if the manifest, SHA256SUMS, file set, link targets, image metadata,
archive/executable signatures and privacy heuristics all pass. This tool never
writes, deletes, opens USB or touches a camera/driver. It is a release-hygiene
check, not a substitute for legal review or a guarantee of non-infringement.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
import sys
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
MANIFEST_NAME = "RELEASE_MANIFEST.json"
SUMS_NAME = "SHA256SUMS"
META_NAMES = {MANIFEST_NAME, SUMS_NAME}
MAX_FILE_BYTES = 1_000_000
MAX_TOTAL_BYTES = 8 * 1024 * 1024
FORBIDDEN_DIRS = {".git", "__pycache__", "node_modules", ".venv", "venv", "nflasha", "nflash", "build"}
FORBIDDEN_SUFFIXES = {
    ".bin", ".dat", ".mod", ".pack", ".ttf", ".ltt", ".otf", ".exe", ".dll", ".sys",
    ".inf", ".img", ".iso", ".elf", ".o", ".a", ".so", ".zip", ".7z", ".rar",
    ".tar", ".gz", ".bz2", ".xz", ".pyc", ".rgba4444",
}
# Final public policy after the 2026-12-21 licence review: no raster assets.
# This deliberately fails closed if a future contributor adds one without updating
# the policy and review record. Metadata stripping alone is not a redistribution right.
IMAGE_SUFFIXES = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".tif", ".tiff"}
FORBIDDEN_PATHS = {
    "source/a7c-menu-overlay/src/ovl24-parent-context-fix1/ovl15_icon_masks.h",
    "source/a7c-menu-overlay/src/ovl24-parent-context-fix1/ovl24_badge_digit_rects.h",
    "source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl15_icon_masks.h",
    "source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl24_badge_digit_rects.h",
}
FORBIDDEN_PREFIXES = ("assets/qemu/", "assets/demo/")
# The fix2 source needs this one tracked compile stub under a directory named
# "build". Every other build/ path (local compiler outputs) stays forbidden.
ALLOWED_BUILD_INPUTS = {
    "source/a7c-menu-overlay/build/include/gnu/stubs-soft.h",
}
# Two files carry the whole fix2 semantic change. Their hashes tie the public
# source tree to the fix2 build that produced 2210e24a...c189b6.
SOURCE_SYNC_EXPECTED = {
    "source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl15_fullmenu.h":
        "75ec4b3715bd473d4395c8718d6fb27230ed7ff5beda093c6c711d16b953d733",
    "source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl22_bridge.c":
        "53b9f89391ff78109c067a2b0dd663ab99cc703ad104756429b0a95ade602f8d",
}
EXPECTED_PINS = {
    "fix2_mod": (104760, "2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6"),
    "fix2_bundle": (130396, "b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9"),
    "pack_unchanged": (84032, "55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc"),
    "core": (11032, "f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af"),
    "req": (1168, "e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65"),
    "guard": (13436, "b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5"),
}
TEXT_SUFFIXES = {
    ".md", ".txt", ".json", ".c", ".h", ".s", ".sh", ".py", ".ld", ".log",
    ".tsv", ".csv", ".yml", ".yaml", ".ps1", ".diff",
}
MAGIC_NESTED_OR_BINARY = {
    b"PK\x03\x04": "ZIP archive",
    b"PK\x05\x06": "ZIP empty archive",
    b"\x1f\x8b": "gzip stream",
    b"7z\xbc\xaf\x27\x1c": "7z archive",
    b"Rar!\x1a\x07": "RAR archive",
    b"\xfd7zXZ\x00": "xz stream",
    b"BZh": "bzip2 stream",
    b"\x7fELF": "ELF binary",
    b"MZ": "PE/Windows binary",
    b"\x00\x01\x00\x00": "TrueType font",
    b"OTTO": "OpenType font",
    b"wOFF": "WOFF font",
    b"wOF2": "WOFF2 font",
}
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)\n]+)\)")

# Construct markers by concatenation so this checker's own source does not contain
# the private path prefixes it is looking for.
WIN_USER_PREFIX = "C:" + "[\\\\/]" + "Us" + "ers" + "[\\\\/]"
PRIVATE_RES = [
    ("windows-user-path", re.compile("(?i)" + WIN_USER_PREFIX + r"(?!<|%|\$|\{)[^\\/\s\"'<>]+")),
    ("wsl-user-path", re.compile(r"(?i)/" + "mnt/" + r"[a-z]/" + "Us" + r"ers/[^/\s\"'<>]+")),
    ("unix-home-path", re.compile(r"(?<![\w.])/" + "ho" + r"me/[^/\s\"'<>]+")),
    ("appdata-path", re.compile(r"(?i)AppData[\\/]+(?:Local|Roaming)")),
    ("file-uri", re.compile(r"(?i)" + "fi" + "le://" + r"(?:/[A-Za-z]:|/)?[^\s\"'<>]+")),
    ("local-hostname", re.compile(r"(?i)\b(?:LAPTOP|DESKTOP)-[A-Z0-9]{5,}\b")),
    ("private-key", re.compile(r"-----BEGIN (?:RSA |EC |OPENSSH |DSA |PGP )?PRIVATE KEY-----")),
    ("github-token", re.compile(r"\b(?:gh[pousr]_[A-Za-z0-9_]{20,}|github_pat_[A-Za-z0-9_]{20,})\b")),
    ("api-key", re.compile(r"\b(?:sk-[A-Za-z0-9_-]{20,}|AKIA[A-Z0-9]{16}|ASIA[A-Z0-9]{16})\b")),
    ("jwt", re.compile(r"\beyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,}\b")),
    ("cookie-auth", re.compile(r"(?i)\b(?:set-cookie|authorization|bearer|api[_-]?key|access[_-]?token|refresh[_-]?token|client[_-]?secret|password|passwd)\b\s*[:=]")),
    ("session-job-id", re.compile(r"(?i)\b(?:session|conversation|thread|run|task|job|trace|span|request|tool)[_-]?(?:id|uuid|key)\b\s*[:=]\s*[\"']?[A-Za-z0-9_.:-]{4,}")),
    ("uuid-like", re.compile(r"(?i)\b[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\b")),
    ("usb-instance-suffix", re.compile(r"(?i)USB\\VID_[0-9A-F]{4}&PID_[0-9A-F]{4}\\(?!<|\.\.\.)[A-Za-z0-9&._-]{4,}")),
    ("usb-chassis-instance", re.compile(r"(?<![0-9A-Fa-f])[0-9]+&[0-9A-Fa-f]{5,}&[0-9]+&[0-9]+(?![0-9A-Fa-f])")),
    ("private-ipv4", re.compile(r"\b(?:10(?:\.\d{1,3}){3}|192\.168(?:\.\d{1,3}){2}|172\.(?:1[6-9]|2\d|3[01])(?:\.\d{1,3}){2}|127(?:\.\d{1,3}){3})\b")),
    ("localhost-port", re.compile(r"(?i)\b(?:localhost|0\.0\.0\.0):\d{2,5}\b")),
    ("email", re.compile(r"(?i)\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}\b")),
]
INTERNAL_MARKERS = [
    ("internal-workspace-name", bytes.fromhex("6b696d69")),
    ("harness-profile", bytes.fromhex("2e6473682d")),
    ("harness-config", bytes.fromhex("6473682d636f6e666967")),
    ("harness-relaunch", bytes.fromhex("6473685f72656c61756e6368")),
    ("internal-harness-marker", b"Deep" + b"Seek " + b"Harness"),
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def category_of(rel: str) -> str:
    top = rel.split("/", 1)[0]
    if rel in META_NAMES:
        return "metadata"
    if rel == ".gitignore":
        return "meta"
    if top == "docs" or rel in {"README.md", "VISUAL_SPEC.md", "RELEASE_AUDIT.md", "LICENSE", "NOTICE.md", "THIRD_PARTY_NOTICES.md"} or top == "LICENSES":
        return "docs"
    if top in {"source", "tools", "assets", "evidence"}:
        return top
    return "other"


def check_text_links(md_path: Path, errors: list[str]) -> int:
    text = md_path.read_text(encoding="utf-8")
    text = re.sub(r"```.*?```", "", text, flags=re.S)
    n = 0
    for raw in LINK_RE.findall(text):
        target = raw.strip()
        if target.startswith("<") and target.endswith(">"):
            target = target[1:-1].strip()
        if not target or target.startswith(("#", "http://", "https://", "mailto:", "data:")):
            continue
        target = target.split("#", 1)[0].split("?", 1)[0]
        if not target or "://" in target or target.startswith("{{") or target.startswith("<"):
            continue
        target = unquote(target).replace("\\", "/")
        dest = (md_path.parent / target).resolve()
        try:
            dest.relative_to(ROOT.resolve())
        except ValueError:
            errors.append(f"markdown link escapes release root: {md_path.relative_to(ROOT)} -> {target}")
            continue
        n += 1
        if not dest.exists():
            errors.append(f"broken markdown link: {md_path.relative_to(ROOT)} -> {target}")
    return n


def jpeg_metadata(b: bytes) -> list[str]:
    """Walk JPEG markers; reject metadata/application/comment segments and trailing data."""
    problems: list[str] = []
    if not b.startswith(b"\xff\xd8"):
        return ["not a JPEG start"]
    i = 2
    seen_scan = False
    while i < len(b):
        if b[i] != 0xFF:
            return problems + [f"JPEG marker desync at {i}"]
        while i < len(b) and b[i] == 0xFF:
            i += 1
        if i >= len(b):
            return problems + ["JPEG truncated marker"]
        marker = b[i]
        i += 1
        if marker in (0xD8, 0xD9):
            if marker == 0xD9:
                if i != len(b):
                    problems.append(f"JPEG trailing data after EOI: {len(b)-i} bytes")
                if not seen_scan:
                    problems.append("JPEG EOI without scan")
                return problems
            continue
        if 0xD0 <= marker <= 0xD7 or marker == 0x01:
            continue
        if marker == 0xDA:
            seen_scan = True
            eoi = b.find(b"\xff\xd9", i)
            if eoi < 0:
                return problems + ["JPEG missing EOI after scan"]
            i = eoi + 2
            if i != len(b):
                problems.append(f"JPEG trailing data after EOI: {len(b)-i} bytes")
            return problems
        if i + 2 > len(b):
            return problems + ["JPEG truncated segment length"]
        seglen = struct.unpack(">H", b[i:i+2])[0]
        if seglen < 2 or i + seglen > len(b):
            return problems + ["JPEG invalid segment length"]
        payload = b[i+2:i+seglen]
        if marker == 0xE0:
            # Only a bare JFIF APP0 header is tolerated. EXIF is APP1, XMP/ICC are APP1/APP2.
            if not payload.startswith(b"JFIF\x00"):
                problems.append("JPEG APP0 is not a bare JFIF header")
        elif 0xE0 <= marker <= 0xEF or marker == 0xFE:
            problems.append(f"JPEG metadata/application segment present: FF{marker:02X}")
        i += seglen
    return problems + ["JPEG missing EOI"]


def png_metadata(b: bytes) -> list[str]:
    """Walk PNG chunks; only critical image chunks (plus PLTE) are accepted here."""
    problems: list[str] = []
    if not b.startswith(b"\x89PNG\r\n\x1a\n"):
        return ["not a PNG signature"]
    i = 8
    seen_iend = False
    while i + 12 <= len(b):
        n = struct.unpack(">I", b[i:i+4])[0]
        typ = b[i+4:i+8]
        if not all(65 <= c <= 90 or 97 <= c <= 122 for c in typ):
            problems.append(f"invalid PNG chunk type at {i}")
            break
        if i + 12 + n > len(b):
            problems.append("truncated PNG chunk")
            break
        if typ not in {b"IHDR", b"PLTE", b"IDAT", b"IEND"}:
            problems.append(f"PNG ancillary/metadata chunk present: {typ.decode('latin1')}")
        i += 12 + n
        if typ == b"IEND":
            seen_iend = True
            break
    if not seen_iend:
        problems.append("PNG missing IEND")
    elif i != len(b):
        problems.append(f"PNG trailing data after IEND: {len(b)-i} bytes")
    return problems


def main() -> int:
    errors: list[str] = []
    warnings: list[str] = []
    manifest_path = ROOT / MANIFEST_NAME
    sums_path = ROOT / SUMS_NAME
    if not manifest_path.is_file() or not sums_path.is_file():
        print(f"FAIL: {MANIFEST_NAME} and/or {SUMS_NAME} are missing", file=sys.stderr)
        return 2
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as exc:
        print(f"FAIL: manifest JSON: {exc}", file=sys.stderr)
        return 2

    listed: dict[str, dict] = {}
    for item in manifest.get("files", []):
        rel = item.get("path", "")
        if not isinstance(rel, str) or rel.startswith("/") or ".." in Path(rel).parts or "\\" in rel:
            errors.append(f"unsafe manifest path: {rel!r}")
            continue
        if rel in listed:
            errors.append(f"duplicate manifest path: {rel}")
        listed[rel] = item
        p = ROOT / rel
        if not p.is_file():
            errors.append(f"manifest file missing: {rel}")
            continue
        actual_size = p.stat().st_size
        actual_sha = sha256_file(p)
        if actual_size != item.get("bytes"):
            errors.append(f"size mismatch: {rel} (manifest {item.get('bytes')} vs actual {actual_size})")
        if actual_sha != item.get("sha256"):
            errors.append(f"sha256 mismatch: {rel}")
        if item.get("category") != category_of(rel):
            errors.append(f"category mismatch: {rel} ({item.get('category')} != {category_of(rel)})")
        if actual_size > MAX_FILE_BYTES:
            errors.append(f"file too large ({actual_size}): {rel}")

    actual_files = {p.relative_to(ROOT).as_posix() for p in ROOT.rglob("*") if p.is_file() and p.name != SUMS_NAME}
    want = set(listed) | (META_NAMES - {SUMS_NAME})
    for rel in sorted(actual_files - want):
        errors.append(f"unlisted file (not in manifest): {rel}")
    for rel in sorted(want - actual_files):
        errors.append(f"listed/required metadata file absent on disk: {rel}")

    categories: dict[str, dict] = {}
    for rel, item in listed.items():
        cat = item.get("category", "?")
        c = categories.setdefault(cat, {"files": 0, "bytes": 0})
        c["files"] += 1
        c["bytes"] += item.get("bytes", 0)
    if manifest.get("categories") != categories:
        errors.append("manifest categories totals inconsistent")
    payload_bytes = sum(item.get("bytes", 0) for item in listed.values())
    total_files = len(listed) + 2
    total_bytes = payload_bytes + manifest_path.stat().st_size + sums_path.stat().st_size
    pt = manifest.get("package_totals", {})
    if pt.get("payload_files") != len(listed) or pt.get("payload_bytes") != payload_bytes:
        errors.append("manifest package_totals payload count/bytes inconsistent")
    if pt.get("total_files") != total_files or pt.get("total_bytes") != total_bytes:
        errors.append(f"manifest package_totals total inconsistent (expected {total_files}/{total_bytes})")
    if total_bytes > MAX_TOTAL_BYTES:
        errors.append(f"release payload exceeds {MAX_TOTAL_BYTES} bytes: {total_bytes}")

    sums: dict[str, str] = {}
    for i, line in enumerate(sums_path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip():
            continue
        m = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if not m:
            errors.append(f"SHA256SUMS:{i}: expected '<64hex>  <relative path>'")
            continue
        sums[m.group(2)] = m.group(1)
    expected_sum_paths = set(listed) | {MANIFEST_NAME}
    if set(sums) != expected_sum_paths:
        for rel in sorted(expected_sum_paths - set(sums)):
            errors.append(f"SHA256SUMS missing: {rel}")
        for rel in sorted(set(sums) - expected_sum_paths):
            errors.append(f"SHA256SUMS unexpected entry: {rel}")
    for rel, h in sums.items():
        p = ROOT / rel
        if p.is_file() and sha256_file(p) != h:
            errors.append(f"SHA256SUMS mismatch: {rel}")

    md_files: list[Path] = []
    scanned_text = scanned_image = nested_or_binary = 0
    for rel in sorted(actual_files | {SUMS_NAME}):
        p = ROOT / rel
        parts = Path(rel).parts
        for part in parts[:-1]:
            if part.lower() in FORBIDDEN_DIRS:
                if part.lower() == "build" and rel in ALLOWED_BUILD_INPUTS:
                    continue
                errors.append(f"forbidden directory in package: {part} ({rel})")
        if rel in FORBIDDEN_PATHS or rel.startswith(FORBIDDEN_PREFIXES):
            errors.append(f"removed official-derived/private-review material present: {rel}")
        if p.suffix.lower() in FORBIDDEN_SUFFIXES:
            errors.append(f"forbidden file suffix: {rel}")
        if re.search(r"(?i)(^|/)(nflash|nflasha|full-project-handoff).*", rel):
            errors.append(f"forbidden backup/handoff name: {rel}")
        b = p.read_bytes()
        # Content type sniffing, not just suffix validation.
        for magic, label in MAGIC_NESTED_OR_BINARY.items():
            if b.startswith(magic):
                errors.append(f"binary/nested-archive magic ({label}) in: {rel}")
                nested_or_binary += 1
                break
        # Embedded compressed stream signatures in text or opaque payload.
        for magic, label in [(b"PK\x03\x04", "ZIP local header"), (b"\x1f\x8b\x08", "gzip stream"),
                             (b"7z\xbc\xaf\x27\x1c", "7z archive"), (b"Rar!\x1a\x07", "RAR archive")]:
            if magic in b[16:]:
                errors.append(f"embedded archive signature ({label}) in: {rel}")
                break
        if p.suffix.lower() in IMAGE_SUFFIXES:
            scanned_image += 1
            errors.append(f"raster image present under current no-image public policy: {rel}")
            try:
                if p.suffix.lower() in {".jpg", ".jpeg"}:
                    probs = jpeg_metadata(b)
                elif p.suffix.lower() == ".png":
                    probs = png_metadata(b)
                else:
                    probs = ["unsupported raster type under policy"]
            except Exception as exc:
                probs = [f"image structural parse error: {exc}"]
            for prob in probs:
                errors.append(f"image metadata/content: {rel}: {prob}")
            continue
        if p.suffix.lower() in TEXT_SUFFIXES or p.name in (".gitignore", "LICENSE", "NOTICE", SUMS_NAME, MANIFEST_NAME):
            try:
                text = b.decode("utf-8-sig")
            except UnicodeDecodeError as exc:
                errors.append(f"invalid UTF-8 text: {rel}: {exc}")
                continue
            scanned_text += 1
            for name, rx in PRIVATE_RES:
                for m in rx.finditer(text):
                    line = text.count("\n", 0, m.start()) + 1
                    errors.append(f"privacy pattern {name} in {rel}:{line}: {m.group(0)[:100]!r}")
            for name, marker in INTERNAL_MARKERS:
                idx = b.find(marker)
                if idx >= 0:
                    line = b.count(b"\n", 0, idx) + 1
                    errors.append(f"privacy marker {name} in {rel}:{line}")
            if p.suffix.lower() == ".json":
                try:
                    json.loads(text)
                except Exception as exc:
                    errors.append(f"invalid JSON: {rel}: {exc}")
            if p.suffix.lower() == ".md":
                md_files.append(p)
            continue
        # Unknown non-image type: fail closed unless explicitly reviewed as text.
        errors.append(f"unreviewed binary/unknown file type: {rel} ({p.suffix or 'no suffix'})")

    link_count = 0
    for md in md_files:
        link_count += check_text_links(md, errors)

    st = manifest.get("status", {})
    # Current version: fix2 is whatever the owner reported at 17:54; the package
    # only records that report and must not invent host receipts or item results.
    if st.get("current_version") != "fix2":
        errors.append("manifest status must say current_version=fix2")
    if st.get("fix2_owner_confirmed_real_device_passed") is not True:
        errors.append("manifest status must record the owner's fix2 real-device pass report")
    if st.get("fix2_owner_confirmed_at") != "2026-12-21T17:54:00+08:00":
        errors.append("manifest status must record the owner's fix2 confirmation time (2026-12-21T17:54:00+08:00)")
    if st.get("fix2_host_install_receipt_provided") is not False:
        errors.append("manifest status must say fix2_host_install_receipt_provided=false (no receipt was provided)")
    if st.get("fix2_per_item_results_provided") is not False:
        errors.append("manifest status must say fix2_per_item_results_provided=false (no itemized results were provided)")
    if st.get("fix2_semantic_changed_lines") != 5:
        errors.append("manifest status must record fix2_semantic_changed_lines=5")
    # fix1 remains history: installed, UI/1-5 verified, left/right failed.
    if st.get("fix1_real_device_verified") is not False:
        errors.append("manifest status must say fix1_real_device_verified=false (fix1 overall is not real-device GO)")
    if st.get("fix1_installed_on_camera") is not True:
        errors.append("manifest status must say fix1_installed_on_camera=true")
    if st.get("fix1_install_sent") is not True or st.get("fix1_install_used") != 1:
        errors.append("manifest status must say fix1_installed_on_camera=true; fix1_install_sent=true and fix1_install_used=1")
    if st.get("fix1_owner_confirmed_installed") is not True:
        errors.append("manifest status must record owner-confirmed fix1 installation")
    if st.get("fix1_owner_ui_and_1_to_5_badges_verified") is not True:
        errors.append("manifest status must record owner-confirmed UI and 1-5 badges")
    if st.get("fix1_left_right_keys_still_reversed") is not True:
        errors.append("manifest status must record that left/right keys are still reversed")
    if st.get("fix1_update_deployment_attempts") != 2:
        errors.append("manifest status must record both fix1 update deployments (00:19 and 07:27)")
    first = st.get("fix1_first_deployment_attempt", {})
    if first.get("install_sent") is not False or first.get("install_used") != 0:
        errors.append("manifest status must keep the earlier 00:19 attempt as install_sent=false/install_used=0")
    latest = st.get("fix1_latest_deployment", {})
    if latest.get("install_sent") is not True or latest.get("install_used") != 1:
        errors.append("manifest status must record the 07:27 update deployment as the only fix1 install")
    policy = manifest.get("license", {})
    if policy.get("project_original") != "PolyForm-Noncommercial-1.0.0":
        errors.append("manifest license.project_original must record PolyForm-Noncommercial-1.0.0")
    if policy.get("unified_relicense") is not False:
        errors.append("manifest license.unified_relicense must be false")
    if policy.get("official_derived_images_or_pixel_tables_included") is not False:
        errors.append("manifest license must confirm no official-derived images/pixel tables included")
    pins = manifest.get("pins", {})
    for name, (want_bytes, want_sha) in EXPECTED_PINS.items():
        pin = pins.get(name, {})
        if pin.get("bytes") != want_bytes or pin.get("sha256") != want_sha:
            errors.append(f"manifest pins.{name} must be {want_bytes} B / {want_sha}")
    for rel, want_sha in SOURCE_SYNC_EXPECTED.items():
        p = ROOT / rel
        if not p.is_file():
            errors.append(f"fix2 source sync file missing: {rel}")
        elif sha256_file(p) != want_sha:
            errors.append(f"fix2 source sync hash mismatch: {rel}")
    generated = st.get("generated_tables_included")
    if generated is not False:
        errors.append("manifest status.generated_tables_included must be false")

    if errors:
        print("Release integrity verification: FAIL")
        for e in errors:
            print(" -", e)
        print(f"checked files={len(actual_files)+1} text={scanned_text} images={scanned_image} links={link_count}")
        return 1
    print("Release integrity verification: PASS")
    print(f"release={manifest.get('release')} schema={manifest.get('schema')}")
    print(f"payload_files={len(listed)} metadata_files=2 total_files={total_files} total_bytes={total_bytes}")
    for cat in sorted(categories):
        print(f"  {cat}: files={categories[cat]['files']} bytes={categories[cat]['bytes']}")
    print(f"sha256sums_entries={len(sums)} all_match=true")
    print(f"text_files_scanned={scanned_text} image_files_scanned={scanned_image} markdown_files={len(md_files)} links_checked={link_count}")
    print("forbidden_suffixes/dirs/paths/archives/privacy_patterns=0; image_metadata_findings=0")
    print("manual_legal_review=still needed; this is an integrity/hygiene gate, not a legal guarantee")
    return 0


if __name__ == "__main__":
    sys.exit(main())
