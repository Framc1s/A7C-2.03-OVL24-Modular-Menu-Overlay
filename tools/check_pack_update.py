#!/usr/bin/env python3
"""Read-only exact-hash gate for OVL24 pack create/update decisions.

This helper never accesses USB, the camera, or drivers; it only hashes the local
candidate pack and compares caller-supplied camera-side read-only observations
with approved exact SHA-256/size specifications. It never writes or deletes files.

Exit codes: 0 = decision permits next approved step; 2 = STOP; 1 = usage/file error.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

CHUNK = 1024 * 1024


def parse_sha256(value: str) -> str:
    text = value.strip().lower()
    if len(text) != 64 or any(ch not in '0123456789abcdef' for ch in text):
        raise argparse.ArgumentTypeError('SHA-256 must be exactly 64 hex characters')
    return text


def parse_size(value: str) -> int:
    try:
        number = int(value, 10)
    except ValueError as exc:
        raise argparse.ArgumentTypeError('size must be a positive integer') from exc
    if number <= 0:
        raise argparse.ArgumentTypeError('size must be a positive integer')
    return number


def parse_old_spec(value: str) -> tuple[int, str]:
    if ':' not in value:
        raise argparse.ArgumentTypeError('expected SIZE:SHA256')
    size_text, sha_text = value.split(':', 1)
    try:
        size = parse_size(size_text)
        sha = parse_sha256(sha_text)
    except argparse.ArgumentTypeError as exc:
        raise argparse.ArgumentTypeError(f'invalid SIZE:SHA256 ({exc})') from exc
    return size, sha


def fingerprint(path: Path) -> tuple[int, str]:
    digest = hashlib.sha256()
    total = 0
    with path.open('rb') as handle:
        while True:
            chunk = handle.read(CHUNK)
            if not chunk:
                break
            total += len(chunk)
            digest.update(chunk)
    return total, digest.hexdigest()


def emit(payload: dict, exit_code: int) -> int:
    print(json.dumps(payload, ensure_ascii=True, indent=2, sort_keys=True))
    return exit_code


def main() -> int:
    parser = argparse.ArgumentParser(description='Read-only OVL24 pack exact-hash update gate')
    parser.add_argument('--candidate', required=True, type=Path, help='local candidate pack to hash')
    parser.add_argument('--expected-new-size', required=True, type=parse_size)
    parser.add_argument('--expected-new-sha256', required=True, type=parse_sha256)
    state = parser.add_mutually_exclusive_group(required=True)
    state.add_argument('--old-absent', action='store_true', help='expect no existing target on camera')
    state.add_argument('--observed-old-size', type=parse_size, help='camera-side read-only wc -c of existing pack')
    parser.add_argument('--observed-old-sha256', type=parse_sha256, help='camera-side read-only sha256sum of existing pack')
    parser.add_argument('--allowed-old', action='append', type=parse_old_spec, default=[],
                        metavar='SIZE:SHA256', help='approved exact old spec; repeatable')
    args = parser.parse_args()

    base = {
        'tool': 'a7c-ovl24-deploy/check_pack_update.py',
        'read_only': True,
        'candidate': str(args.candidate),
        'expected_new': {'size': args.expected_new_size, 'sha256': args.expected_new_sha256},
        'old_absent': bool(args.old_absent),
        'observed_old': None,
        'allowed_old': [{'size': size, 'sha256': sha} for size, sha in args.allowed_old],
        'note': 'Decision only. This tool does not access the camera and does not write or delete anything.',
    }

    if not args.candidate.is_file():
        base['decision'] = 'STOP'
        base['reason'] = 'candidate is missing or is not a regular file'
        return emit(base, 2)

    try:
        actual_size, actual_sha = fingerprint(args.candidate)
    except OSError as exc:
        base['decision'] = 'STOP'
        base['reason'] = f'cannot read candidate: {exc.__class__.__name__}: {exc}'
        return emit(base, 1)

    base['candidate_actual'] = {'size': actual_size, 'sha256': actual_sha}

    if actual_size != args.expected_new_size or actual_sha != args.expected_new_sha256:
        base['decision'] = 'STOP'
        base['reason'] = 'candidate bytes do not exactly match approved new size+SHA-256'
        return emit(base, 2)

    if args.old_absent:
        base['decision'] = 'WRITE_NEW'
        base['reason'] = 'target expected absent; candidate exactly matches approved new spec'
        return emit(base, 0)

    if args.observed_old_sha256 is None:
        base['decision'] = 'STOP'
        base['reason'] = '--observed-old-sha256 is required when target is present'
        return emit(base, 2)

    observed = {'size': args.observed_old_size, 'sha256': args.observed_old_sha256}
    base['observed_old'] = observed

    if not args.allowed_old:
        base['decision'] = 'STOP'
        base['reason'] = 'old target present: at least one approved --allowed-old SIZE:SHA256 is required'
        return emit(base, 2)

    old_spec_matched = any(
        observed['size'] == allowed_size and observed['sha256'] == allowed_sha
        for allowed_size, allowed_sha in args.allowed_old
    )
    if not old_spec_matched:
        base['decision'] = 'STOP'
        base['reason'] = 'existing target size+SHA-256 does not exactly match any approved old spec'
        return emit(base, 2)

    if observed['size'] == actual_size and observed['sha256'] == actual_sha:
        base['decision'] = 'REUSE_EXISTING'
        base['reason'] = 'existing target exactly matches both approved old spec and approved new size+SHA-256; verify and reuse without writing'
        return emit(base, 0)

    base['decision'] = 'REPLACE_EXACT_PATH_VIA_APPROVED_CHAIN'
    base['reason'] = 'existing target exactly matches approved old spec; only exact path replacement may be performed by the approved chain'
    return emit(base, 0)


if __name__ == '__main__':
    sys.exit(main())
