#!/usr/bin/env python3
"""usb_lock.py — 一次性 USB 会话令牌（谁先拿到锁谁用相机）。

背景：18:34/18:35、18:51/18:52 两次撞车，根因不是谁不守规矩，而是**双方都不知道
对方什么时候起会话**。约定时间没用（会话是随时触发的），所以要一个文件锁。

协议（与既有主机流程约定一致）：

```
90-log/USB-BUSY.lock
owner: ovl24-fix2-operator
purpose: dry-run | apply | readonly-recon
pid: 12345
started_at: 2026-12-01T11:20:03Z
deadline_s: 40
```

1. 起会话前必须 `O_CREAT|O_EXCL` 拿到锁（不存在才创建）。
2. 拿不到 → **不许起会话**，不许「就试一下」，直接退。
3. 正常结束 → 删锁（只删自己的）。
4. 锁存在但 `now - started_at > deadline_s + 20` → 视为遗留，可抢占，
   但**必须在 MAILBOX 留一行**（谁抢的、原 owner 是谁）。

命令行（两边都能用，不依赖 a7c_jiritsu）：

    python usb_lock.py acquire --owner ovl24-fix2-operator --purpose dry-run --deadline 40
    python usb_lock.py release --owner ovl24-fix2-operator
    python usb_lock.py status
"""
from __future__ import annotations

import argparse
import os
import socket
import sys
from datetime import datetime, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
A7C = os.path.dirname(HERE)
LOCK_DIR = os.environ.get("A7C_USB_LOCK_DIR") or os.path.join(A7C, "90-log")
LOCK = os.path.join(LOCK_DIR, "USB-BUSY.lock")
MAILBOX = os.path.join(LOCK_DIR, "MAILBOX.md")

STALE_GRACE_S = 20


def _now():
    return datetime.now(timezone.utc)


def _stamp(dt):
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def _parse(text):
    out = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#") or ":" not in line:
            continue
        k, v = line.split(":", 1)
        out[k.strip()] = v.strip()
    return out


def _age_s(info):
    try:
        t = datetime.strptime(info["started_at"], "%Y-%m-%dT%H:%M:%SZ")
        t = t.replace(tzinfo=timezone.utc)
    except Exception:
        return None
    return (_now() - t).total_seconds()


def read_lock():
    try:
        with open(LOCK, "r", encoding="utf-8") as fh:
            return _parse(fh.read())
    except FileNotFoundError:
        return None


def status_line():
    info = read_lock()
    if not info:
        return "free"
    age = _age_s(info)
    dl = info.get("deadline_s", "?")
    return ("held by %s (purpose=%s pid=%s age=%s s deadline=%s s)"
            % (info.get("owner", "?"), info.get("purpose", "?"),
               info.get("pid", "?"), "?" if age is None else int(age), dl))


def _write_exclusive(body):
    """O_CREAT|O_EXCL 创建；已存在则抛 FileExistsError。"""
    fd = os.open(LOCK, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o644)
    try:
        os.write(fd, body.encode("utf-8"))
    finally:
        os.close(fd)


def _mailbox_note(line):
    try:
        with open(MAILBOX, "a", encoding="utf-8", newline="\n") as fh:
            fh.write(line.rstrip("\n") + "\n")
    except OSError:
        pass


class UsbLock:
    """上下文管理器 + 显式 acquire/release，两种用法都支持。"""

    def __init__(self, owner, purpose, deadline_s=60, log=None):
        self.owner = owner
        self.purpose = purpose
        self.deadline_s = int(deadline_s)
        self.log = log or (lambda _m: None)
        self.held = False

    # -- logging helper ------------------------------------------------
    def _say(self, msg):
        try:
            self.log(msg)
        except Exception:
            pass

    # -- acquire / release --------------------------------------------
    def acquire(self):
        body = "\n".join([
            "# one USB session at a time; see 20-channel/usb_lock.py",
            "owner: %s" % self.owner,
            "purpose: %s" % self.purpose,
            "pid: %d" % os.getpid(),
            "host: %s" % socket.gethostname(),
            "started_at: %s" % _stamp(_now()),
            "deadline_s: %d" % self.deadline_s,
            "",
        ])
        os.makedirs(os.path.dirname(LOCK), exist_ok=True)
        try:
            _write_exclusive(body)
            self.held = True
            self._say("  usb lock: acquired (%s/%s, deadline %d s)"
                      % (self.owner, self.purpose, self.deadline_s))
            return True
        except FileExistsError:
            pass

        cur = read_lock() or {}
        age = _age_s(cur)
        dl = int(cur.get("deadline_s") or 0)
        if age is not None and age > dl + STALE_GRACE_S:
            self._say("  usb lock: STALE (owner=%s age=%d s > deadline %d + %d) -> taking over"
                      % (cur.get("owner", "?"), int(age), dl, STALE_GRACE_S))
            _mailbox_note("\n> **[USB-LOCK 抢占]** %s · %s 接管 USB 会话令牌，"
                          "原 owner=`%s`（purpose=`%s`, age=%d s, deadline=%d s 已超）\n"
                          % (_stamp(_now()), self.owner, cur.get("owner", "?"),
                             cur.get("purpose", "?"), int(age), dl))
            try:
                os.remove(LOCK)
            except OSError:
                pass
            return self.acquire()

        self._say("  usb lock: BUSY -> %s" % status_line())
        self._say("  usb lock: 不放行（协议第 2 条：拿不到锁就不许起会话，不许试一下）")
        return False

    def release(self):
        if not self.held:
            return
        cur = read_lock() or {}
        if cur.get("pid") == str(os.getpid()) and cur.get("owner") == self.owner:
            try:
                os.remove(LOCK)
                self._say("  usb lock: released")
            except OSError:
                pass
        self.held = False

    def __enter__(self):
        if not self.acquire():
            raise SystemExit("USB busy: %s" % status_line())
        return self

    def __exit__(self, *exc):
        self.release()
        return False


def main(argv=None):
    ap = argparse.ArgumentParser(description="one-USB-session token")
    sub = ap.add_subparsers(dest="cmd")
    a = sub.add_parser("acquire")
    a.add_argument("--owner", required=True)
    a.add_argument("--purpose", default="recon")
    a.add_argument("--deadline", type=int, default=60)
    r = sub.add_parser("release")
    r.add_argument("--owner", required=True)
    sub.add_parser("status")
    args = ap.parse_args(argv)

    if args.cmd == "acquire":
        lk = UsbLock(args.owner, args.purpose, args.deadline, log=lambda m: print(m))
        return 0 if lk.acquire() else 3
    if args.cmd == "release":
        info = read_lock()
        if not info:
            print("already free")
            return 0
        if info.get("owner") != args.owner:
            print("refusing: lock owned by %s" % info.get("owner"))
            return 4
        os.remove(LOCK)
        print("released")
        return 0
    print(status_line())
    return 0


if __name__ == "__main__":
    sys.exit(main())
