#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""A7C (ILCE-7C, FW 2.03) Jiritsu 通道客户端 —— 默认只读。

传输层   PMCA service mode：0x0D29(MSC) -> StartSenser/authenticate -> 0x0336 -> authenticate
协议层   pFunc=0x40(AdjustControl)，block=0x1001，payload = <HH code> + data
         code 2  = MOUNT        payload 00 00
         code 15 = SET_FILE_PATH payload "\\0" + path + "\\0"
         code 16 = SET_FILE2     payload "\\0\\xff\\0" + data
         code 17 = GET_FILE2     payload "\\0\\xff\\0"
         code 18 = DELETE2       payload "\\0\\xff"
GET_FILE block=0x1001, code=0x4008, payload = [1,0,1] + "/.." + abs_path
         响应体 AES-128-CTR，key = MD5("jiritsu team" 右补 \\0 到 16 B)，IV = 00..0f

为什么不用 PMCA 自带的 sendSenserPacket：
  Windows + libusb-win32 下，它每读满 0x8000 字节会额外读 0x200 字节并丢弃。
  对 0x0336 这种不补齐的服务端点，这个额外读会阻塞。这里改成
  “按响应头声明的长度精确读取”，与 zv-e10-toolkit 的 zve10_senser.py 同一策略
  （独立实现，未复制其代码）。pdt_read4.py 手工读 1.2 MB PDT 用的也是这条路子。

安全边界：
  * 默认只执行只读操作（version / mount / read / jcmd 只打印）。
  * 任何写入/删除必须显式加 --enable-write，且会先打印目标路径与字节数。
  * 不碰 /usr、/setting、boot 分区；Jiritsu 只允许 /tmp/jiritsu 工作区。
  * **A7C 实测（2026-12-03）：`/tmp` 不是 RAM**，它是 `/dev/nflasha10` vfat（flash）；
    `/tmp/jiritsu` 是 `/dev/nflasha6` vfat（flash 服务分区）。真 tmpfs 只有
    `/tmp_network`、`/tmp_ipsec`。所以白名单只放行 `/tmp/jiritsu/` 与
    `/tmp_network/`，不再泛放 `/tmp/`（见 `WRITE_ALLOW_PREFIXES`）。

用法：
  python a7c_jiritsu.py probe
  python a7c_jiritsu.py version
  python a7c_jiritsu.py mount
  python a7c_jiritsu.py read /version.txt [--out FILE] [--max N]
  python a7c_jiritsu.py jcmd 2 --hex 0000
  python a7c_jiritsu.py selftest
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
import posixpath
import re
import struct
import sys
import time
import uuid
from contextlib import contextmanager
from datetime import datetime

# ---------------------------------------------------------------- 环境 / PMCA

PMCA_ROOT = os.environ.get("OVL24_PMCA_ROOT") or os.environ.get("PMCA_ROOT")
if not PMCA_ROOT or not os.path.isdir(PMCA_ROOT):
    raise SystemExit(
        "PMCA root missing: set OVL24_PMCA_ROOT to the reviewed Sony-PMCA-RE checkout"
    )
LOG_DIR = os.environ.get(
    "A7C_LOG_DIR",
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "probes", "logs"),
)

if PMCA_ROOT not in sys.path:
    sys.path.insert(0, PMCA_ROOT)
os.chdir(PMCA_ROOT)  # PMCA 的一些模块按相对路径找 config

import usb.core  # noqa: E402
import usb.util  # noqa: E402
import usb.backend.libusb1 as l1  # noqa: E402
import libusb_package  # noqa: E402

_be = l1.get_backend(find_library=libusb_package.find_library)
if _be is not None:
    usb.core._get_backend = lambda: _be

from pmca.usb.sony import (  # noqa: E402
    SonySenserAuthDevice,
    SonySenserCamera,
    SonySenserDevice as StockSenserDevice,
)
from pmca.commands import usb as pmca_usb  # noqa: E402
from pmca.commands.usb import importDriver, listDevices  # noqa: E402

# ---------------------------------------------------------------- 常量

MSC_PID = 0x0D29   # ILCE-7C 大容量存储（本机实测）
SVC_PID = 0x0336   # 服务模式

# 0x0336 原位重认证的重试次数：先释放句柄再重取，最后才 StopSenser
AUTH_REACQUIRE_TRIES = 3

# livepatch 写内存前的两条硬门禁（见 findings/2026-12-01-cave-state-slot-is-libobj-vas-rel.md）
#   cave host  : libObj 文件偏移 0x58B352，运行时 base+0x58B352 必须在 r-xp 且 offset==0
#   state slot : libObj 内 VA 0x1493F40，运行时 base+0x1493F40 必须在 rw-p 匿名页
CAVE_HOST_FILE = 0x0058B352
STATE_VA_LIBOBJ = 0x01493F40
STATE_SLOT_BYTES = 8          # {last_xy, state}
# libObj.so PT_LOAD#2 的页对齐边界（ELF 程序头实测）：
#   文件支撑 rw 段止于 page_align_up(vaddr+filesz) = 0x1455000
#   bss 匿名页止于       page_align_up(vaddr+memsz) = 0x1494000
LIBOBJ_RW_FILE_END_VA = 0x01455000
LIBOBJ_BSS_MEMSZ_END_VA = 0x01493F24
LIBOBJ_BSS_END_VA = 0x01494000
LIBOBJ_BSS_LAST_PAGE_VA = 0x01493000  # bss 最后一页起点（探测窗口）
EXPECTED_VERSION = b"39119_08.2026013101"  # 待真机确认；只作对照，不强制

JIRITSU_BLOCK = 0x1001
J_CMD_MOUNT = 2
J_CMD_SELECT = 15
J_CMD_WRITE = 16
J_CMD_READ = 17
J_CMD_DELETE = 18
J_GET_FILE = 0x4008

STATUS_NAMES = {
    0x00000000: "OK",
    0x10000004: "sys_mount failed (usually: /tmp/jiritsu does not exist)",
    0x10000005: "sys_umount failed",
    0x10000006: "NO_SUCH_FILE / path not found",
    0x1000000D: "sys_dir_create failed",
    0x1000000E: "sys_file_remove failed",
    0x10000201: "invalid parameter (b0/b1 combination)",
}

# 写路径上限：set_file2 里 r6 = 载荷长度-3，超过 0x500000 直接拒绝
MAX_WRITE = 0x500000
MAX_PATH = 0x1FF

WORKSPACE = "/tmp/jiritsu"
RAM_PREFIX = "/tmp_network/a7c-"

# 写入路径门禁：把「不碰 /usr、/setting、任何 flash 分区」从文档变成断言。
# 这条规则原来只写在模块 docstring 里（L23），一次都没被代码检查过 ——
# 典型的「只写在文档里的教训」。现在由 guard_write_path() 强制。
#
# 2026-12-03 更正：A7C 的 `/tmp` 是 `/dev/nflasha10` vfat（**flash**），不是 RAM。
# 旧值 `("/tmp/", "/tmp_network/")` 会把任意 `/tmp/x` 当成内存写放过去 —— 前提错了。
# 现在只放行 `/tmp/jiritsu/`（jiritsu 自己的 flash 服务分区，loader 必须落这里）
# 与 `/tmp_network/`（真 tmpfs）。要写 `/tmp` 其它位置必须显式说明并另议。
WRITE_ALLOW_PREFIXES = ("/tmp/jiritsu/", "/tmp_network/")
WRITE_HARD_DENY = ("/dev/", "/proc/", "/sys/", "/setting/", "/boot/")


def guard_write_path(path: str, allow_outside_tmp: bool = False) -> str:
    """规范化并放行/拒绝一个**相机侧**写入路径（put / rm 共用）。

    顺序刻意如此：先 `normpath` 消掉 `../`，再判硬禁区，最后判白名单。
    反过来就会被 `/tmp/jiritsu/../../usr/lib/x` 这种写法骗过去 ——
    这正是 transport_path() 自己用的逃逸手法。

    硬禁区（`/dev/` 下是 flash 分区、`/setting/`、`/proc/`、`/sys/`、`/boot/`）
    **即使 --allow-outside-tmp 也不放行**。`/usr/` 不在硬禁区里：
    将来的持久化阶段（W）要写它，但那必须显式带上覆盖开关并被记进日志。
    """
    if not isinstance(path, str) or not path.startswith("/"):
        raise SystemExit("write guard: path must be absolute: %r" % (path,))
    if "\x00" in path:
        raise SystemExit("write guard: NUL byte in path")
    if path.endswith("/"):
        raise SystemExit("write guard: looks like a directory, not a file: %s" % path)
    norm = posixpath.normpath(path)
    while norm.startswith("//"):
        norm = norm[1:]
    if norm in ("/", ".", ""):
        raise SystemExit("write guard: refusing the filesystem root")
    for bad in WRITE_HARD_DENY:
        if norm == bad.rstrip("/") or norm.startswith(bad):
            raise SystemExit(
                "write guard: %s is hard-denied (rule: never write %s)" % (norm, bad))
    if not allow_outside_tmp:
        if not any(norm.startswith(p) for p in WRITE_ALLOW_PREFIXES):
            raise SystemExit(
                "write guard: %s is outside %s; add --allow-outside-tmp to override"
                % (norm, ", ".join(WRITE_ALLOW_PREFIXES)))
    return norm

# 440 B root loader（与 zv-e10-toolkit 的 launch.S 同源；本仓库自带副本）
HERE = os.path.dirname(os.path.abspath(__file__))
LAUNCH_SO = os.path.join(HERE, "payload", "launch.so")
LAUNCH_SHA256 = "c22deba2d43a6643c628a0dd5e7f524fa7b50dcc766fcee0eb37d667895c4b24"
STATE_FILE = os.environ.get("OVL24_HOST_STATE_FILE") or os.path.join(HERE, "state", "root.json")
RAM_PATCH_DIR = os.path.join(os.path.dirname(HERE), "10-patch", "ram_patch")

# ---------------------------------------------------------------- 日志


class Log:
    def __init__(self, tag: str):
        os.makedirs(LOG_DIR, exist_ok=True)
        self.tag = tag
        self.stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        self.lines: list[str] = []
        self.records: list[dict] = []
        self.t0 = time.monotonic()

    def __call__(self, msg: str = "") -> None:
        print(msg, flush=True)
        # 文件里加相对秒数：0x0336 服务会话疑似只有十几秒寿命，
        # 没有时间戳就无法区分「命令太慢」和「会话到期」。
        self.lines.append("[%6.2f] %s" % (time.monotonic() - self.t0, msg))

    def record(self, **kw) -> None:
        self.records.append(kw)

    def save(self) -> str:
        base = os.path.join(LOG_DIR, "%s_%s" % (self.stamp, self.tag))
        with open(base + ".log", "w", encoding="utf-8") as fh:
            fh.write("\n".join(self.lines) + "\n")
        with open(base + ".json", "w", encoding="utf-8") as fh:
            json.dump(
                {
                    "tag": self.tag,
                    "time": self.stamp,
                    "host_python": sys.version,
                    "records": self.records,
                },
                fh,
                indent=1,
                ensure_ascii=False,
            )
        return base


def status_name(st: int) -> str:
    return STATUS_NAMES.get(st & 0xFFFFFFFF, "unknown")


# ---------------------------------------------------------------- 长度定界读


class LengthSenserDevice(StockSenserDevice):
    """按响应头长度精确读取的 service 端点。

    与 stock 的差异：
      * 不发送/丢弃 0x200 对齐填充；
      * 0 字节传输视为“还没到”，有限次数重试；
      * 校验 sequence 与 pFunc，不匹配即判定通道失步并永久停用。
    """

    READ_TRIES = 60
    RETRY_DELAY = 0.02

    def __init__(self, driver):
        super().__init__(driver)
        self.dead = False
        self.dead_reason = ""
        self.io_timeout = 30000

    # -- 底层 --
    def _read_nonempty(self, n: int, timeout=None) -> bytes:
        last = None
        for _ in range(self.READ_TRIES):
            try:
                d = (self.driver.read(n, timeout=timeout) if timeout
                     else self.driver.read(n))
            except Exception as exc:  # 超时 / stall
                last = exc
                d = b""
            if d:
                return bytes(d)
            time.sleep(self.RETRY_DELAY)
        raise IOError("read(%d): no data after %d tries (%r)"
                      % (n, self.READ_TRIES, last))

    def _read_all(self, n: int, timeout=None) -> bytes:
        out = bytearray()
        while len(out) < n:
            d = self._read_nonempty(n - len(out), timeout)
            if len(d) > n - len(out):
                raise RuntimeError("service reply overshoot: %d > %d"
                                   % (len(d), n - len(out)))
            out += d
        return bytes(out)

    def sendSenserPacket(self, pFunc, data, oData=None):
        if self.dead:
            raise RuntimeError("service channel disabled: " + self.dead_reason)
        try:
            return self._exchange(pFunc, data, oData)
        except BaseException as exc:
            self.dead = True
            self.dead_reason = "%s: %s" % (type(exc).__name__, exc)
            raise

    def _exchange(self, pFunc, data, oData=None):
        buf = data
        while buf != b"":
            hdr = self.SenserPacketHeader.pack(
                size=len(buf), pFunc=pFunc, sequence=self._sequence,
                version=0, miconType=0, offsetType=0, response=0)
            self.driver.write(hdr + buf[:self.SenserMaxSize])
            buf = buf[self.SenserMaxSize:]

        out = io.BytesIO() if oData is None else oData
        # 0x0336 是服务端点：响应不补齐到 0x200，头部就是 12 字节。
        min_size = 0 if self.driver.getId()[1] == SVC_PID else self.SenserMinSize
        while True:
            pad = max(min_size - self.SenserPacketHeader.size, 0)
            run = self.SenserPacketHeader.size + pad
            head = self._read_nonempty(run, self.io_timeout)
            if len(head) < run:
                raise RuntimeError("short header %d/%d" % (len(head), run))
            reply = self.SenserPacketHeader.unpack(head)
            if reply.sequence != self._sequence or reply.pFunc != pFunc:
                raise RuntimeError(
                    "desync: want seq=%d func=0x%x, got seq=%d func=0x%x"
                    % (self._sequence, pFunc, reply.sequence, reply.pFunc))
            if pad:
                out.write(head[self.SenserPacketHeader.size:])
            done = pad
            total = min(reply.size, self.SenserMaxSize)
            chunk = self.SenserChunkSize - min_size
            while done < total:
                take = min(total - done, chunk)
                out.write(self._read_all(take, self.io_timeout))
                done += take
                chunk = self.SenserChunkSize
            if reply.size <= self.SenserMaxSize:
                break
        self._sequence += 1
        return reply.response, (out.getvalue() if oData is None else None)


# 让 PMCA 的设备工厂直接构造我们的读取器
pmca_usb.SonySenserDevice = LengthSenserDevice


# ---------------------------------------------------------------- 建链


def _find(drv, cls, tries=40, gap=0.5):
    for _ in range(tries):
        try:
            dev = next((d for d in listDevices(drv, quiet=True)
                        if isinstance(d, cls)), None)
        except Exception:
            dev = None
        if dev is not None:
            return dev
        time.sleep(gap)
    return None


def _auth(driver, label, log, tries=3):
    a = SonySenserAuthDevice(driver)
    for i in range(tries):
        try:
            a.start()
            a.authenticate()
            log("  [%s] auth OK" % label)
            return a
        except Exception as exc:
            log("  [%s] auth %d/%d: %s %s"
                % (label, i + 1, tries, type(exc).__name__, str(exc)[:90]))
            time.sleep(1.0)
    return None


@contextmanager
def service_session(log, wait=90, stop_on_exit=False):
    """返回已认证的 (senser, auth)。

    注意：本机实测 StopSenser 会让相机整体掉出 USB（需要拔插才回来），
    所以默认 *不* 发送 StopSenser，把相机留在 0x0336；下一次运行会直接
    对 0x0336 重新认证。需要恢复大容量存储时用 --stop。
    """
    senser = auth = None
    with importDriver("libusb") as drv:
        log("waiting for camera (0x%04X or 0x%04X), %ds" % (MSC_PID, SVC_PID, wait))
        deadline = time.time() + wait
        while time.time() < deadline:
            try:
                if next(iter(listDevices(drv, quiet=True)), None) is not None:
                    break
            except Exception:
                pass
            time.sleep(1.0)
        else:
            raise SystemExit("no Sony device found")

        # 已在 0x0336：先「释放句柄 -> 重新取句柄 -> 再认证」重试几次，
        # 只有这一步也救不回来才 StopSenser。
        # 历史行为是认证一失败就 StopSenser —— 纯只读探测会因此清空 /tmp_network，
        # 把上一轮的 root 守护进程一起带走。
        senser = _find(drv, LengthSenserDevice, tries=2, gap=0.1)
        if senser is not None:
            log("already in service mode (0x0336), authenticating")
            for attempt in range(1, AUTH_REACQUIRE_TRIES + 1):
                auth = _auth(senser.driver, "0336", log, tries=2)
                if auth is not None:
                    break
                log("  [0336] auth failed (attempt %d/%d), re-acquiring handle"
                    % (attempt, AUTH_REACQUIRE_TRIES))
                try:
                    usb.util.dispose_resources(senser.driver.backend.dev)
                except Exception:
                    pass
                senser = None
                time.sleep(0.7)
                senser = _find(drv, LengthSenserDevice, tries=4, gap=0.25)
                if senser is None:
                    break
            if auth is None:
                log("  0x0336 not recoverable in place -> StopSenser and redo handshake")
                try:
                    if senser is not None:
                        SonySenserAuthDevice(senser.driver).stop()
                    else:
                        tmp = _find(drv, LengthSenserDevice, tries=4, gap=0.25)
                        if tmp is not None:
                            SonySenserAuthDevice(tmp.driver).stop()
                            senser = tmp
                except Exception:
                    pass
                try:
                    if senser is not None:
                        usb.util.dispose_resources(senser.driver.backend.dev)
                except Exception:
                    pass
                senser = None
                time.sleep(2.0)

        if senser is None:
            msc = _find(drv, pmca_usb.SonyMscExtCmdDevice, tries=40)
            if msc is None:
                raise SystemExit("no 0x%04X mass-storage device" % MSC_PID)
            log("switch 0x%04X -> 0x%04X" % (MSC_PID, SVC_PID))
            if _auth(msc.driver, "%04X" % MSC_PID, log) is None:
                raise SystemExit("MSC authentication failed")
            try:
                usb.util.dispose_resources(msc.driver.backend.dev)
            except Exception:
                pass
            msc = None
            senser = _find(drv, LengthSenserDevice, tries=40)
            if senser is None:
                raise SystemExit("0x0336 never appeared")
            auth = _auth(senser.driver, "0336", log)
            if auth is None:
                raise SystemExit("service authentication failed")

        senser.io_timeout = 30000
        try:
            senser.driver.backend.dev.default_timeout = 30000
        except Exception:
            pass
        try:
            yield senser, auth
        finally:
            if stop_on_exit and auth is not None:
                try:
                    auth.stop()
                    log("StopSenser sent (camera returns to mass-storage mode)")
                except Exception as exc:
                    log("StopSenser failed: %r" % (exc,))
            elif auth is not None:
                log("left in service mode (0x0336); pass --stop to return to MSC")


# ---------------------------------------------------------------- 协议


class JiritsuError(RuntimeError):
    def __init__(self, code, msg=""):
        self.code = code & 0xFFFFFFFF
        super().__init__("Jiritsu status 0x%08X %s%s"
                         % (self.code, status_name(self.code),
                            (" (" + msg + ")") if msg else ""))


def jcmd(cam, code, data=b"", log=None) -> tuple[int, bytes]:
    resp = cam._sendAdjustControlPacket(JIRITSU_BLOCK, code, data)
    if len(resp) < 4:
        raise RuntimeError("jcmd %d: short reply %d B" % (code, len(resp)))
    st = struct.unpack_from("<I", resp)[0]
    body = resp[4:]
    if log is not None:
        log("  jcmd %d (0x%04X) payload=%d B -> status=0x%08X %s, body=%d B"
            % (code, code, len(data), st, status_name(st), len(body)))
    return st, body


def _aes_key() -> bytes:
    material = b"jiritsu team"
    return hashlib.md5(material + b"\0" * (16 - len(material))).digest()


def aes_ctr(data: bytes) -> bytes:
    try:
        from Cryptodome.Cipher import AES
    except ImportError:
        from Crypto.Cipher import AES  # type: ignore
    return AES.new(_aes_key(), AES.MODE_CTR, nonce=b"",
                   initial_value=bytes(range(16))).decrypt(data)


def get_file(cam, path: str, max_bytes: int = 1 << 20, log=None) -> bytes:
    if not path.startswith("/"):
        raise ValueError("path must be absolute")
    payload = bytes([1, 0, 1]) + b"/.." + path.encode("latin1")
    resp = cam._sendAdjustControlPacket(JIRITSU_BLOCK, J_GET_FILE, payload)
    if len(resp) < 4:
        raise RuntimeError("GET_FILE %s: short reply %d B" % (path, len(resp)))
    st = struct.unpack_from("<I", resp)[0]
    body = resp[4:]
    if log is not None:
        log("  GET_FILE %-28s status=0x%08X %s, cipher=%d B"
            % (path, st, status_name(st), len(body)))
    if st != 0:
        raise JiritsuError(st, path)
    if len(body) > max_bytes:
        raise RuntimeError("GET_FILE %s: reply %d B > max %d"
                           % (path, len(body), max_bytes))
    return aes_ctr(body)


def mount(cam, log) -> bool:
    """cmd 2 / payload 00 00 —— 建目录 + 挂载 /dev/nflasha6 -> /tmp/jiritsu。"""
    st, body = jcmd(cam, J_CMD_MOUNT, b"\x00\x00", log)
    return st == 0


def unmount(cam, log) -> bool:
    """cmd 2 / payload 00 01 —— 卸载 + 删除挂载点目录（官方拆解动作）。"""
    st, body = jcmd(cam, J_CMD_MOUNT, b"\x00\x01", log)
    return st == 0


def require_mount(cam, log) -> None:
    st, _ = jcmd(cam, J_CMD_MOUNT, b"\x00\x00", log)
    if st != 0:
        raise JiritsuError(st, "MOUNT 00 00")


def transport_path(path: str) -> str:
    """把任意绝对路径折成 Jiritsu 选中接口能接受的写法。

    cmd 15 只接受工作区内的路径；工作区之外靠 `/tmp/jiritsu/../..` 逃逸，
    与 GET_FILE 的 `/..` 前缀是同一个手法。
    """
    if not path.startswith("/"):
        raise ValueError("path must be absolute")
    if path.startswith(WORKSPACE + "/"):
        return path
    return WORKSPACE + "/../.." + path


def select_path(cam, path: str, log=None) -> int:
    """cmd 15 —— 选中目标路径，供随后的 cmd 16 / 18 使用。"""
    if len(path) > MAX_PATH:
        raise ValueError("path too long (%d > %d)" % (len(path), MAX_PATH))
    st, _ = jcmd(cam, J_CMD_SELECT,
                 b"\x00" + path.encode("latin1") + b"\x00", log)
    return st


def write_selected(cam, data: bytes, log=None) -> int:
    """cmd 16 —— 写入选中的路径（payload: 00 ff 00 + data）。"""
    if not data:
        raise ValueError("refusing to write 0 bytes")
    if len(data) > MAX_WRITE:
        raise ValueError("payload %d B > %d" % (len(data), MAX_WRITE))
    st, _ = jcmd(cam, J_CMD_WRITE, b"\x00\xff\x00" + data, log)
    return st


def delete_selected(cam, log=None) -> int:
    """cmd 18 —— 删除当前选中的文件（payload: 00 ff）。"""
    st, _ = jcmd(cam, J_CMD_DELETE, b"\x00\xff", log)
    return st


def put_file(cam, remote: str, data: bytes, log=None, allow_outside_tmp=False) -> None:
    """选中 -> 写入 -> 用 GET_FILE(0x4008) 回读逐字节校验。"""
    remote = guard_write_path(remote, allow_outside_tmp)
    st = select_path(cam, transport_path(remote), log)
    if st != 0:
        raise JiritsuError(st, "select " + remote)
    st = write_selected(cam, data, log)
    if st != 0:
        raise JiritsuError(st, "write " + remote)
    back = get_file(cam, remote, max(len(data), 4096), log)
    if back != data:
        raise RuntimeError("upload readback mismatch for %s (%d vs %d B)"
                           % (remote, len(back), len(data)))
    if log is not None:
        log("  put %-32s %d B  readback OK  sha256=%s"
            % (remote, len(data), hashlib.sha256(data).hexdigest()[:16]))


def rm_file(cam, remote: str, log=None, allow_outside_tmp=False) -> None:
    remote = guard_write_path(remote, allow_outside_tmp)
    st = select_path(cam, transport_path(remote), log)
    if st != 0:
        raise JiritsuError(st, "select " + remote)
    st = delete_selected(cam, log)
    if st != 0:
        raise JiritsuError(st, "delete " + remote)


# ---------------------------------------------------------------- 子命令


def _read_version(cam, log, label="version") -> bytes:
    data = get_file(cam, "/version.txt", 256, log)
    log("  %s /version.txt = %r  (sha256 %s)"
        % (label, data, hashlib.sha256(data).hexdigest()[:16]))
    return data


def cmd_probe(cam, args, log):
    log("=== identity (read-only) ===")
    try:
        hasp = cam.readHasp()
        log("  readHasp: %d B  %s" % (len(hasp), hasp[:16].hex()))
    except Exception as exc:
        log("  readHasp failed: %r" % (exc,))
    try:
        st = cam.getBackupPresetDataStatus()
        log("  0x603/6 status: %d B" % len(st))
    except Exception as exc:
        log("  0x603/6 failed: %r" % (exc,))
    log("=== Jiritsu version / mount state ===")
    try:
        _read_version(cam, log, "before mount")
    except Exception as exc:
        log("  GET_FILE before mount failed: %s" % exc)
    try:
        ok = mount(cam, log)
        log("  MOUNT -> %s" % ("OK" if ok else "rejected"))
    except Exception as exc:
        log("  MOUNT raised: %r" % (exc,))
    try:
        _read_version(cam, log, "after mount")
    except Exception as exc:
        log("  GET_FILE after mount failed: %s" % exc)
    for path in ("/tmp/jiritsu/tmmc.jit", "/tmp/jiritsu/run.sh",
                 "/tmp/jiritsu/libJit.so", "/tmp/jiritsu/out.txt"):
        try:
            d = get_file(cam, path, 65536, log)
            log("    %-24s exists, %d B, %s" % (path, len(d), d[:32].hex()))
        except JiritsuError as exc:
            log("    %-24s %s" % (path, exc))
        except Exception as exc:
            log("    %-24s ERROR %r" % (path, exc))


def cmd_version(cam, args, log):
    a = _read_version(cam, log, "read #1")
    b = _read_version(cam, log, "read #2")
    log("  two reads identical: %s" % (a == b))
    if EXPECTED_VERSION:
        log("  expected baseline    : %r -> %s"
            % (EXPECTED_VERSION, "MATCH" if a == EXPECTED_VERSION else "DIFFERS"))
    if args.out:
        with open(args.out, "wb") as fh:
            fh.write(a)
        log("  written: %s" % args.out)
    log.record(read="version.txt", bytes=len(a), hex=a.hex(),
               sha256=hashlib.sha256(a).hexdigest())


def cmd_mount(cam, args, log):
    try:
        st, _ = jcmd(cam, J_CMD_MOUNT, b"\x00\x00", log)
    except Exception as exc:
        log("MOUNT raised: %r" % (exc,))
        return
    log.record(mount_status=st)
    time.sleep(0.6)
    try:
        _read_version(cam, log, "after mount")
    except Exception as exc:
        log("  GET_FILE /version.txt still failing: %s" % exc)
    for path in ("/tmp/jiritsu/tmmc.jit", "/tmp/jiritsu/run.sh",
                 "/tmp/jiritsu/libJit.so"):
        try:
            d = get_file(cam, path, 65536, log)
            log("  %-24s exists, %d B" % (path, len(d)))
        except JiritsuError as exc:
            log("  %-24s %s" % (path, exc))
        except Exception as exc:
            log("  %-24s ERROR %r" % (path, exc))


def cmd_read(cam, args, log):
    data = get_file(cam, args.path, args.max, log)
    log("  %d B  sha256=%s" % (len(data), hashlib.sha256(data).hexdigest()))
    printable = all(32 <= c < 127 or c in (9, 10, 13) for c in data)
    if args.out:
        with open(args.out, "wb") as fh:
            fh.write(data)
        log("  written: %s" % args.out)
    elif printable and data:
        log("--- text ---")
        log(data.decode("ascii", "replace"))
        log("--- end ---")
    else:
        log("  head: %s" % data[:256].hex())
    log.record(path=args.path, bytes=len(data),
               sha256=hashlib.sha256(data).hexdigest())


# 永远拒绝：格式化 / 固件升级。这两个不解决任何问题，只会毁数据。
BLOCKED_CODES = {3: "FORMAT", 6: "FIRMUP"}
# 会改相机状态的 code：写 / 删（2 号只有 b1!=0 时才算改状态）
WRITE_CODES = {16, 18}


def _jcmd_gate(code, data, args):
    if code in BLOCKED_CODES:
        raise SystemExit("refusing: cmd %d = %s is destructive and not needed here"
                         % (code, BLOCKED_CODES[code]))
    mutates = code in WRITE_CODES or (
        code == J_CMD_MOUNT and len(data) >= 2 and data[1] != 0)
    if mutates and not getattr(args, "enable_write", False):
        raise SystemExit("refusing: cmd %d changes camera state; add --enable-write" % code)
    # 原始命令绕过 put_file/rm_file，所以必须显式声明目标路径让同一个门禁检查。
    # 否则「jcmd 15 --hex <路径>」+「jcmd 16」就能整条跳过 guard_write_path()。
    if code in (J_CMD_SELECT, J_CMD_WRITE, J_CMD_DELETE):
        target = getattr(args, "path", None)
        if not target:
            raise SystemExit(
                "refusing: raw cmd %d needs --path <target> so the write guard "
                "can check it (use put/rm for the normal flow)" % code)
        guard_write_path(target, getattr(args, "allow_outside_tmp", False))


def cmd_jcmd(cam, args, log):
    data = bytes.fromhex(args.hex) if args.hex else b""
    _jcmd_gate(args.code, data, args)
    st, body = jcmd(cam, args.code, data, log)
    log.record(code=args.code, payload=args.hex, status=st, body=body.hex())
    if body:
        log("  body[0:256] = %s" % body[:256].hex())


def cmd_unmount(cam, args, log):
    """cmd 2 / 00 01 —— 卸载 + 删除挂载点目录。"""
    if not args.enable_write:
        raise SystemExit("refusing: unmount removes /tmp/jiritsu; add --enable-write")
    st, _ = jcmd(cam, J_CMD_MOUNT, b"\x00\x01", log)
    log("  unmount -> 0x%08X %s" % (st, status_name(st)))
    log.record(unmount_status=st)
    try:
        _read_version(cam, log, "after unmount")
    except Exception as exc:
        log("  GET_FILE after unmount failed (expected if workspace gone): %s" % exc)


def cmd_put(cam, args, log):
    if not args.enable_write:
        raise SystemExit("refusing: put writes to camera flash; add --enable-write")
    with open(args.local, "rb") as fh:
        data = fh.read()
    log("  local %s: %d B sha256=%s"
        % (args.local, len(data), hashlib.sha256(data).hexdigest()))
    if not data:
        raise SystemExit("refusing to upload an empty file")
    require_mount(cam, log)
    if not args.overwrite:
        try:
            old = get_file(cam, args.remote, 1 << 20, log)
        except JiritsuError as exc:
            if exc.code != 0x10000006:
                raise
        else:
            raise SystemExit("remote %s already exists (%d B); add --overwrite"
                             % (args.remote, len(old)))
    put_file(cam, args.remote, data, log,
             allow_outside_tmp=getattr(args, "allow_outside_tmp", False))
    log.record(put=args.remote, local=args.local, bytes=len(data),
               sha256=hashlib.sha256(data).hexdigest(),
               outside_tmp=bool(getattr(args, "allow_outside_tmp", False)))


def cmd_rm(cam, args, log):
    if not args.enable_write:
        raise SystemExit("refusing: rm deletes a camera file; add --enable-write")
    require_mount(cam, log)
    rm_file(cam, args.remote, log,
            allow_outside_tmp=getattr(args, "allow_outside_tmp", False))
    try:
        get_file(cam, args.remote, 64, log)
    except JiritsuError as exc:
        log("  confirm gone: 0x%08X %s" % (exc.code, status_name(exc.code)))
        log.record(rm=args.remote, confirm=exc.code,
                   outside_tmp=bool(getattr(args, "allow_outside_tmp", False)))
    else:
        raise SystemExit("delete not confirmed: %s still readable" % args.remote)


# ---------------------------------------------------------------- root shell


ROOT_SCRIPT_TMPL = r"""#!/bin/sh
grep ' /tmp_network tmpfs ' /proc/mounts >/dev/null || exit 31
mkdir '@RAM@' || exit 32
exec >'@RAM@/daemon.log' 2>&1
cat /proc/$$/status >'@RAM@/ready.tmp' || exit 34
echo $$ >'@RAM@/pid' || exit 35
mv '@RAM@/ready.tmp' '@RAM@/ready' || exit 36
while :; do
 if [ -f '@RAM@/input' ] && [ -f '@RAM@/go' ]; then
  mv '@RAM@/input' '@RAM@/current' || exit 33
  . '@RAM@/current' >'@RAM@/output.tmp' 2>&1
  a7c_rc=$?
  printf '\n__A7C_RC__:%s\n' "$a7c_rc" >>'@RAM@/output.tmp'
  mv '@RAM@/output.tmp' '@RAM@/output'
  rm '@RAM@/current'
 else
  sleep "${A7C_POLL:-0.2}" 2>/dev/null || sleep 1
 fi
done
"""


def _load_state():
    try:
        with open(STATE_FILE, "r", encoding="utf-8") as fh:
            return json.load(fh)
    except Exception:
        return None


def _save_state(d):
    os.makedirs(os.path.dirname(STATE_FILE), exist_ok=True)
    with open(STATE_FILE, "w", encoding="utf-8") as fh:
        json.dump(d, fh, indent=1, ensure_ascii=False)


class RootShell:
    """通过 /tmp_network 上的 root 守护进程执行命令（输入/输出都是文件）。"""

    def __init__(self, cam, ram, log):
        self.cam, self.ram, self.log = cam, ram, log
        self.n = 0

    def run(self, command, timeout=60):
        if not command.isascii():
            raise ValueError("root commands must be ASCII")
        if len(command) > 8192:
            raise ValueError("root command too long")
        self.n += 1
        marker = "__A7C_CMD_%d__" % self.n
        if self.n > 1:
            # 上一轮的 go 必须清掉，否则守护进程会重复执行
            try:
                rm_file(self.cam, self.ram + "/go", self.log)
            except JiritsuError as exc:
                if exc.code != 0x10000006:
                    raise
        put_file(self.cam, self.ram + "/input",
                 ("printf '%s\\n'\n" % marker + command + "\n").encode(), self.log)
        put_file(self.cam, self.ram + "/go", b"go\n", self.log)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                # 轮询不写日志：一次命令可能轮询几百次，会把日志淹掉
                data = get_file(self.cam, self.ram + "/output", 1 << 20)
            except JiritsuError as exc:
                if exc.code != 0x10000006:
                    raise
                data = b""
            if data.startswith((marker + "\n").encode()):
                m = re.search(rb"\n__A7C_RC__:(\d+)\n$", data)
                if m:
                    body = data[len(marker) + 1:m.start()].decode("utf8", "replace")
                    return int(m.group(1)), body
            time.sleep(0.05)
        raise TimeoutError("root command timed out: %r" % command[:60])


def _wait_ready(cam, ram, log, timeout=20.0):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        try:
            last = get_file(cam, ram + "/ready", 16384)
        except JiritsuError as exc:
            if exc.code != 0x10000006:
                raise
            last = None
        if last:
            m = re.search(rb"^Uid:[ \t]+(\d+)[ \t]+(\d+)[ \t]+(\d+)[ \t]+(\d+)[ \t]*\r?$",
                          last, re.M)
            if m:
                uids = [int(x) for x in m.groups()]
                log("  ready marker Uid=%s" % uids)
                if any(uids):
                    raise SystemExit("loaded process is not root (Uid=%s); do NOT upload again"
                                     % uids)
                return uids
        time.sleep(0.25)
    if last:
        log("  last ready marker: %r" % last[:400])
    raise TimeoutError("no root-ready marker within %.1fs" % timeout)


def _run_script(cam, ram, args, log):
    """在同一次 USB 会话里把一串 shell 命令喂给 root 守护进程。

    这是**唯一**能连续操作相机的方式：每次新建会话都会因为 0x0336 重认证
    失败而落到 StopSenser 回退路径，tmpfs 被清空、守护进程消失。
    """
    src = args.script
    if src == "-":
        lines = sys.stdin.read().splitlines()
    else:
        with open(src, "r", encoding="utf-8") as fh:
            lines = fh.read().splitlines()

    outdir = args.outdir
    if outdir:
        os.makedirs(outdir, exist_ok=True)

    shell = RootShell(cam, ram, log)
    results = []
    idx = 0
    for raw in lines:
        cmd = raw.strip()
        if not cmd or cmd.startswith("#"):
            continue
        idx += 1
        log("")
        log("[%02d] $ %s" % (idx, cmd))
        try:
            rc, out = shell.run(cmd, timeout=args.timeout)
        except Exception as exc:
            log("  !! %s: %s" % (type(exc).__name__, exc))
            results.append({"n": idx, "cmd": cmd, "rc": None, "error": repr(exc)})
            if not args.keep_going:
                raise
            continue
        body = out.rstrip("\n")
        if body:
            for line in body.splitlines():
                log("     " + line)
        log("  rc=%d" % rc)
        results.append({"n": idx, "cmd": cmd, "rc": rc, "out": out})
        if outdir:
            name = "%02d.txt" % idx
            with open(os.path.join(outdir, name), "w", encoding="utf-8",
                      errors="replace") as fh:
                fh.write(cmd + "\n--- rc=%d ---\n" % rc + out)
        if rc != 0 and not args.keep_going:
            log("  stopping (rc=%d); add --keep-going to continue" % rc)
            break

    for spec in args.pull or []:
        if "=" not in spec:
            raise SystemExit("--pull wants REMOTE=LOCAL, got %r" % spec)
        remote, local = spec.split("=", 1)
        data = get_file(cam, remote, args.max_pull)
        with open(local, "wb") as fh:
            fh.write(data)
        log("  pulled %-40s %d B -> %s  sha256=%s"
            % (remote, len(data), local, hashlib.sha256(data).hexdigest()[:16]))
        results.append({"pull": remote, "local": local, "bytes": len(data)})

    log.record(script=src, ran=len(results))
    return results


def _ensure_root(cam, args, log):
    """上传 440 B loader + run.sh 并等 ready 标记，返回 ram 工作区路径。

    这是 `root` 与 `livepatch --bring-up-root` 的共用体。
    必须共用的理由：**守护进程活不过一次进程退出** —— 新进程连上来时
    0x0336 认证一定失败，只能 StopSenser 再从 0x0D29 切回来，
    而 StopSenser 会把上一个会话起的 run.sh 杀掉。所以
    「root 一个进程、livepatch 另一个进程」这条跨会话路径不可能走通。
    """
    if not (args.enable_write and args.i_understand_code_exec):
        raise SystemExit("refusing: root needs BOTH --enable-write and "
                         "--i-understand-code-exec")
    if not os.path.isfile(LAUNCH_SO):
        raise SystemExit("missing loader: %s" % LAUNCH_SO)
    payload = open(LAUNCH_SO, "rb").read()
    if len(payload) != 440 or hashlib.sha256(payload).hexdigest() != LAUNCH_SHA256:
        raise SystemExit("loader is not the pinned 440 B build (%d B, %s)"
                         % (len(payload), hashlib.sha256(payload).hexdigest()[:16]))

    # 只读一次 version。旧版读两次做稳定性比对，但 0x0336 服务会话
    # 疑似只有十几秒寿命，省下的 1 次 GET_FILE（≈3 次 USB 往返）留给后面的
    # maps / 回读更值钱；版本不符仍然会在这里拦住。
    v = _read_version(cam, log, "root")
    if v != EXPECTED_VERSION:
        raise SystemExit("version %r != pinned %r; not proceeding" % (v, EXPECTED_VERSION))

    require_mount(cam, log)

    # 遗留文件探测要 3 次 GET_FILE。带上 --force 就跳过：调用方已经明确
    # 表示「不管里面是什么，覆盖掉」，无需再花往返去读一遍。
    if getattr(args, "force", False):
        log("  --force: skip leftover probe of /tmp/jiritsu (saves 3 GETs)")
    else:
        for p in ("/tmp/jiritsu/run.sh", "/tmp/jiritsu/libJit.so", "/tmp/jiritsu/out.txt"):
            try:
                d = get_file(cam, p, 65536, log)
            except JiritsuError as exc:
                if exc.code == 0x10000006:
                    continue
                raise
            h = hashlib.sha256(d).hexdigest()[:16]
            raise SystemExit("existing %s (%d B, sha256 %s): inspect before "
                             "overwriting, or pass --force" % (p, len(d), h))

    ram = RAM_PREFIX + uuid.uuid4().hex[:12]
    script = ROOT_SCRIPT_TMPL.replace("@RAM@", ram).encode()
    log("  ram workspace: %s" % ram)
    _save_state({"ram": ram, "phase": "uploading",
                 "started": datetime.now().isoformat(timespec="seconds")})

    put_file(cam, "/tmp/jiritsu/run.sh", script, log)
    log("  run.sh uploaded (%d B)" % len(script))

    # 写 libJit.so 会在 Jiritsu 进程里 dlopen 并执行构造函数(-> /bin/sh run.sh)。
    # 应答可能拿不到（进程重启），所以这一步的失败不当作失败，交给 ready 标记裁决。
    try:
        put_file(cam, "/tmp/jiritsu/libJit.so", payload, log)
    except Exception as exc:
        log("  libJit.so upload returned %s: %s" % (type(exc).__name__, exc))
        log("  (constructor may still have run; checking ready marker)")

    try:
        uids = _wait_ready(cam, ram, log, timeout=args.timeout)
    except Exception as exc:
        log("  ready wait failed: %s: %s" % (type(exc).__name__, exc))
        log("  state kept at %s; retry later with: a7c_jiritsu.py wait" % STATE_FILE)
        raise
    st = _load_state() or {}
    st.update(phase="ready", uids=uids,
              ready_at=datetime.now().isoformat(timespec="seconds"))
    _save_state(st)
    log("  ROOT OK — workspace %s" % ram)
    log.record(root="ready", ram=ram, uids=uids)
    return ram


def cmd_root(cam, args, log):
    """上传 440 B loader + run.sh，拿到 root 守护进程（可顺带跑 --script）。"""
    ram = _ensure_root(cam, args, log)
    if not args.script:
        log("")
        log("  WARNING: /tmp_network and the daemon die with this USB session.")
        log("           Use --script FILE to run commands before the session ends,")
        log("           or livepatch --bring-up-root to patch in this same session.")
        return

    _run_script(cam, ram, args, log)


def cmd_wait(cam, args, log):
    st = _load_state()
    if not st or not st.get("ram"):
        raise SystemExit("no saved root session (%s)" % STATE_FILE)
    require_mount(cam, log)
    uids = _wait_ready(cam, st["ram"], log, timeout=args.timeout)
    st.update(phase="ready", uids=uids,
              ready_at=datetime.now().isoformat(timespec="seconds"))
    _save_state(st)
    log("  ROOT OK — workspace %s" % st["ram"])


def cmd_sh(cam, args, log):
    if not args.enable_write:
        raise SystemExit("refusing: sh drives the root daemon (writes files); "
                         "add --enable-write")
    log("  NOTE: the daemon only lives inside the USB session that created it —")
    log("        across sessions prefer 'root --script FILE'.")
    st = _load_state()
    if not st or not st.get("ram"):
        raise SystemExit("no saved root session; run 'root' first")
    require_mount(cam, log)
    shell = RootShell(cam, st["ram"], log)
    rc, out = shell.run(args.command, timeout=args.timeout)
    log("  rc=%d" % rc)
    if out:
        log("--- stdout ---")
        log(out.rstrip("\n"))
        log("--- end ---")
    log.record(sh=args.command, rc=rc, ram=st["ram"])
    if rc != 0:
        raise SystemExit("root command exited %d" % rc)


def cmd_cleanup(cam, args, log):
    if not args.enable_write:
        raise SystemExit("refusing: cleanup deletes files; add --enable-write")
    st = _load_state()
    files = "/tmp/jiritsu/run.sh /tmp/jiritsu/libJit.so /tmp/jiritsu/out.txt"
    done = False
    if st and st.get("ram"):
        try:
            shell = RootShell(cam, st["ram"], log)
            rc, out = shell.run("cd /; rm -f %s; rm -rf %s" % (files, st["ram"]),
                                timeout=args.timeout)
            log("  root cleanup rc=%d %r" % (rc, out.strip()[:120]))
            done = True
        except Exception as exc:
            log("  root cleanup unavailable (%s: %s); falling back to cmd 18"
                % (type(exc).__name__, exc))
    if not done:
        for p in files.split():
            try:
                rm_file(cam, p, log)
            except JiritsuError as exc:
                log("  rm %s -> %s" % (p, exc))
            except Exception as exc:
                log("  rm %s -> %r" % (p, exc))

    for p in files.split():
        try:
            get_file(cam, p, 64, log)
        except JiritsuError as exc:
            log("  confirmed gone: %-28s 0x%08X" % (p, exc.code))
        except Exception as exc:
            log("  confirm %-28s %r" % (p, exc))
        else:
            log("  !! still readable: %s" % p)

    try:
        st2, _ = jcmd(cam, J_CMD_MOUNT, b"\x00\x01", log)
        log("  unmount(00 01) -> 0x%08X %s" % (st2, status_name(st2)))
    except Exception as exc:
        log("  unmount raised: %r" % (exc,))
    try:
        if os.path.isfile(STATE_FILE):
            os.remove(STATE_FILE)
            log("  removed %s" % STATE_FILE)
    except Exception as exc:
        log("  state file: %r" % (exc,))


def _validate_req(data: bytes, name: str, log):
    """本地复算 guard main() 的 req 校验（头 + FNV-1a），脏文件不上机。

    req = 0x20 头（8×u32 LE）+ 416 B payload；头布局
    magic=0x4D544852 / ver=1 / op / 0x1A0 / 0 / checksum / 0x4A0(=STATE_SIZE) / 0，
    checksum = FNV-1a(payload)。与 guard.c:328-337 逐项对应。
    """
    if len(data) != 448:
        raise SystemExit("req %s: %d B, expected 448 = 0x20 header + 416 payload"
                         % (name, len(data)))
    h = [int.from_bytes(data[i:i + 4], "little") for i in range(0, 32, 4)]
    if (h[0] != 0x4D544852 or h[1] != 1 or h[2] > 2 or h[3] != 416
            or h[3] % 4 or h[6] != 0x4A0):
        raise SystemExit("req %s: header mismatch: %s"
                         % (name, ["0x%08X" % x for x in h]))
    payload = data[32:32 + h[3]]
    s = 2166136261
    for b in payload:
        s = ((s ^ b) * 16777619) & 0xFFFFFFFF
    if s != h[5]:
        raise SystemExit("req %s: FNV-1a mismatch got %08X want %08X"
                         % (name, s, h[5]))
    log("  req header OK: ver=%d op=%d payload=%d state_size=%d checksum=%08X"
        % (h[1], h[2], h[3], h[6], h[5]))
    return h


RAM_FSS = ("tmpfs", "ramfs", "rootfs")  # 写进去不碰 flash 的文件系统


def _cover_fstype(mounts_text, path):
    """从 /proc/mounts 文本里找覆盖 path 的挂载点，返回其 fstype（最长前缀匹配）。

    只认 /proc/mounts 里真实存在的挂载关系：path 自身是挂载点则直接命中，
    否则取「路径前缀（按目录分量）」最长的那条。找不到就返回 None（= 不放行）。
    同一挂载点堆叠多次时**后挂载的生效**（/proc/mounts 按挂载顺序排列），
    所以等长时取后面的那条 —— 2026-12-03 实测 A7C 的 `/` 就是
    `rootfs / rootfs` 后面又叠了 `/dev/nflasha7 / ext2 ro`，生效的是 ext2。
    """
    best_len, best_type = -1, None
    for line in mounts_text.splitlines():
        parts = line.split()
        if len(parts) < 3:
            continue
        mnt, fstype = parts[1], parts[2]
        if mnt != "/" and not path.startswith(mnt.rstrip("/") + "/") and path != mnt:
            continue
        if len(mnt) >= best_len:
            best_len, best_type = len(mnt), fstype
    return best_type


def cmd_guard(cam, args, log):
    """跑 vendor 交付件 a7c-look-guard.elf（nolan）——op=0 只读 check / op=1 安装 / op=2 卸载。

    guard 是 main(void)：从**固定路径** /tmp_bt/a6400-ui-load.req 读 req
    （0x20 头 + 416 B payload，h[2]=op），自行解析 maps/mem 找 hook/code/state。
    必须单会话完成（root 守护进程活不过进程退出）。红线：/tmp_bt 必须是 tmpfs 才写。
    """
    if not (args.enable_write and args.i_understand_code_exec):
        raise SystemExit("refusing: guard runs vendor code on the camera; needs BOTH "
                         "--enable-write and --i-understand-code-exec")
    with open(args.req, "rb") as fh:
        req = fh.read()
    with open(args.elf, "rb") as fh:
        elf = fh.read()
    h = _validate_req(req, args.req, log)
    op = h[2]
    if args.expect_op is not None and op != args.expect_op:
        raise SystemExit("req op=%d != --expect-op %d" % (op, args.expect_op))
    so = None
    if args.so:
        with open(args.so, "rb") as fh:
            so = fh.read()
    log("  guard elf : %d B sha256=%s" % (len(elf), hashlib.sha256(elf).hexdigest()[:16]))
    log("  req       : %d B op=%d sha256=%s"
        % (len(req), op, hashlib.sha256(req).hexdigest()[:16]))
    if so is not None:
        log("  ui2 .so   : %d B sha256=%s" % (len(so), hashlib.sha256(so).hexdigest()[:16]))

    ram = _ensure_root(cam, args, log)
    shell = RootShell(cam, ram, log)

    # 红线：/tmp_bt 必须是 RAM 文件系统（guard 的 req 固定路径、payload 的 dlopen
    # 路径都在这下面）。相机 busybox **没有 df/readlink**（20261203-001438 实测
    # rc=127），用 /proc/mounts 判定。A7C 实测（20261203-002032）：/tmp_bt 不是
    # 挂载点，落在 `/`（/dev/nflasha7 ext2 **ro** 的 flash 根）上，jiritsu 直写
    # 报 0x10000008；所以不是 RAM 时由 root 先在 /tmp_bt 上盖一层 tmpfs
    # （纯 RAM，零 flash 写）再落 req/so。
    rc, out = shell.run("cat /proc/mounts; echo __LS__; ls -ld /tmp_bt",
                        timeout=args.timeout)
    log("  /tmp_bt probe rc=%d" % rc)
    for line in out.splitlines():
        log("    " + line)
    mounts_text, _, ls_text = out.partition("__LS__")
    path = "/tmp_bt"
    m = re.search(r" -> (\S+)", ls_text)
    if m:  # /tmp_bt 是符号链接 -> 跟着目标走再判定
        tgt = m.group(1)
        path = tgt if tgt.startswith("/") else "/" + tgt
        log("  /tmp_bt is a symlink -> %s (checking the target)" % path)
    fstype = _cover_fstype(mounts_text, path)
    if fstype not in RAM_FSS and path == "/tmp_bt":
        log("  %s is on %r (not RAM) -> mounting a tmpfs over /tmp_bt" % (path, fstype))
        rc2, out2 = shell.run(
            "mount -t tmpfs -o size=256k tmpfs /tmp_bt || "
            "busybox mount -t tmpfs -o size=256k tmpfs /tmp_bt; "
            "echo __MOUNTS__; cat /proc/mounts", timeout=args.timeout)
        log("  tmpfs mount rc=%d" % rc2)
        for line in out2.splitlines():
            log("    " + line)
        mounts_text = out2.partition("__MOUNTS__")[2] or out2
        fstype = _cover_fstype(mounts_text, path)
    if fstype not in RAM_FSS:
        raise SystemExit("refusing: %s is on %r and no tmpfs could be mounted over "
                         "/tmp_bt — the req write could hit flash; stop and investigate"
                         % (path, fstype))
    log("  /tmp_bt fs check OK: %s on %s" % (path, fstype))

    # 落 req/so：jiritsu cmd-16 直写 /tmp_bt 报 0x10000008（20261203-002032），
    # 改为 jiritsu 只写 RAM 工作区（/tmp_network，已验证通道），再由 root 守护
    # 进程 cat 拷进 /tmp_bt，最后 GET_FILE 回读逐字节校验。
    def _stage(remote, data, tag):
        stage = ram + "/guard-" + tag + ".bin"
        put_file(cam, stage, data, log)
        rc3, out3 = shell.run("cat %s > %s" % (stage, remote), timeout=args.timeout)
        log("  stage %s rc=%d %s" % (remote, rc3, (out3 or "").strip()))
        if rc3 != 0:
            raise SystemExit("refusing: could not stage %s via the root daemon"
                             % remote)
        back = get_file(cam, remote, max(len(data), 4096), log)
        if back != data:
            raise SystemExit("refusing: readback mismatch for %s (%d vs %d B)"
                             % (remote, len(back), len(data)))
        log("  staged %-32s %d B  readback OK  sha256=%s"
            % (remote, len(data), hashlib.sha256(data).hexdigest()[:16]))

    _stage("/tmp_bt/a6400-ui-load.req", req, "req")
    log.record(guard_req_op=op, req_sha256=hashlib.sha256(req).hexdigest(),
               outside_tmp=True)
    elf_path = ram + "/a7c-look-guard.elf"
    put_file(cam, elf_path, elf, log)
    if so is not None:
        _stage("/tmp_bt/a7c-look-ui2.so", so, "so")
        log.record(guard_so_sha256=hashlib.sha256(so).hexdigest(), outside_tmp=True)

    rc, out = shell.run("chmod 755 %s && %s" % (elf_path, elf_path),
                        timeout=args.timeout)
    log("--- guard output (shell rc=%d) ---" % rc)
    for line in out.splitlines():
        log("  " + line)
    log("--- end guard output ---")
    log.record(guard_op=op, guard_rc=rc, guard_out=out)

    bad = [m for m in ("GUARD_PREFLIGHT_FAIL", "GUARD_FAIL", "ROLLBACK result=1")
           if m in out]
    if op == 1:
        want = ["INSTALLED"]
    elif op == 2:
        want = ["REMOVED"]
    else:
        want = ["CHECK op=0"]
    if args.expect_hook:
        want.append("hook=" + args.expect_hook.lower())
    missing = [w for w in want if w.lower() not in out.lower()]
    if rc != 0 or bad or missing:
        raise SystemExit("guard verdict: FAIL (shell rc=%d, markers=%s, missing=%s)"
                         % (rc, bad, missing))
    log("  guard verdict: PASS (op=%d)" % op)


def _maps_base(maps_text, soname):
    """从 /proc/<pid>/maps 里取某个 .so 的 LOAD1 起点（r-xp + offset 0）。"""
    for line in maps_text.splitlines():
        parts = line.split()
        if len(parts) < 6:
            continue
        rng, perms, off, path = parts[0], parts[1], parts[2], parts[5]
        if not path.endswith("/" + soname):
            continue
        try:
            if perms.startswith("r-x") and int(off, 16) == 0:
                return int(rng.split("-")[0], 16)
        except ValueError:
            continue
    return None


def _maps_entry(maps_text, addr):
    """返回覆盖 addr 的那一条 maps（lo/hi/perms/off/path），没有就 None。"""
    for line in maps_text.splitlines():
        parts = line.split()
        if len(parts) < 5:
            continue
        try:
            lo, hi = (int(x, 16) for x in parts[0].split("-"))
        except ValueError:
            continue
        if lo <= addr < hi:
            return dict(lo=lo, hi=hi, perms=parts[1],
                        off=int(parts[2], 16) if len(parts) > 2 else None,
                        path=parts[5] if len(parts) > 5 else "")
    return None


def _gate_memory_layout(maps_text, bases, log):
    """写内存前的两条硬门禁；任一不过 -> SystemExit，一个字节都不写。

    1) cave host：base(libObj)+0x58B352 必须在 r-xp 且 offset==0 的 libObj 段里。
       「VA == 文件偏移」只在 LOAD1 成立，换版本就不成立。
    2) state slot：base(libObj)+0x1493F40 必须在 libObj **自己的**匿名 rw-p 页里，
       且该匿名 VMA 紧接 libObj 文件支撑的 rw-p 段（不连续 = 落到堆/别的匿名区）。
       状态槽写错 = 判错就崩，这是唯一兜底。
    """
    base = bases.get("libObj.so")
    if base is None:
        raise SystemExit("gate: no libObj.so base in maps")
    if base != 0x063BD000:
        log("  gate WARN: libObj base = 0x%08X (2.03 实测是 0x063BD000)" % base)

    host = base + CAVE_HOST_FILE
    ent = _maps_entry(maps_text, host)
    if not ent or not ent["perms"].startswith("r-x") or ent["off"] != 0 \
            or not ent["path"].endswith("/libObj.so"):
        log("  gate FAIL: cave host 0x%08X not in r-xp offset-0 libObj: %r" % (host, ent))
        raise SystemExit("gate refused: cave host mapping mismatch (nothing written)")

    slot = base + STATE_VA_LIBOBJ
    ent2 = _maps_entry(maps_text, slot)
    if not ent2 or not ent2["perms"].startswith("rw") or ent2["path"]:
        log("  gate FAIL: state slot 0x%08X not in anon rw-p: %r" % (slot, ent2))
        raise SystemExit("gate refused: state slot is not anon rw-p (nothing written)")

    # 「匿名 rw-p」还不够：堆/栈也是匿名 rw-p。状态槽必须是 **libObj 自己的
    # .bss 页** —— 判据是它所在的匿名 VMA 紧接在 libObj 文件支撑的 rw-p 段之后
    # （Linux 把 PT_LOAD 的 memsz 尾部按 set_brk() 映射成相邻匿名页，起点 =
    # page_align_up(vaddr+filesz)）。不连续就说明它不是 libObj 的 bss。
    rw_file = None
    for line in maps_text.splitlines():
        parts = line.split()
        if len(parts) < 6:
            continue
        if parts[1].startswith("rw") and parts[5].endswith("/libObj.so"):
            lo, hi = (int(x, 16) for x in parts[0].split("-"))
            rw_file = (lo, hi)
            break
    if rw_file is None:
        raise SystemExit("gate refused: no file-backed rw-p libObj mapping (nothing written)")
    if ent2["lo"] != rw_file[1]:
        log("  gate FAIL: state slot VMA 0x%08X-0x%08X is NOT contiguous with "
            "libObj rw-p end 0x%08X" % (ent2["lo"], ent2["hi"], rw_file[1]))
        raise SystemExit("gate refused: state slot is not libObj's .bss "
                         "(writes would hit foreign anon memory)")

    # 再加一条：槽必须整块落在 **memsz 末端到页末的 slack** 里，不能压进
    # libObj 自己声明的 .bss 对象（[vaddr+filesz, vaddr+memsz)），也不能越过
    # 页末去碰紧邻的下一个 .so（本机就是 libmpr.so 的 r-xp）。
    slack_lo = base + LIBOBJ_BSS_MEMSZ_END_VA
    slack_hi = base + LIBOBJ_BSS_END_VA
    if not (slack_lo <= slot and slot + STATE_SLOT_BYTES <= slack_hi):
        log("  gate FAIL: state slot 0x%08X..+%d not inside slack 0x%08X-0x%08X"
            % (slot, STATE_SLOT_BYTES, slack_lo, slack_hi))
        raise SystemExit("gate refused: state slot is not inside the bss page slack "
                         "(would overwrite a libObj object or cross into the next .so)")

    log("  gate ok: cave host  0x%08X in %-4s off=0x%X %s"
        % (host, ent["perms"], ent["off"], ent["path"]))
    log("  gate ok: state slot 0x%08X..0x%08X in %-4s anon %08X-%08X "
        "(bss of libObj, contiguous with rw-p end 0x%08X)"
        % (slot, slot + STATE_SLOT_BYTES, ent2["perms"], ent2["lo"], ent2["hi"],
           rw_file[1]))
    log("  gate ok: slot is in page slack 0x%08X-0x%08X (%d B free, %d B margin "
        "to the next mapping)"
        % (slack_lo, slack_hi, slack_hi - slack_lo, slack_hi - (slot + STATE_SLOT_BYTES)))


def _gate_plan(maps_text, bases, plan, log):
    """逐段断言：每个补丁区间必须落在一个 r-xp 且文件偏移对得上的映射里。

    `_gate_memory_layout()` 只认 libObj 的洞穴宿主与状态槽；本函数覆盖
    全部 soname（含 viewUnified2.so 的 1~4 B 段），并且用
    「maps 行 offset + (addr - lo) == 计划里的文件偏移」做恒等校验，
    避免把补丁写到同名 .so 的另一个映射（如 rw-p 的 .data）里。

    ⚠️ `r-xp` 这条断言**不是**冗余的合法性检查，它是 **I-cache 同步的触发条件**：
    `/proc/<pid>/mem` 的写走 `access_remote_vm → copy_to_user_page →
    flush_ptrace_access()`（Sony 2.03 `arch/arm/mm/flush.c:118`），而那里
    ARMv7 VIPT-non-aliasing 分支是
        `if (vma->vm_flags & VM_EXEC) { ... __cpuc_coherent_kern_range(...) ... }`
    —— 页不带 `x` 就一点 I-cache 维护都不做，改的是代码却跑的是旧指令。
    详见 findings/2026-12-01-icache-coherency-confirmed-by-kernel-source.md。
    **不要把它当优化删掉。**
    """
    bad = []
    for p in plan:
        lo = p.get("addr") or (bases[p["soname"]] + p["off"])
        hi = lo + len(p["new"])
        ent = _maps_entry(maps_text, lo)
        ent_end = _maps_entry(maps_text, hi - 1)
        if not ent or not ent_end or ent["lo"] != ent_end["lo"]:
            bad.append((p, "range crosses mapping boundary or is unmapped", ent))
            continue
        if not ent["perms"].startswith("r-x"):
            # load-bearing：这里同时是「内核会不会 flush I-cache」的开关。
            # flush_ptrace_access() 只在 vma->vm_flags & VM_EXEC 时维护 I-cache。
            bad.append((p, "not r-xp (also disables kernel I-cache flush)", ent))
            continue
        if not ent["path"].endswith("/" + p["soname"]):
            bad.append((p, "path mismatch", ent))
            continue
        want_off = ent["off"] + (lo - ent["lo"])
        if want_off != p["off"]:
            bad.append((p, "file offset mismatch (maps says 0x%X, plan says 0x%X)"
                        % (want_off, p["off"]), ent))
            continue
        log("  plan ok: %-16s #%d 0x%08X..0x%08X in %s off=0x%X"
            % (p["soname"], p["index"], lo, hi - 1, ent["perms"], ent["off"]))
    if bad:
        p, why, ent = bad[0]
        log("  gate FAIL: %s #%d: %s: %r" % (p["soname"], p["index"], why, ent))
        raise SystemExit("gate refused: %d patch range(s) failed layout check "
                         "(nothing written)" % len(bad))


def _find_pid_by_map(shell, soname, args, log):
    """按 /proc/*/maps 里出现的 soname 反查持有它的进程。

    不能用 `pidof im.elf`：真机上 im.elf 的进程名并不是 im.elf
    （早期主机实测：PID 162 是靠 maps 里出现 libObj.so 反查出来的，
    `pidof im.elf` 返回空）。这里用 `grep -l` 一次拿到 /proc/<pid>/maps 路径。
    """
    rc, out = shell.run("grep -l %s /proc/[0-9]*/maps 2>/dev/null" % soname,
                        timeout=args.timeout)
    pids = []
    for tok in out.split():
        t = tok.strip()
        if t.startswith("/proc/") and t.endswith("/maps"):
            pid = t[len("/proc/"):-len("/maps")]
            if pid.isdigit():
                pids.append(pid)
    if not pids:
        raise SystemExit("no process maps %s (rc=%d out=%r)" % (soname, rc, out[:200]))
    pid = pids[0]
    log("  pid holding %s = %s%s"
        % (soname, pid, "" if len(pids) == 1 else " (also %s)" % pids[1:]))
    return pid


def _verify_orig_bytes(cam, shell, st, plan, pid, args, log):
    """逐段回读 /proc/<pid>/mem，确认现网字节 == 钉住的 orig。

    只读：把 10 段 dd 的结果**追加进同一个 verify.bin**，只取回一次。
    旧版是每段一次 shell.run + 一次 get_file（≈40 次 USB 往返），
    而 0x0336 服务会话疑似只有十几秒寿命 —— 40 次往返必然中途断。
    现在整个校验 ≈4 次往返。dd 不带 of= 时写 stdout，所以 `>>` 就是追加。
    """
    verify = st["ram"] + "/verify.bin"
    parts = [": > %s" % verify]
    for p in plan:
        parts.append("dd if=/proc/%s/mem bs=1 skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, p["addr"], len(p["orig"]), verify))
    parts.append("echo VDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=args.timeout)
    if rc != 0 or "VDONE" not in out:
        raise SystemExit("batched read-back failed (rc=%d out=%r)" % (rc, out[:200]))

    blob = get_file(cam, verify, 65536, log)
    total = sum(len(p["orig"]) for p in plan)
    if len(blob) != total:
        raise SystemExit("verify.bin is %d B, expected %d B" % (len(blob), total))
    # 幂等：一段的现网值只要是 orig（未打）或 new（已打）都接受。
    # 否则「写了一半后重跑」会被整体拒绝，永久卡在半装状态 —— 只能冷启动救。
    pos = 0
    for p in plan:
        seg = blob[pos:pos + len(p["orig"])]
        if seg == p["new"]:
            p["already"] = True
        elif seg == p["orig"]:
            p["already"] = False
        else:
            raise SystemExit("%s#%d 现网值既非 orig 也非 new：%s（orig=%s new=%s）"
                             % (p["soname"], p["index"], seg.hex(),
                                p["orig"].hex(), p["new"].hex()))
        pos += len(p["orig"])
    done = sum(1 for p in plan if p["already"])
    log("  orig/new 校验通过：%d 段待写，%d 段已是补丁值（幂等跳过）"
        % (len(plan) - done, done))


def _probe_bss(cam, shell, st, pid, base, args, log):
    """只读、**自带正负对照**的探测：证明 slack 真是零，且证明这次读真的读到了匿名页。

    为什么要有对照：早期主机验证在真机上用 `dd | grep -a -o -P '[^\\x00]'` 计数，
    三次都返回 0；但正对照（0x8000 代码段）也返回 0 —— 是 **grep -P 不支持**
    导致判据静默失效（真机上 `-P` 不报错、直接 0 行）。同理，dd 失败或
    **匿名页读不出来**时，我们也会读回一片 0，看起来「正好证明 slack 是零」。

    所以这里把对照和被测量的东西放进 **同一个 4 KB 页**，谁也无法单独失效：

      读 [0x1493000, 0x1494000) 整整一页 + 上界 16 B，一次 dd 追加、一次 GET_FILE
      ① 长度断言 —— 必须是 4096+16 B；短一个字节就判「判据坏了」；
      ② 同页正对照 —— 页内 [0, 0xF24) 是 libObj 真实 .bss，**必须有非零字节**；
         全零就说明「匿名页读不出来」，此时 slack 的全零毫无意义，必须停手；
      ③ 负对照 —— 页内 [0xF24, 0x1000) 就是 slack 220 B，必须全零；
      ④ 上界 —— 0x1494000 起 16 B 必须是 libmpr.so 的 `\\x7fELF`，
         反向确认 bss 段确实止于这里（不是我们算错了地方）。

    四条都过才算数；任一条不过就 SystemExit —— 宁可 dry-run 不绿，也不能「绿了但没验证」。
    判据全部在**主机侧 Python** 上做，不依赖相机上有没有 od/tr/wc/grep -P。
    """
    path = st["ram"] + "/bss.bin"
    page_va = LIBOBJ_BSS_LAST_PAGE_VA                   # 0x01493000
    page_lo = base + page_va                            # 0x07850000
    slack_off = LIBOBJ_BSS_MEMSZ_END_VA - page_va       # 0xF24
    next_lo = base + LIBOBJ_BSS_END_VA                  # 0x07851000
    rc, out = shell.run(
        ": > %s ; "
        "/bin/dd if=/proc/%s/mem bs=1 skip=%d count=4096 2>/dev/null >> %s ; "
        "/bin/dd if=/proc/%s/mem bs=1 skip=%d count=16 2>/dev/null >> %s ; echo BDONE"
        % (path, pid, page_lo, path, pid, next_lo, path), timeout=args.timeout)
    if rc != 0 or "BDONE" not in out:
        raise SystemExit("bss probe failed to run (rc=%d out=%r); refusing to continue"
                         % (rc, out[:160]))
    blob = get_file(cam, path, 16384, log)
    if len(blob) != 4096 + 16:
        raise SystemExit("bss probe read %d B, expected 4112 B -> the probe itself is "
                         "broken (short dd), refusing to treat silence as zeros"
                         % len(blob))

    page = blob[:4096]
    nxt = blob[4096:]
    ctrl = page[:slack_off]
    slack = page[slack_off:]
    nz_ctrl = [(i, b) for i, b in enumerate(ctrl) if b]
    nz_slack = [(i, b) for i, b in enumerate(slack) if b]

    log("  bss probe ① same-page control %08X..+0xF24 -> %d/%d non-zero"
        % (page_lo, len(nz_ctrl), len(ctrl)))
    log("  bss probe ② slack             %08X.. -> %d/%d non-zero"
        % (page_lo + slack_off, len(nz_slack), len(slack)))
    log("  bss probe ③ next mapping      %08X.. -> %s"
        % (next_lo, nxt[:8].hex()))

    # ② 同页正对照：真实 .bss 必须非零，否则「这个页读得出来」这件事没成立
    if not nz_ctrl:
        raise SystemExit("bss probe control is ALL ZERO -> either the anon page is not "
                         "readable or dd read nothing; the slack result would be "
                         "meaningless, refusing to continue")

    # ④ 上界：slack 之后必须正好是 libmpr 的 ELF 魔数
    if nxt[:4] != b"\x7fELF":
        raise SystemExit("bss probe: 0x%08X does not start with \\x7fELF (got %s) -> "
                         "bss/next-mapping boundary is not what we assumed"
                         % (next_lo, nxt[:4].hex()))

    # ③ 负对照：slack 必须全零
    if nz_slack:
        log("    slack non-zero sample: %s"
            % ", ".join("+0x%X=0x%02X" % x for x in nz_slack[:8]))
        raise SystemExit("bss probe: slot slack is NOT zero -> something already uses "
                         "these 220 bytes; do not write")

    log("    OK: slack untouched since page zero-fill (这只能说明没人踩过这块；"
        "读通道是否正常由同页非零对照证明) | boundary = libmpr ELF magic")


def _bundle_plan(plan):
    """把所有补丁字节拼成一个 bundle，并给每段标上 skip（bundle 内偏移）。

    单独 put 每段是 3 次 USB 往返（select+write+GET 回读），10 段 = 30 次；
    0x0336 服务会话只有十几秒，传完就没时间写了。拼成一个 bundle 只花 3 次。
    """
    off = 0
    for p in plan:
        p["skip"] = off
        off += len(p["new"])
    return b"".join(p["new"] for p in plan)


def _dd_write_args(skip, addr, length):
    """挑 dd 的块大小，保证「可执行段 = 一次原子写」。

    BusyBox dd 每个块做一次 read()+write()；bs=1 时一条 4 字节 Thumb-2 指令
    会被拆成 4 次 1 字节写，中间态是垃圾（例：hook 的
    `2de9f04f -> 6bf05fb3`，写成 `6b e9 f0 4f` 会被解成
    `strd r4,pc,[fp,#-0x3c0]!`，立刻跑飞）。
    内核侧 /proc/pid/mem 每次 write 走 mem_rw -> access_remote_vm ->
    copy_to_user_page(memcpy + flush_ptrace_access)，所以「一次 write」=
    「一次 memcpy + 一次 cache 维护」。

    取 4/2/1 中同时整除 addr / skip / len 的最大值：
      4 字节对齐的 32-bit store 在 ARMv7 上是 single-copy atomic；
      2 字节store 对 16-bit 指令同理；1 字节只用于「只改立即数」的 16-bit 指令。
    详见 10-patch/findings/2026-12-01-touch-apply-bs1-tears-instructions.md
    """
    for bs in (4, 2, 1):
        if addr % bs == 0 and skip % bs == 0 and length % bs == 0:
            return bs, skip // bs, length // bs, addr // bs
    raise AssertionError("no common block size")


def cmd_livepatch(cam, args, log):
    """把 10-patch/ram_patch 的 10 段差异写进 im.elf 的内存（进程内补丁）。"""
    st = _load_state()
    need_bring_up = bool(getattr(args, "bring_up_root", False)) or not (
        st and st.get("ram") and st.get("phase") == "ready")
    if need_bring_up:
        # 跨会话的 ready 状态不可信：新进程连上来会 StopSenser，旧守护进程已死。
        # 在这里就地 bring-up，保证「root + 打补丁」发生在同一次 USB 会话里。
        log("  no usable root session; bringing one up inside THIS session")
        _ensure_root(cam, args, log)
        st = _load_state()
    if not args.apply and not args.dry_run:
        raise SystemExit("choose --dry-run (print plan) or --apply (patch memory)")
    if args.apply and not args.enable_write:
        raise SystemExit("refusing: --apply writes process memory; add --enable-write")

    runs_path = os.path.join(RAM_PATCH_DIR, "runs.json")
    if not os.path.isfile(runs_path):
        raise SystemExit("missing %s" % runs_path)
    with open(runs_path, "r", encoding="utf-8") as fh:
        runs = json.load(fh)

    plan = []
    for soname, items in runs.items():
        for it in items:
            with open(os.path.join(RAM_PATCH_DIR, it["orig_file"]), "rb") as fh:
                orig = fh.read()
            with open(os.path.join(RAM_PATCH_DIR, it["new_file"]), "rb") as fh:
                new = fh.read()
            if len(orig) != it["len"] or len(new) != it["len"]:
                raise SystemExit("bad run length for %s #%d" % (soname, it["index"]))
            plan.append(dict(soname=soname, off=it["offset"], orig=orig, new=new,
                             index=it["index"]))
    log("  %d runs from %s" % (len(plan), runs_path))

    shell = RootShell(cam, st["ram"], log)
    require_mount(cam, log)

    # 进程名不是 im.elf（真机实测），必须按 maps 反查持有 libObj.so 的进程。
    pid = _find_pid_by_map(shell, next(iter(runs)), args, log)

    # 读完整 maps：状态槽在 libObj 的匿名 BSS 页里，那一行没有路径名，
    # 用 grep libObj.so 抓不到。
    rc, maps = shell.run("cat /proc/%s/maps" % pid, timeout=args.timeout)
    if rc != 0:
        raise SystemExit("cannot read /proc/%s/maps" % pid)
    log("  maps lines: %d" % len(maps.splitlines()))

    # 把完整 maps 落盘，并挑出跨核相关的行写进日志。这样一次会话既做了
    # 只读 dry-run 也把既有流程要的 /dev/uipc、/dev/mem、libBizFw 等
    # 基址一并带回来，省掉一次「为只读侦察再拔插一次」的会话。
    maps_path = os.path.join(LOG_DIR, "%s_maps_%s.txt" % (log.stamp, pid))
    try:
        with open(maps_path, "w", encoding="utf-8") as fh:
            fh.write(maps)
        log("  full maps saved -> %s" % maps_path)
    except OSError as exc:
        log("  (could not save maps: %s)" % exc)
    for line in maps.splitlines():
        if any(k in line for k in ("libBizFw", "libMWF", "libosal_uipc",
                                   "libObj.so", "viewUnified2", "/dev/uipc",
                                   "/dev/mem", "rw-s")):
            log("    " + line)

    bases = {}
    for soname in runs:
        base = _maps_base(maps, soname)
        if base is None:
            log("  maps dump:")
            for line in maps.splitlines():
                log("    " + line)
            raise SystemExit("%s has no r-xp offset-0 mapping" % soname)
        bases[soname] = base
        log("  %-16s base = 0x%08X" % (soname, base))

    # 写前硬门禁（dry-run 也跑，这样 dry-run 就能判断能不能上机）
    _gate_memory_layout(maps, bases, log)

    for p in plan:
        p["addr"] = bases[p["soname"]] + p["off"]
        log("  %-16s #%d  file 0x%06X -> mem 0x%08X  %3d B  %s..%s"
            % (p["soname"], p["index"], p["off"], p["addr"], len(p["new"]),
               p["new"][:4].hex(), p["new"][-4:].hex()))

    # 逐段门禁：每个区间都要落到对应 soname 的 r-xp 页，且文件偏移对得上
    _gate_plan(maps, bases, plan, log)

    # 内容门禁（dry-run 也跑）：逐段回读，确认现网字节 == 钉住的 orig。
    # 布局门禁查的是「映射是否合法」，查不出「目标内容是否还是原指令」；
    # 固件被别的补丁改过时只有这一步能发现。
    _verify_orig_bytes(cam, shell, st, plan, pid, args, log)

    # 只读佐证：状态槽所在 bss 页应为零（回应「是不是堆」的争议）
    _probe_bss(cam, shell, st, pid, bases["libObj.so"], args, log)

    if args.dry_run:
        log("  dry-run only; nothing written. Re-run with --apply --enable-write")
        log.record(livepatch="dry-run", pid=pid, bases=bases, runs=len(plan))
        return

    # 2) 所有补丁字节拼成 **一个** bundle 上传一次。
    #    每段单独 put 是 3 次 USB 往返（select+write+GET 回读），10 段 = 30 次；
    #    0x0336 会话只有十几秒，那样传完就已经没时间写了。
    bundle = st["ram"] + "/patch.bundle"
    put_file(cam, bundle, _bundle_plan(plan), log)
    # 不能 kill -STOP：root 守护进程是 im.elf(pid) 自己的线程，
    # STOP 会把执行 dd 的线程一起冻死（实测：STOP 后连下一句 echo 都不执行）。
    # 改为「静默窗口」写入：cave 先写（hook 未生效前不会被执行），
    # viewUnified2 中段次之，libObj 的 4 B hook 最后写，把风险窗口压到最短。
    order = sorted(plan, key=lambda p: (0 if p["soname"] == "libObj.so" and p["index"] != 0
                                        else (2 if p["soname"] == "libObj.so" else 1)))
    apply_sh = ["#!/bin/sh", "set -e"]
    for p in order:
        # BusyBox v1.34.1 的 dd 不支持 conv=（help 里没有该项），带 conv=notrunc
        # 会让 dd 解析失败 exit 1，而且不报错到 stderr。help 原文：
        #   Usage: dd [if=FILE] [of=FILE] [bs=N] [count=N] [skip=N] [seek=N]
        # 不带 conv= 也不会截断 of=，seek= 就是定位写入。
        #
        # bs 不能再用 1：bs=1 是「1 字节 = 一次 write()」，会把 4 字节指令
        # 拆成 4 个中间态。_dd_write_args 保证 4 B hook 只发一次 write()
        # （getter 是 2×2 B，中间态经 capstone 实测安全）；cave 退化成
        # 2 B×117，但它在 hook 装上之前是死代码，见
        # 10-patch/findings/2026-12-01-touch-apply-bs1-tears-instructions.md
        bs, skip_blocks, count_blocks, seek_blocks = _dd_write_args(
            p["skip"], p["addr"], len(p["new"]))
        apply_sh.append("dd if=%s of=/proc/%s/mem bs=%d skip=%d count=%d seek=%d"
                        % (bundle, pid, bs, skip_blocks, count_blocks, seek_blocks))
    # 幂等：已经等于 new 的段不再写（重跑时不会重复写同一段）
    todo = [p for p in order if not p.get("already")]

    def _write_stage(stage_name, items):
        """写一批段并立即回读校验；返回失败段列表。"""
        if not items:
            return []
        sh = ["#!/bin/sh", "set -e"]
        for p in items:
            bs, sk, ct, se = _dd_write_args(p["skip"], p["addr"], len(p["new"]))
            sh.append("dd if=%s of=/proc/%s/mem bs=%d skip=%d count=%d seek=%d"
                      % (bundle, pid, bs, sk, ct, se))
        sh.append("echo STAGE_OK")
        path = st["ram"] + "/apply_%s.sh" % stage_name
        put_file(cam, path, ("\n".join(sh) + "\n").encode(), log)
        rc, out = shell.run("sh %s" % path, timeout=args.timeout)
        log("  [%s] rc=%d out=%r" % (stage_name, rc, out.strip()[:160]))
        if rc != 0 or "STAGE_OK" not in out:
            raise SystemExit("%s 阶段写入失败 (rc=%d out=%r)" % (stage_name, rc, out[:200]))
        # 立即回读这一批
        vb = st["ram"] + "/v_%s.bin" % stage_name
        pi = [": > %s" % vb]
        for p in items:
            bs, sk, ct, se = _dd_write_args(0, p["addr"], len(p["new"]))
            pi.append("dd if=/proc/%s/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                      % (pid, bs, se, ct, vb))
        pi.append("echo VDONE")
        rc, out = shell.run(" ; ".join(pi), timeout=args.timeout)
        if rc != 0 or "VDONE" not in out:
            raise SystemExit("%s 阶段回读失败 (rc=%d)" % (stage_name, rc))
        blob = get_file(cam, vb, 65536, log)
        bad = []
        pos = 0
        for p in items:
            seg = blob[pos:pos + len(p["new"])]
            ok = seg == p["new"]
            log("    verify %-16s #%d %3d B %s" % (p["soname"], p["index"], len(p["new"]),
                                                   "OK" if ok else "MISMATCH"))
            if not ok:
                bad.append(p)
            pos += len(p["new"])
        return bad

    # 两拍（先前评审建议）：先把 hook 之外的全部写进并验证通过，
    # 再装 hook。这样 hook 一旦指向 cave，cave 已经完整就位。
    NON_HOOK = [p for p in todo if not (p["soname"] == "libObj.so" and p["index"] == 0)]
    HOOK = [p for p in todo if p["soname"] == "libObj.so" and p["index"] == 0]

    log("  --- 第 1 拍：%d 段（cave + viewUnified2），hook 暂不装 ---" % len(NON_HOOK))
    bad = _write_stage("s1", NON_HOOK)
    if bad:
        raise SystemExit("第 1 拍有 %d 段回读不符，未装 hook，可直接重跑" % len(bad))

    log("  --- 第 2 拍：装 hook（%d 段）---" % len(HOOK))
    bad = _write_stage("s2", HOOK)
    if bad:
        raise SystemExit("hook 写入后回读不符：必须立刻回滚（hook 先还原）")

    log("  APPLIED：两拍全部通过")
    rc, out = 0, "APPLIED"

    # 4) 最终整体回读（所有段，含幂等跳过的），一次取回。
    verify = st["ram"] + "/verify_final.bin"
    parts = [": > %s" % verify]
    for p in plan:
        bs, sk, ct, se = _dd_write_args(0, p["addr"], len(p["new"]))
        parts.append("dd if=/proc/%s/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, bs, se, ct, verify))
    parts.append("echo VDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=args.timeout)
    if rc != 0 or "VDONE" not in out:
        raise SystemExit("final read-back failed (rc=%d out=%r)" % (rc, out[:200]))
    blob = get_file(cam, verify, 65536, log)
    bad = []
    pos = 0
    for p in plan:
        seg = blob[pos:pos + len(p["new"])]
        ok = seg == p["new"]
        log("  final %-16s #%d %3d B  %s"
            % (p["soname"], p["index"], len(p["new"]), "OK" if ok else "MISMATCH"))
        if not ok:
            bad.append(p)
        pos += len(p["new"])
    log.record(livepatch="applied", pid=pid, bases=bases, runs=len(plan),
               verified=len(plan) - len(bad), failed=len(bad))
    if bad:
        raise SystemExit("%d 段最终回读不符" % len(bad))
    log("  LIVEPATCH OK — %d 段全部就位 (%s)" % (len(plan), pid))

    # ---- 就地存活验证：不结束会话，等用户滑屏，然后读状态槽 ----
    # 目的：区分「洞穴没被执行」和「执行了但被重启抹掉」。
    # 洞穴执行时会写状态槽 0x07850F40（8 B: {last_xy, state}），
    # 若我们能在同一会话内读到非零，就证明 hook + 洞穴真的跑过。
    # ---- 一体化因果判定（优先于旧的 probe-slot）----
    # 只证明「被调用过」是不够的：class2=5161 远高于 class0/1，说明这个函数
    # 还被非触摸路径调用。要拿到因果，必须在同一会话内取「空闲基线」再取
    # 「触摸增量」，并且（可选）同一会话内回滚，验证恢复路径。
    if getattr(args, "baseline_probe", False):
        _baseline_probe(cam, shell, st, pid, bases, plan, args, log)
        return

    if getattr(args, "probe_slot", False):
        log("")
        log("  " + "=" * 62)
        log("  >>> 请现在在相机屏幕上滑动几下（保持 USB 连接）<<<")
        log("  " + "=" * 62)
        # D1' 补丁在同一次 USB 会话内才存活（换会话会 StopSenser -> im.elf 重载
        # libObj -> unmap/mmap 把补丁页冲掉），所以滑屏窗口必须够长。
        # 可用环境变量 A7C_PROBE_SLIDE_S 调整，默认 75 s。
        total_s = int(os.environ.get("A7C_PROBE_SLIDE_S", "75"))
        waited = 0
        while waited < total_s:
            step = min(15, total_s - waited)
            time.sleep(step)
            waited += step
            log("    ...已等待 %d/%d s，继续在相机屏幕上滑屏" % (waited, total_s))
        # 读状态槽与 hook 现状
        probe = st["ram"] + "/slot.bin"
        parts = [": > %s" % probe,
                 "dd if=/proc/%s/mem bs=1 skip=%d count=8 2>/dev/null >> %s"
                 % (pid, 0x07850F40, probe),
                 "dd if=/proc/%s/mem bs=1 skip=%d count=4 2>/dev/null >> %s"
                 % (pid, 0x064DCC90, probe),
                 "dd if=/proc/%s/mem bs=1 skip=%d count=12 2>/dev/null >> %s"
                 % (pid, 0x06948368, probe),
                 # D1' 计数器：base+0x1493F30（.bss 尾页 slack，距 memsz 末端 0xC）
                 # 4 个 u32：[0]raw=0 [1]raw=1 [2]raw=0x80000001 [3]other（三分类）
                 "dd if=/proc/%s/mem bs=1 skip=%d count=16 2>/dev/null >> %s"
                 % (pid, bases["libObj.so"] + 0x1493F30, probe),
                 "echo PROBEDONE"]
        rc, out = shell.run(" ; ".join(parts), timeout=args.timeout)
        log("  probe rc=%d" % rc)
        if "PROBEDONE" in out:
            blob = get_file(cam, probe, 96, log)
            log("  SLOT(8B) = %s" % blob[0:8].hex(" "))
            log("  HOOK(4B) = %s" % blob[8:12].hex(" "))
            log("  STATEPTR(12B) = %s" % blob[12:24].hex(" "))
            ctrs = [int.from_bytes(blob[24 + 4 * i:28 + 4 * i], "little") for i in range(4)]
            log("  D1P COUNTERS(16B) @0x%08X = %s"
                % (bases["libObj.so"] + 0x1493F30, blob[24:40].hex(" ")))
            names = ["raw=0        (->sl1)", "raw=1        (->sl2)",
                     "raw=0x80000001(->sl3)", "other        (哨兵)"]
            for i, (nm, cv) in enumerate(zip(names, ctrs)):
                log("    ctr[%d] %-22s = %d" % (i, nm, cv))
            if any(ctrs):
                log("  => D1' 计数器非零：callback_tp_raw【确实被调用】，分桶见上")
            else:
                log("  => D1' 计数器全零：回调未被调用（或桩未执行）")
            slot = blob[0:8]
            if any(b != 0 for b in slot):
                log("  => 状态槽非零：洞穴【确实执行过】")
            else:
                log("  => 状态槽全零：洞穴未被执行（或未到达状态写入口）")


CTR_OFF = 0x1493F30      # libObj base + 该偏移 = D1' 三分类计数器（4 × u32）
CTR_NAMES = ("raw=0 (->sl1)", "raw=1 (->sl2)",
             "raw=0x80000001 (->sl3)", "other (哨兵)")


def _read_counters(cam, shell, st, pid, ctr_va, log, label, hook=None, expect="new"):
    """读 16 B 计数器，返回 4 个整数。读不到就抛异常（不返回 None）。

    hook 不为 None 时，同一次 dd 里顺便回读 hook 那几字节：
      expect="new"  回滚前：必须仍是补丁字节，否则映射被换过（StopSenser ->
                    re-dlopen -> unmap/mmap），计数槽会被清零，t4==t3 变成假通过；
      expect="orig" 回滚后：必须已还原，否则「计数器冻结」可能是假的。
    两种情况不符都直接中止，不给误读的机会。
    """
    probe = st["ram"] + "/ctr_%s.bin" % label
    parts = [": > %s" % probe,
             "dd if=/proc/%s/mem bs=1 skip=%d count=16 2>/dev/null >> %s"
             % (pid, ctr_va, probe)]
    if hook:
        parts.append("dd if=/proc/%s/mem bs=1 skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, hook["addr"], len(hook["new"]), probe))
    parts.append("echo CTRDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=30)
    if rc != 0 or "CTRDONE" not in out:
        raise SystemExit("计数器读取失败 @%s rc=%d out=%r" % (label, rc, out[:120]))
    want = 16 + (len(hook["new"]) if hook else 0)
    blob = get_file(cam, probe, want, log)
    if len(blob) < want:
        raise SystemExit("回读只有 %d B（期望 %d）" % (len(blob), want))
    if hook:
        seg = blob[16:16 + len(hook["new"])]
        exp = hook["new"] if expect == "new" else hook["orig"]
        ok = seg == exp
        log("    hook@0x%08X = %s  期望%s  %s"
            % (hook["addr"], seg.hex(" "), "补丁" if expect == "new" else "原字节",
               "OK" if ok else "!!不符"))
        if not ok:
            raise SystemExit(
                "hook 字节不符 @%s（读到 %s，期望 %s）—— 映射被换过或补丁状态异常，"
                "本次读数不可解释，已中止" % (label, seg.hex(" "), exp.hex(" ")))
    return [int.from_bytes(blob[4 * i:4 * i + 4], "little") for i in range(4)]


def _rollback_segments(cam, shell, st, pid, plan, log, args):
    """把 orig 反序写回：hook 先还原，桩后还原。逐段回读确认。"""
    order = [dict(p) for p in plan]
    order.sort(key=lambda p: (0 if (p["soname"] == "libObj.so" and p["index"] == 0)
                              else (1 if p["soname"] == "libObj.so" else 2)))
    for p in order:
        p["new"] = p["orig"]

    bundle = st["ram"] + "/restore.bundle"
    put_file(cam, bundle, _bundle_plan(order), log)
    sh = ["#!/bin/sh", "set -e"]
    for p in order:
        bs, sk, ct, se = _dd_write_args(p["skip"], p["addr"], len(p["new"]))
        sh.append("dd if=%s of=/proc/%s/mem bs=%d skip=%d count=%d seek=%d"
                  % (bundle, pid, bs, sk, ct, se))
    sh.append("echo ROLLBACK_OK")
    path = st["ram"] + "/rollback.sh"
    put_file(cam, path, ("\n".join(sh) + "\n").encode(), log)
    rc, out = shell.run("sh %s" % path, timeout=args.timeout)
    log("  [rollback] rc=%d out=%r" % (rc, out.strip()[:120]))
    if rc != 0 or "ROLLBACK_OK" not in out:
        raise SystemExit("回滚写入失败 rc=%d out=%r" % (rc, out[:200]))

    vb = st["ram"] + "/v_rollback.bin"
    parts = [": > %s" % vb]
    for p in order:
        bs, sk, ct, se = _dd_write_args(0, p["addr"], len(p["new"]))
        parts.append("dd if=/proc/%s/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, bs, se, ct, vb))
    parts.append("echo VDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=args.timeout)
    if rc != 0 or "VDONE" not in out:
        raise SystemExit("回滚回读失败 rc=%d" % rc)
    blob = get_file(cam, vb, 65536, log)
    pos, bad = 0, []
    for p in order:
        seg = blob[pos:pos + len(p["new"])]
        ok = seg == p["new"]
        log("    restore %-14s #%d %3d B %s"
            % (p["soname"], p["index"], len(p["new"]), "OK" if ok else "MISMATCH"))
        if not ok:
            bad.append(p)
        pos += len(p["new"])
    return order, bad


def _dump_segments(cam, shell, st, pid, plan, log, label, timeout=60.0):
    """把 plan 全部段读回并与 new 比对，同时把 hex 前缀写进日志。

    为什么 t0 就要做：如果最后计数全零，必须先能证明「桩确实写进去了」，
    否则「零 = 回调没被调用」和「零 = 写失败」无法区分（前置条件 4）。
    """
    vb = st["ram"] + "/seg_%s.bin" % label
    parts = [": > %s" % vb]
    for p in plan:
        bs, sk, ct, se = _dd_write_args(0, p["addr"], len(p["new"]))
        parts.append("dd if=/proc/%s/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, bs, se, ct, vb))
    parts.append("echo VDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=timeout)
    if rc != 0 or "VDONE" not in out:
        raise SystemExit("段回读失败 @%s rc=%d" % (label, rc))
    blob = get_file(cam, vb, 65536, log)
    pos, bad = 0, 0
    for p in plan:
        seg = blob[pos:pos + len(p["new"])]
        ok = seg == p["new"]
        if not ok:
            bad += 1
        log("    %-14s #%d @0x%08X %3d B %s  %s%s"
            % (p["soname"], p["index"], p["addr"], len(p["new"]),
               seg[:12].hex(" "), "OK" if ok else "MISMATCH", "" if ok else "  <-- 中止"))
        pos += len(p["new"])
    if bad:
        raise SystemExit("%s 有 %d 段回读不符，不得解读计数" % (label, bad))
    return blob


def _aba_stats(d_a, d_b, d_c):
    """单个桶的 A-B-A 判定。纯函数，可离线单测（见 selftest_aba.py）。

    双边：B 段比两个 A 段的均值显著升高或降低都算阳性 —— 因为「class2 是空闲
    轮询哨兵、被触摸抑制」这种情况在物理上是可能的，单向判据会漏掉它。
    可逆：两个 A 段之间的差必须小，否则是整体漂移，不是触摸引起的。
    """
    n_idle = (d_a + d_c) / 2.0
    n_touch = float(d_b)
    denom = n_touch + n_idle
    z = (n_touch - n_idle) / (denom ** 0.5) if denom > 0 else 0.0
    big = abs(n_touch - n_idle) >= 3 and abs(z) >= 3.0
    small = abs(n_touch - n_idle) >= 2 * n_idle + 3
    # 可逆门（先前评审修正）：原来用 max(2, 0.5*max(A,A'))，
    # 在高计数下过松 —— A=430,B=860,A'=645 时 215 <= 322 会误判为可逆，
    # 但 z_rev = 215/√1075 ≈ 6.6，这明明是漂移。改成泊松噪声门：
    #   |A'−A| <= max(3, 3·√(A+A'))
    rev_gate = max(3.0, 3.0 * ((d_a + d_c) ** 0.5))
    rev = abs(d_c - d_a) <= rev_gate
    sig = (big or small) and rev
    arrow = ""
    if sig:
        arrow = "↑触摸升" if n_touch > n_idle else "↓触摸降"
    tag = "阳性" if sig else ("变化但不可逆" if (big or small) else "无显著变化")
    return dict(z=z, tag=tag, sig=sig, arrow=arrow,
                n_idle=n_idle, n_touch=n_touch)


def _baseline_probe(cam, shell, st, pid, bases, plan, args, log):
    """同一会话内做「空闲基线 vs 触摸增量」，可选同会话回滚并验证归零。

    为什么必须同会话：换一次 USB 会话，_ensure_root 会 StopSenser -> im.elf
    重新 dlopen libObj -> unmap/mmap，补丁页整个消失（不是 COW 脏页）。
    """
    ctr_va = bases["libObj.so"] + CTR_OFF
    # 先前评审前置条件 1：注入段与回滚段必须是同一集合，且留痕。
    # plan 就是 apply 用的那 6 段，回滚走的也是它 —— 不存「注 6 段回 2 段」的可能。
    hook = next((p for p in plan
                 if p["soname"] == "libObj.so" and p["index"] == 0), None)
    log("  注入段 %d，回滚段 %d（同一集合，逐段比对）" % (len(plan), len(plan)))
    for p in plan:
        log("    %-14s #%d %3d B @0x%08X" % (p["soname"], p["index"],
                                             len(p["new"]), p["addr"]))
    if hook is None:
        log("  !! plan 里没有 libObj#0（hook），无法做映射存活校验 —— 中止")
        raise SystemExit("missing hook segment in plan")
    idle_s = float(getattr(args, "idle_s", 10.0))
    touch_s = float(getattr(args, "touch_s", 10.0))

    log("")
    log("  " + "=" * 62)
    log("  D1' 因果判定：A(空闲) - B(触摸) - A'(空闲) 等长窗口   ctr @0x%08X" % ctr_va)
    log("  窗口：各 %gs；判据：双边 |z|>=3 且变化可逆；四桶全报" % float(getattr(args, "touch_s", 10.0)))
    log("  " + "=" * 62)

    def show(tag, c, prev=None, secs=None):
        line = "  %s = %s" % (tag, c)
        if prev is not None and secs:
            d = [c[i] - prev[i] for i in range(4)]
            rate = [d[i] / secs for i in range(4)]
            line += "   Δ=%s  (%.2f/s)" % (d, rate[2])
        log(line)

    # A-B-A 等长窗口：A 空闲 / B 触摸 / A' 空闲。
    # 单步比较会被漂移骗过；等长 + 双向判据才能扛住「class2 其实是空闲哨兵」这种情况
    # （若 class2 是轮询哨兵，触摸时它应当【下降】而不是上升 —— 单向判据会漏掉）。
    w = float(touch_s)
    if abs(idle_s - w) > 0.01:
        log("  提示：A-B-A 要求等长窗口，已统一为 %.0f s（--idle-s 仅保留兼容）" % w)

    c0 = _read_counters(cam, shell, st, pid, ctr_va, log, "t0", hook=hook)
    show("t0  apply 后(未触摸)", c0)
    _dump_segments(cam, shell, st, pid, plan, log, "t0", timeout=args.timeout)

    log("  >>> A  段：%.0f 秒【请不要碰屏幕】<<<" % w)
    time.sleep(w)
    c1 = _read_counters(cam, shell, st, pid, ctr_va, log, "t1", hook=hook)
    show("t1  A 空闲后", c1, c0, w)

    log("  >>> B  段：现在连续触摸/滑动屏幕 %.0f 秒 <<<" % w)
    time.sleep(w)
    c2 = _read_counters(cam, shell, st, pid, ctr_va, log, "t2", hook=hook)
    show("t2  B 触摸后", c2, c1, w)

    # A' 之前留 2 s 缓冲：惯性滚动/余触会污染可逆门（先前评审提醒）
    log("  >>> 停手缓冲 2 s（避免惯性滚动），随后进入 A' 段 <<<")
    time.sleep(2)
    log("  >>> A' 段：%.0f 秒【保持不碰屏幕】<<<" % w)
    time.sleep(w)
    c3 = _read_counters(cam, shell, st, pid, ctr_va, log, "t3", hook=hook)
    show("t3  A' 空闲后", c3, c2, w)

    d_a = [c1[i] - c0[i] for i in range(4)]
    d_b = [c2[i] - c1[i] for i in range(4)]
    d_c = [c3[i] - c2[i] for i in range(4)]
    log("")
    log("  桶               A(空闲)  B(触摸)  A'(空闲)   z      判定")
    verdict = []
    for i in range(4):
        r = _aba_stats(d_a[i], d_b[i], d_c[i])
        log("  %-20s %5d %7d %8d %7.2f  %s %s"
            % (CTR_NAMES[i], d_a[i], d_b[i], d_c[i], r["z"], r["tag"], r["arrow"]))
        if r["sig"]:
            verdict.append((i, r["arrow"]))

    log("")
    ui = getattr(args, "ui_react", "unknown")
    log("  B 段 UI 是否有反应（操作员自述）：%s"
        % {"yes": "有", "no": "没有", "unknown": "未记录"}.get(ui, ui))
    if verdict:
        log("  => 因果成立：%s 随触摸可逆变化（A-B-A 形状干净）"
            % "、".join("ctr[%d]%s" % (i, a) for i, a in verdict))
        log("     注意方向：下降说明该桶是「空闲哨兵」，被触摸抑制；这与「触摸通路」同样有用。")
    elif all(x == 0 for x in d_a + d_b + d_c):
        log("  => 三段全零：本会话内没有任何调用。")
        if ui == "no":
            log("     B 段 UI 也没反应 ⇒ 触摸根本没到回调层，本轮不是反证，先查触摸链路。")
        elif ui == "yes":
            log("     B 段 UI 有反应但计数全零 ⇒ 强烈的反证信号，转 C 档数据探头。")
        else:
            log("     先补记 B 段 UI 有没有反应，再解释这组零。")
    else:
        log("  => 四桶均无显著可逆变化：class2 不是干净的触摸指示器。")
        if ui == "no":
            log("     B 段 UI 无反应 ⇒ 触摸未到回调层，本轮不构成反证。")
        elif ui == "yes":
            log("     B 段 UI 有反应而四桶不动 ⇒ 对「callback_tp_raw 是触摸通路」的决定性反证。")
        log("     下一步转 0xB9DDC8 观察点；43/s 的频度会让连续 watchpoint 刷爆，")
        log("     优先做「按 LR 分桶的计数器」或只触发一次的条件断点。")

    if not getattr(args, "rollback", False):
        log("  (未回滚：RAM-only，会话结束自然失效)")
        return

    # ---- 回滚 ----
    # 顺序很重要：先读回「当前仍是补丁字节」，否则回滚后的 t4==t3 可能是假通过。
    log("")
    log("  >>> 现在【停手】。回滚期间不要触摸 —— 否则 t4 的增量分不清是回滚前还是回滚后产生的 <<<")
    time.sleep(2)
    log("  --- 回滚前确认补丁仍在（否则这轮读数无意义）---")
    pre = st["ram"] + "/pre_rollback.bin"
    parts = [": > %s" % pre]
    for p in plan:
        bs, sk, ct, se = _dd_write_args(0, p["addr"], len(p["new"]))
        parts.append("dd if=/proc/%s/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                     % (pid, bs, se, ct, pre))
    parts.append("echo VDONE")
    rc, out = shell.run(" ; ".join(parts), timeout=args.timeout)
    if rc != 0 or "VDONE" not in out:
        raise SystemExit("回滚前回读失败 rc=%d" % rc)
    blob = get_file(cam, pre, 65536, log)
    pos, mismatch = 0, 0
    for p in plan:
        seg = blob[pos:pos + len(p["new"])]
        if seg != p["new"]:
            mismatch += 1
            log("    !! %s #%d 已不是补丁字节（会话可能已重载）" % (p["soname"], p["index"]))
        pos += len(p["new"])
    if mismatch:
        raise SystemExit("回滚前 %d 段已还原（补丁不在了），本轮计数不能解释" % mismatch)
    import hashlib as _hl
    log("    pre-rollback sha256 = %s" % _hl.sha256(blob).hexdigest()[:16])

    log("  --- 回滚（hook 先还原，桩后还原）---")
    order, bad = _rollback_segments(cam, shell, st, pid, plan, log, args)
    if bad:
        raise SystemExit("回滚后有 %d 段回读不符" % len(bad))

    # 回滚后【继续触摸】3 秒再读：仍在触摸而计数不涨，才是 hook 真被撤掉的硬证据
    log("  >>> 回滚完成。请【继续触摸屏幕】3 秒不要停 <<<")
    time.sleep(3)
    c4 = _read_counters(cam, shell, st, pid, ctr_va, log, "t4", hook=hook, expect="orig")
    show("t4  回滚后+3s(仍触摸)", c4, c3, 3.0)
    frozen = (c4 == c3)
    if frozen:
        log("  => 回滚有效：仍在触摸时计数器完全冻结，hook 已撤、恢复路径可用")
    else:
        log("  => 警告：回滚后计数器仍在变（Δ=%s）—— 可能别名映射或写入未生效"
            % [c4[i] - c3[i] for i in range(4)])

    # 收尾：再空闲 3 s，排除「写入错了但计数恰好不动」的巧合
    log("  >>> 现在停止触摸，保持 %.0f 秒 <<<" % 3)
    time.sleep(3)
    c5 = _read_counters(cam, shell, st, pid, ctr_va, log, "t5", hook=hook, expect="orig")
    show("t5  再空闲 3s", c5, c4, 3.0)
    if frozen and c5 == c4:
        log("  => 收尾通过：t4==t3 且 t5==t4，回滚结论闭合")
    else:
        log("  => 收尾未闭合：t4==t3? %s ; t5==t4? %s" % (frozen, c5 == c4))


def cmd_selftest(cam, args, log):
    """一次会话里跑完整只读判据：version -> MOUNT -> workspace -> version。"""
    checks = []

    def chk(name, fn):
        try:
            fn()
            checks.append((name, "PASS", ""))
        except Exception as exc:
            checks.append((name, "FAIL", "%s: %s" % (type(exc).__name__, exc)))
            log("  [FAIL] %-24s %s" % (name, exc))

    chk("readHasp", lambda: cam.readHasp())
    v1 = {}
    chk("GET_FILE before mount", lambda: v1.update(v=_read_version(cam, log, "before")))
    chk("MOUNT", lambda: mount(cam, log))
    chk("GET_FILE after mount", lambda: _read_version(cam, log, "after"))
    chk("workspace tmmc.jit",
        lambda: get_file(cam, "/tmp/jiritsu/tmmc.jit", 1 << 20, log))

    log("=== selftest summary ===")
    for name, res, why in checks:
        log("  %-24s %-4s %s" % (name, res, why))
    log.record(selftest=[dict(name=n, result=r, detail=w) for n, r, w in checks])

    # MOUNT 前后 /version.txt 一致，才说明 MOUNT 没改状态、只挂了工作区
    if "v" in v1:
        try:
            v2 = get_file(cam, "/version.txt", 256, log)
            log("  version stable across mount: %s" % (v1["v"] == v2))
            log.record(version_stable=v1["v"] == v2)
        except Exception as exc:
            log("  version after mount unreadable: %s" % exc)


# ---------------------------------------------------------------- main


HANDLERS = {
    "probe": cmd_probe,
    "version": cmd_version,
    "mount": cmd_mount,
    "read": cmd_read,
    "jcmd": cmd_jcmd,
    "selftest": cmd_selftest,
    "unmount": cmd_unmount,
    "put": cmd_put,
    "rm": cmd_rm,
    "root": cmd_root,
    "wait": cmd_wait,
    "sh": cmd_sh,
    "cleanup": cmd_cleanup,
    "livepatch": cmd_livepatch,
    "guard": cmd_guard,
}


def build_parser():
    p = argparse.ArgumentParser(
        description="A7C Jiritsu channel client (read-only by default)",
        formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--wait", type=int, default=90,
                   help="seconds to wait for the camera (default 90)")
    p.add_argument("--tag", default=None, help="log tag")
    p.add_argument("--stop", action="store_true",
                   help="send StopSenser on exit (camera drops off USB here)")
    p.add_argument("--enable-write", action="store_true",
                   help="allow operations that change camera state")
    p.add_argument("--i-understand-code-exec", action="store_true",
                   help="allow uploading the root loader (runs code on the camera)")
    sub = p.add_subparsers(dest="cmd")

    sub.add_parser("probe", help="identity + mount state battery (read-only)")
    sp = sub.add_parser("version", help="read /version.txt twice")
    sp.add_argument("--out", default=None)
    sub.add_parser("mount", help="send Jiritsu MOUNT(00 00) and re-check workspace")
    sp = sub.add_parser("read", help="GET_FILE one absolute path")
    sp.add_argument("path")
    sp.add_argument("--out", default=None)
    sp.add_argument("--max", type=int, default=1 << 20)
    sp = sub.add_parser("jcmd", help="raw Jiritsu command (gated)")
    sp.add_argument("code", type=lambda s: int(s, 0))
    sp.add_argument("--hex", default="")
    sp.add_argument("--path", default=None,
                    help="target path for cmd 15/16/18 (required by the write guard)")
    sp.add_argument("--allow-outside-tmp", action="store_true", default=argparse.SUPPRESS)
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sub.add_parser("selftest", help="full read-only acceptance run")

    sp = sub.add_parser("unmount", help="MOUNT(00 01): umount + rmdir /tmp/jiritsu")
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp = sub.add_parser("put", help="upload one file (select->write->readback verify)")
    sp.add_argument("local")
    sp.add_argument("remote")
    sp.add_argument("--overwrite", action="store_true")
    sp.add_argument("--allow-outside-tmp", action="store_true", default=argparse.SUPPRESS,
                    help="allow writing outside /tmp and /tmp_network (logged)")
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp = sub.add_parser("rm", help="delete one file on the camera")
    sp.add_argument("remote")
    sp.add_argument("--allow-outside-tmp", action="store_true", default=argparse.SUPPRESS,
                    help="allow deleting outside /tmp and /tmp_network (logged)")
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp = sub.add_parser("root", help="upload the 440 B loader and get a root shell")
    sp.add_argument("--timeout", type=float, default=25.0)
    sp.add_argument("--script", default=None,
                    help="local file of shell commands to run in the SAME session "
                         "('-'\u003dstdin'); without it the daemon dies with the session")
    sp.add_argument("--outdir", default=None, help="write each command's output here")
    sp.add_argument("--pull", action="append", default=[],
                    metavar="REMOTE=LOCAL", help="also download a camera file")
    sp.add_argument("--max-pull", type=int, default=1 << 20)
    sp.add_argument("--keep-going", action="store_true",
                    help="continue after a non-zero rc")
    sp.add_argument("--force", action="store_true",
                    help="overwrite leftover run.sh/libJit.so in /tmp/jiritsu")
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp.add_argument("--i-understand-code-exec", action="store_true",
                    default=argparse.SUPPRESS)
    sp = sub.add_parser("wait", help="wait for the root-ready marker (resume)")
    sp.add_argument("--timeout", type=float, default=25.0)
    sp = sub.add_parser("sh", help="run one command through the root daemon")
    sp.add_argument("command")
    sp.add_argument("--timeout", type=float, default=60.0)
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp = sub.add_parser("cleanup", help="remove loader files, RAM dir, and unmount")
    sp.add_argument("--timeout", type=float, default=30.0)
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp = sub.add_parser("guard",
                        help="run vendor a7c-look-guard.elf on-camera "
                             "(op=0 check / op=1 install / op=2 remove)")
    sp.add_argument("--req", required=True,
                    help="req-check.req / req-install.req / req-remove.req")
    sp.add_argument("--elf", default=os.path.join(
        os.path.dirname(HERE), "10-patch", "vendor", "nolan", "a7c-look-guard.elf"))
    sp.add_argument("--so", default=None,
                    help="a7c-look-ui2.so to stage at /tmp_bt (needed for install)")
    sp.add_argument("--expect-op", type=int, default=None, choices=(0, 1, 2))
    sp.add_argument("--expect-hook", default=None,
                    help="strict: guard must print hook=XXXX (e.g. 069d5040)")
    sp.add_argument("--timeout", type=float, default=90.0)
    sp.add_argument("--force", action="store_true", default=argparse.SUPPRESS,
                    help="overwrite leftover run.sh/libJit.so in /tmp/jiritsu")
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp.add_argument("--i-understand-code-exec", action="store_true",
                    default=argparse.SUPPRESS)

    sp = sub.add_parser("livepatch", help="patch libObj.so/viewUnified2.so inside im.elf")
    sp.add_argument("--dry-run", action="store_true")
    sp.add_argument("--apply", action="store_true")
    sp.add_argument("--bring-up-root", action="store_true", default=argparse.SUPPRESS,
                    help="do the root bring-up inside THIS USB session "
                         "(required: the daemon never survives a process exit)")
    sp.add_argument("--force", action="store_true", default=argparse.SUPPRESS,
                    help="overwrite leftover run.sh/libJit.so in /tmp/jiritsu")
    sp.add_argument("--timeout", type=float, default=60.0)
    sp.add_argument("--enable-write", action="store_true", default=argparse.SUPPRESS)
    sp.add_argument("--i-understand-code-exec", action="store_true",
                    default=argparse.SUPPRESS)
    sp.add_argument("--probe-slot", action="store_true", dest="probe_slot",
                    default=False,
                    help="apply 后不结束会话：等待滑屏并读状态槽，验证洞穴是否执行")
    sp.add_argument("--baseline-probe", action="store_true", dest="baseline_probe",
                    default=False,
                    help="apply 后同会话做 t0/t1(空闲)/t2(触摸) 三次计数采样，"
                         "判定 class2 是否有触摸因果（取代 --probe-slot）")
    sp.add_argument("--idle-s", type=float, default=10.0, dest="idle_s",
                    help="空闲基线窗口秒数（默认 10）")
    sp.add_argument("--touch-s", type=float, default=10.0, dest="touch_s",
                    help="A-B-A 每段窗口秒数（默认 10；三段等长）")
    sp.add_argument("--rollback", action="store_true", dest="rollback",
                    default=False,
                    help="采样结束后在同一会话内回滚（hook 先、桩后）并验证计数器停止增长")
    sp.add_argument("--ui-react", dest="ui_react", default="unknown",
                    choices=("yes", "no", "unknown"),
                    help="B 段触摸时 UI 有没有反应；必须由【同一触摸屏事件】引起才算 yes，"
                         "按键/遥控不算。它决定「计数不动」能不能当反证")
    return p


def main(argv=None):
    args = build_parser().parse_args(argv)
    if not args.cmd:
        build_parser().print_help()
        return 2
    tag = args.tag or args.cmd
    log = Log(tag)
    log("== a7c_jiritsu %s  %s ==" % (tag, datetime.now().isoformat(timespec="seconds")))

    # 一次 USB 只能一个会话（90-log/USB-BUSY.lock，见 usb_lock.py）。
    # 拿不到锁就直接退 —— 不许「就试一下」：抢窗口会把对方的 tmpfs 和守护进程一起清掉。
    from usb_lock import UsbLock
    # owner 不能写死：不同操作者/主机可能分别持有同一个 USB 会话锁，
    # 锁文件里必须如实记录是谁在用相机，否则撞车后无法归因。
    lock = UsbLock(os.environ.get("A7C_USB_OWNER", "ovl24-operator"), tag,
                   deadline_s=int(getattr(args, "timeout", 60)) + 15, log=log)
    if not lock.acquire():
        log("ABORT: USB busy, not starting a session")
        base = log.save()
        log("log: %s.log / .json" % base)
        return 3

    handler = HANDLERS[args.cmd]

    rc = 0
    try:
        with service_session(log, args.wait, args.stop) as (senser, _authdev):
            cam = SonySenserCamera(senser)
            handler(cam, args, log)
    except SystemExit as exc:
        log("ABORT: %s" % exc)
        code = exc.code
        rc = code if isinstance(code, int) else 2
    except Exception as exc:
        log("ERROR: %s: %s" % (type(exc).__name__, exc))
        rc = 1
    finally:
        lock.release()
        base = log.save()
        log("log: %s.log / .json" % base)
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
