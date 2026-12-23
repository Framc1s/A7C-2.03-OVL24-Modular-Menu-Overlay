# 架构、依赖追踪与可移植性

## 1. 总览

```text
公司 Windows 电脑
  deploy.ps1
    ├─ preflight.py --offline     本地 pin/Python 检查（不碰 USB）
    ├─ preflight.py --live-pnp    只读 PnP + backend + 并发门（不打开相机）
    └─ firstlight_ovl24_fix2.py   唯一一次部署流程（直接调用既有 mlv2 / host runtime）
         ├─ assets/runtime/firstlight_run3.py  (纯常量/解析/传输参数辅助)
         ├─ assets/host/a7c_jiritsu.py         (既有 host runtime 的路径适配副本)
         ├─ assets/host/usb_lock.py            (既有会话锁的路径适配副本)
         └─ assets/{bundle,mod,pack,runtime}/… (逐字节 pins)
              └─ 相机: cold 0D29 → 0336 → version/mount/root → /tmp_bt → F5 → pack → 1×install
```

离线脚本（`preflight.py --offline`、`static_audit.py`、`tests/`、`run_offline_tests.py`）不导入真实 pyusb、不调用 `usb.core.find`、不调用 PnP probe。`tests/test_runner_offline.py` 用临时 stub 替换 `a7c_jiritsu`/`usb_lock` 后导入 runner 做纯逻辑测试。

## 2. runner 输入依赖逐个追踪

`scripts/firstlight_ovl24_fix2.py` 所有内部路径都从 `__file__` 解析到 `DEPLOY_ROOT`（仓库根），不读父工作区、不读 `a7c-adaptkit` 或原 Linux root。`OVL24_RUNS_ROOT`/`OVL24_RUNS_DIR` 可覆盖运行证据根/本次目录；外部工具/数据只经环境变量：

| runner 输入 | 实际仓库位置 | 被谁读取/验证 |
|---|---|---|
| bundle | `assets/bundle/ovl24-bundle.bin` | `local_assets`，整体 130396 / SHA / FNV + 四段 |
| fix2 mod 文件 | `assets/mod/MenuOverlay.mod` | `local_assets`，独立 104760 / `2210e24a…` / FNV |
| pack | `assets/pack/a7c2_ui.pack` | `pack_precheck`/`pack_place_and_verify`/`local_assets` |
| guard | `assets/runtime/mlv2_guard_compact.elf` | `assets/runtime/firstlight_run3.py` 的 `GUARD_LOCAL`；`local_assets` |
| req | `assets/runtime/mlv2.req` | import 时 `REQ18` 读取并检验 1168 / `e28a1086…`，用于 F4b/期望值 |
| watchdog | `assets/runtime/a7c_sd_watchdog.sh` | `local_assets` 验 SHA；安装前上传到 `/tmp/jiritsu/` |
| staging 23 步 | `scripts/mount-script-3a-steps1-23.sh` | 上传后 `jt._run_script` 逐条执行；本包 SHA `43497c3f…` |
| `firstlight_run3` 辅助 | `assets/runtime/firstlight_run3.py` | `sys.path` 指向 `assets/runtime`，import `firstlight_run3 as r3` |
| host runtime | `assets/host/a7c_jiritsu.py` | `OVL24_HOST_RUNTIME` 默认 `assets/host`；import `a7c_jiritsu as jt` |
| USB 会话锁 | `assets/host/usb_lock.py` | 同目录 import；锁文件路径由 runner 设 `A7C_USB_LOCK_DIR=runs/locks` |
| root loader payload | `assets/host/payload/launch.so` | `a7c_jiritsu._ensure_root()` 读取其 440 B、校验 `LAUNCH_SHA256=c22deba2…` 后上传 `/tmp/jiritsu/libJit.so` |
| 运行日志/取证 | `runs/session-<时间>/`（或 `OVL24_RUNS_DIR`） | runner 写 `events.jsonl`、`phase.json`、summary/camera-files 等；不写回 `assets/` |

runner 在 import 时还读取自己 `assets/runtime/mlv2.req` 的前 64 B/重定位，并生成 `r3.EXPECT` 的期望值；此处只依赖仓库内 req。`firstlight_run3.py` 从自身文件位置取 guard，不依赖原工作区。

依赖追踪特别确认：host runtime 的 `LAUNCH_SO` 是 `HERE/payload/launch.so`，`_ensure_root()` 会打开它并在 440 B/SHA 不符时停止；本包随附该 payload 并在 `assets/manifest.json` pin 为 `host_payload`。host runtime 的 `RAM_PATCH_DIR` 只属于未被本次 runner 调用的独立 `rampatch` CLI，不是 runner 输入。

`preflight.py`/`static_audit.py` 不依赖上面的 host USB runtime；它们只读 manifest 和本地文件。`pnp_probe.ps1` 的 PnP 查询只由 `--live-pnp`/`--postrun-pnp` 显式调用。

## 3. 固定二进制布局

| 段 | bundle 偏移 | 长度 | 固定身份 |
|---|---:|---:|---|
| core | 0 | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` / FNV `01dfa030` |
| req | 11032 | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` / FNV `12e386f8` |
| guard | 12200 | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` / FNV `87d13be7` |
| mod | 25636 | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` / FNV `90e1e169` |

整体 bundle：130396 B，SHA `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9`，FNV `d0d5f5f3`。
pack：84032 B，SHA `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc`，FNV `393ded2c`（与首次旧部署/fix1 字节相同）。

core/req/guard 不是 fix2 修改：它们逐字节复用既有 fix1 bundle 的前 25636 B，来源为已审查的 MLV2 链；fix2 mod 是唯一产品变化。`scripts/build_bundle.py` 在内存中按 manifest 拼装，只有整体 pin 正确才允许写指定输出。`assets/manifest.json` 是唯一机器可读写 pin 表；根 `SHA256SUMS` 覆盖交付文件。

## 4. 路径适配与门禁

### 4.1 从 fix1 到 fix2 runner

`scripts/firstlight_ovl24_fix2.py` 由既有 fix1 runner 安全复制后，只做以下必要修改：

1. 产品 pin：bundle `130396/b0154d00…`、mod `104760/2210e24a…`、script23 `43497c3f…`；保留 core/req/guard/pack 的精确 pin 与旧首次部署读锚。
2. 路径：`DEPLOY_ROOT=仓库根`；资产在 `assets/`；runtime 在 `assets/runtime/`；host 在 `assets/host/`；证据在 `runs/`；移除原工作区 `a7c-adaptkit`/固定 Windows 用户路径依赖。
3. cold 强门：在线 `0336` 在认证/任何相机写入前直接 `SystemExit`；不再走 fix1 的热 0336 认证路径（不发送 StopSenser）。
4. **收紧 F5**：`judge_state` 新增 `is_stock_zero`，要求 `hooks=stock`、`v1_build=-1`、`shim=zero`、`MLV2_RESULT=0`、`changed=0` 全部同时成立；不再只看 stock/shim。
5. **收紧 pack 回读**：`other_entries_unchanged` 必须是正向 `True`，未知/`None` 不放行。
6. **收紧 no-return**：任何 host no-return 都 exit 3，不因 flash 日志看似完成而返回 0；固定 `OWNER_NO_RETURN_NOTE`，要求机主拔电池 10 秒冷启。仍只尝试 1 次 install、无重试。
7. 锁/state 放到 `runs/locks`、`runs/state`，避免证据轮转误移并发锁/遗留 ready 状态；`prepare_evidence_dir` 的旧文件名列表更新为 fix2。

没有放宽原有门禁；candidate 的 `NOT GO` 口径未变。相对 fix1 的变更审计摘要见 [evidence/runner-change-summary.md](../evidence/runner-change-summary.md)（fix1 源码不在本包中，避免误装或覆盖旧版）。

### 4.2 host runtime 适配

`assets/host/a7c_jiritsu.py` 保留既有显式 backend 查找：

```python
_be = l1.get_backend(find_library=libusb_package.find_library)
if _be is not None:
    usb.core._get_backend = lambda: _be
```

只把外部 PMCA 根改为环境变量 `OVL24_PMCA_ROOT`（缺失 fail-closed），把主机 ready state 文件改为 `OVL24_HOST_STATE_FILE`（默认仍在自身 state 目录），并清理了与本机标识有关的注释/默认锁 owner。`assets/host/usb_lock.py` 保留原有锁协议，只让锁/MAILBOX 目录由 `A7C_USB_LOCK_DIR` 配置。外部 PMCA、pyusb、libusb DLL 不在包内，见 [DEPENDENCIES.md](DEPENDENCIES.md)。

## 5. 运行状态机（安全不变量）

1. `deploy.ps1` 先执行离线 pin/preflight 与 live PnP/backend 门；失败不启动 runner。
2. runner 本地 pin 全部通过，才取得 USB 锁（共享路径），再进入 `direct_service_session`。
3. cold 只允许唯一 0D29；在线 0336 在任何认证前停止；不会调用 `jt.service_session` 或 `StopSenser`。
4. 两次版本读取锁定 `39119_08.2026013101`；mount/root 后只读 P0 pack 检查。
5. F1 旧 `c2.bin` 只在精确 pin 逻辑下更新/重传；F2 重建 RAM `/tmp_bt`；23 步全部 rc=0 且 `BASES_OK=1`。
6. 四段大小+SHA-256+FNV 回读 MATCH，guard swap/req header 后 F5 精确 stock/zero。
7. pack 状态机：fresh-absent 仅精确路径创建；旧精确/新 pin 相同则只读复用不写；若未来旧 pin 不同且新鲜重查仍精确匹配，才允许精确路径替换；未知/非普通文件/目录错/挂载错全部拒绝。回读要求普通文件、新 size+SHA、其他条目正向不变。
8. watchdog 双快照/心跳推进通过、I0 三日志清零后才 `INSTALL_USED=1`，只调用一次 `run_step_install`；60 秒 absolute deadline 设在 GO 之前，并覆盖读。
9. host no-return/失败/异常 → 停止；不补 install、不重试、不发送 StopSenser；`finish6(...preserve_scene=True)` 在 no-return 看住现场。
10. 正常成功返回后仍不自动按键、不自动 ON、不自动清理已经部署态；只交给机主 [ACCEPTANCE.md](ACCEPTANCE.md)。

## 6. 离线复现与可移植性验证

在仓库根（把 `<py>` 换成本机可用 Python）：

```powershell
& <py> .\scripts\verify_sha256sums.py
& <py> .\scripts\preflight.py --offline
& <py> .\scripts\static_audit.py
& <py> .\scripts\run_offline_tests.py
& <py> .\scripts\build_bundle.py --check
```

`static_audit.py` 写入 `evidence/static-audit.json`；`run_offline_tests.py` 写入 `evidence/offline-tests.json/.log`。测试包含 `tests/test_relocation.py`：把仓库复制到系统临时目录中一个带空格的独立文件夹，清空 `OVL24_*`/父工作区环境，重新运行 preflight、static audit 和 runner 主机测试。该测试证明脚本位置相对解析、真实输入在包内；它不访问真实 USB。

## 7. 本包没有放什么

不包含：真实相机/U盘备份、未审查的固件、Backup.bin、Sony-PMCA-RE 源码、Python wheel、libusb-win32/Zadig/INF、用户 session/job 数据、token、真实 USB 实例后缀。QEMU 巨型日志/大图只保留机器可读摘要和文本证据，原始完整证据仍在机主历史目录（不在本部署仓库内）。
