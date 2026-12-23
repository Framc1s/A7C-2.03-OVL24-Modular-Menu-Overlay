# OVL24-fix2 公司 Windows 电脑部署手册

本手册给公司另一台 Windows 电脑上的执行 Agent 使用。**只按手册执行已批准的一次部署**；本仓库制作过程本身没有访问相机/USB、没有 install、没有实机验收。任何阶段失败都停止，不把预检、host 返回或旧版成功写成 fix2 的实机通过。

## 0. 一分钟边界与角色

- **机主亲自做**：确认电池、整盘备份、现场授权、Zadig/驱动、安全窗、异常拔电池、最终人工按键验收。Agent 不自动改驱动、不自动拔插 USB/拔电池、不自动按键、不替机主确认。
- **Agent 可做**：只读核对环境/PnP、准备 Python venv（外部环境准备，经公司授权）、运行本仓库的离线 preflight/测试、在机主完成前置后启动一次 `deploy.ps1`、记录日志并在任何非零/未知状态停止。
- **物理 OFF 不是常规部署前提**。相机应开机并处于 USB 海量存储；物理 OFF 无法枚举，不能通过任何门。
- **不需要蓝牙/电脑遥控**。不要为了部署开启或修改它们。
- **不修改驱动**：Agent 不运行 Zadig、`pnputil`、安装器、驱动删除/强删命令；这些是机主手动步骤。
- **单次 install**：由 runner 内在 `INSTALL_USED` cap=1 强制。若出现 host no-return，不补 install、不重跑、不清理，机主拔电池 10 秒冷启。

最终状态只有机主完成 [ACCEPTANCE.md](ACCEPTANCE.md) 后才能升级；在此之前始终写着 **NOT GO**。

## 1. 准备外部环境

### 1.1 Python 与依赖

使用官方 CPython 64 位 3.11、3.12 或 3.13；建议建独立 venv。外部准备的示例（**当前仓库制作时不执行**）：

```powershell
Set-Location '<解压目录>\ovl24-fix2-deploy-repo-20261221'
py -3.13 -m venv .venv
.\.venv\Scripts\python.exe -m pip install --upgrade pip
.\.venv\Scripts\python.exe -m pip install -r .\requirements.lock
$env:OVL24_PYTHON = (Resolve-Path .\.venv\Scripts\python.exe).Path
```

本仓库不附 wheel，也不应依赖制作机的 Python 环境。锁定包与用途见 [DEPENDENCIES.md](DEPENDENCIES.md)。如果 pip 不能用，先解决公司网络/内部镜像/离线 wheel 的外部环境，不要修改仓库以跳过依赖检查。

### 1.2 Sony-PMCA-RE

把机主复核过的 `Sony-PMCA-RE` checkout 放到仓库外的独立目录，设置：

```powershell
$env:OVL24_PMCA_ROOT = '<复核过的 Sony-PMCA-RE 绝对路径>'
```

本次复核 checkout 的 git tip 是 `a82f5baaa8e9c3d9f28f94699e860fb2e48cc8e0`；Windows 工作树的 CRLF 换行会显示大量 `M`，不要凭“git clean”判断，必须确认 `pmca/usb/sony.py`、`pmca/commands/usb.py` 等接口与既有验证版本一致。无法确认就停止。`preflight --live-pnp` 会检查 PMCA 目录和只读 backend；它不打开相机。

### 1.3 相机连接、USB 海量存储

1. 机主确认是 Sony A7C / ILCE-7C，系统 2.03；**不要升级/降级固件**。
2. 电池建议 ≥80%，在安全时间窗内，机主在场。准备相机异常时拔电池 10 秒。
3. 数据线直连电脑，相机开机，连接方式为 **USB 海量存储**。不要打开“电脑遥控”，不需要蓝牙，不要修改语言、网络、字体或 `Backup.bin`/`Backup.bak`。
4. 关闭相机厂商同步/USB 传输、其他相机工具、本仓库以外的 runner，避免抢占设备。
5. 常规起点是 **cold 0D29**：相机开机、Windows 只看到健康 `USB\VID_054C&PID_0D29\<实例占位>`，`Service=libusb0`、`Class=libusb-win32 devices`、`Status=OK`、`Problem=0`、FriendlyName 含 `ILCE-7C`；在线 `0336` 必须为 0。

> `cold` 指“USB/链尚未切到 0336 的服务态”，不是相机关机。“物理 OFF”不会枚举，不等于 cold 0D29。0D2B、0994、0D28 或热 0336 都不是目标入口。

### 1.4 机主手动准备 libusb-win32：0D29 与 0336

两处都必须由**机主手动**准备为目标 `libusb-win32` / 服务 `libusb0`；不是 libusbK、WinUSB 或 USB Serial。正常且已经正确的驱动不要无谓重装。

**0D29（冷入口）**：

1. 机主从可信来源准备 Zadig 或既有签名的 libusb-win32 包。
2. 用管理员权限手动打开 Zadig → `Options → List All Devices`，只选 USB ID 为 `054C:0D29` 的 `ILCE-7C`，目标驱动 `libusb-win32`，手动安装/替换。不要选其他设备，不要选错目标驱动。
3. 设备管理器或只读 PnP 检查：`Class=libusb-win32 devices`、`Service=libusb0`、`Status=OK`、`Problem=0`。
4. 如果已经是 `libusb0` 且正常，不要重装/删除。

**0336（服务态，首次切换后才出现）**：

- 已绑定过的电脑：DriverStore 里通常已有 0336 的 libusb-win32 包；完成 cold 0D29 检查后可直接进入一次性部署，runner 切换后会验证 `0336` 是否可用。
- **全新电脑**：cold 状态看不到 0336，不能在 cold 状态用 Zadig 选它。两种合规路径：
  - 机主若已有此前复核过的签名 `Sony_USB_Device.inf`（`VID_054C&PID_0336`），可按设备管理器的“从磁盘安装/更新驱动”手动预装到 DriverStore；不要用 `ILCE-7C.inf`（它匹配的是 0D28，不是 0336），不要 `/force`，不要删 0D29。预装后仍需用实际在线 0336 的只读 PnP 结果验证，不能凭“包存在”称通过。
  - 未预装时，第一次经机主批准的部署尝试会在 `0D29 → 0336` 后因 0336 无驱动/认证失败而**安全停止，install 未发送**。本轮到此结束：记录原文，不重试。请机主在 0336 在线时手动用 Zadig 只选 `054C:0336`，目标 `libusb-win32`，手动绑定；或由机主用专用 `Sony_USB_Device.inf` 手动更新驱动。随后机主拔电池等待 10 秒冷启，重新连接 USB 海量存储，再重新做 cold 0D29 检查和新的单次授权。

**0336 只读检查**：

runner 停止后（通常在 `0336`）可在同一状态运行只读 PnP 判定：

```powershell
& $env:OVL24_PYTHON .\scripts\preflight.py --postrun-pnp
```

通过条件：在线 0336 恰好一个，`Status=OK`、`Problem=0`、`Class=libusb-win32 devices`、`Service=libusb0`，在线 0D29 为 0。若提示 Problem 28、Class/Service 空、0D29 仍在或没有 0336，按 [TROUBLESHOOTING.md](TROUBLESHOOTING.md) 停止，不热认证、不自动 `StopSenser`、不连跑。

需看本机具体 Problem/Class/Service 时，仅由本机终端运行只读查询（不要把真实实例后缀写入交付证据）：

```powershell
Get-PnpDevice -PresentOnly |
  Where-Object { $_.InstanceId -like 'USB*VID_054C*' } |
  Select-Object Status,Class,FriendlyName,Problem,Service,InstanceId
```

### 1.5 备份与授权（写入必要前置）

在让 runner 接近 install 前，机主必须确认：

1. 已有一份**可验证**的整盘 `nflasha` 备份（18/18 分区与整体清单的哈希在本次仍复核一致）；备份不应随本包分发，也不要放在仓库里。
2. 机主明确授权本次只做**一次** fix2 候选部署（公司 Agent 不在无授权时运行 `deploy.ps1`）。
3. 机主确认电池 ≥80%、安全时间窗、异常可现场拔电池 10 秒。
4. 机主确认待部署的是 **fix2 / `2210e24a…c189b6`**，不是 fix1，也不是首次旧版。

`deploy.ps1` 的 `-BackupVerified` 只接受机主的这项确认；它不扫描/证明备份本身。

## 2. 解压与完整性检查

1. 从同名 ZIP 旁 `.sha256` 得到预期哈希（本文件不嵌入 ZIP 自身哈希，避免循环）。
2. 用 Windows 自带 `Expand-Archive` 或 7-Zip 解压到新的可写目录，例如 `C:\OVL24Fix2\`。不要合并/覆盖旧 fix1 或公开发布包。
3. 检查 ZIP 哈希并进入仓库：

```powershell
Get-FileHash .\ovl24-fix2-deploy-repo-20261221.zip -Algorithm SHA256
Get-Content .\ovl24-fix2-deploy-repo-20261221.zip.sha256
Expand-Archive .\ovl24-fix2-deploy-repo-20261221.zip -DestinationPath C:\OVL24Fix2
Set-Location C:\OVL24Fix2\ovl24-fix2-deploy-repo-20261221
```

4. 机器可读 hash 清单/清单验证（无需 `sha256sum` 命令）：

```powershell
& $env:OVL24_PYTHON .\scripts\verify_sha256sums.py
& $env:OVL24_PYTHON .\scripts\preflight.py --offline
```

预期：`SHA256SUMS checked=… errors=0`；`OVL24 fix2 PREFLIGHT mode=offline status=PASS`，并明确 `USB/camera/driver were NOT inspected`。如果失败，停止，不要通过手改 manifest/SHA 来过门。

## 3. 启动前只读 preflight

```powershell
& $env:OVL24_PYTHON .\scripts\preflight.py --offline
& $env:OVL24_PYTHON .\scripts\preflight.py --live-pnp
```

`--offline` 必须 PASS。`--live-pnp` 是显式的只读门：检查本地 pin/Python 版本、外部 Python 包、PMCA 路径、libusb backend（只加载 backend，不枚举设备）、并发锁/残留 host state，然后通过 `scripts/pnp_probe.ps1` 只读查询 Windows PnP。它**不会**打开设备、认证、切 0336 或写入相机。

预期（摘要）：

```text
OVL24 fix2 PREFLIGHT mode=offline status=PASS
PASS: repository pins only; USB/camera/driver were NOT inspected
OVL24 fix2 PREFLIGHT mode=live-pnp status=PASS
PASS: local pins/deps/backend and cold 0D29 PnP gate passed; no device was opened or written
```

live 门必须同时满足：唯一在线 0D29；无在线 0336；0D29 Status=OK、Problem=0、Class=`libusb-win32 devices`、Service=`libusb0`、FriendlyName 含 `ILCE-7C`；无其他在线 Sony USB PID；`runs\locks\USB-BUSY.lock` 不存在；`runs\state\root.json` 不存在；无竞争 runner。失败返回非零，并打印 `FAIL: live preflight gate stopped: …`。

如失败，按 [TROUBLESHOOTING.md](TROUBLESHOOTING.md) 修外部环境/驱动；不要绕过 live 门，也不要直接运行 Python runner。

## 4. 唯一一次部署命令

前置全部通过，且机主在当前时刻明确授权后：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 `
  -Python $env:OVL24_PYTHON -OwnerAuthorized -BackupVerified
```

`deploy.ps1` 的行为：

1. 重新运行 offline 和 live-PnP 门；任一失败就不启动 runner。
2. 创建新证据目录 `runs\session-<本地时间>\`（含 `preflight\`、console、host JSON）。设置 `OVL24_RUNS_ROOT` 与 `OVL24_RUNS_DIR`；共享锁/state 位于 `runs\locks`、`runs\state`，不在每次会话目录内。
3. 只启动一次 `scripts\firstlight_ovl24_fix2.py`，stdin 不接自动按键；480 秒外层硬超时会终止 host Python 进程，但**不**清理相机、不重试、不补 install。
4. 写入 `host-launch.json`、`host-guard-result.json` 并以 runner 退出码结束。`exit 0` 只表示 host 一侧正常返回；`exit 3` 是安全停止；其他非零同样停止。**任何退出码都不是实机 GO。**

不要在未获授权时运行；不要同时开第二个终端重跑；不要自行缩短/绕过等待窗。

## 5. 预期日志与逐步判据

以下在 `runs\session-<时间>\ovl24-console.out`、`events.jsonl`、`phase.json` 中核对。若任何一步不符合，立即停，不手工补步骤。

### 5.1 本地 pin 与资源

预期可见：

```text
guard local: 13436 B sha256=b471c996… fnv=87d13be7 pinned=True
bundle local (ovl24-bundle.bin): 130396 B sha256=b0154d00… fnv=d0d5f5f3 pinned=True
bundle segment core  off=0     len=11032 sha256=f38d18eb… fnv=01dfa030 pinned=True
bundle segment req   off=11032 len=1168  sha256=e28a1086… fnv=12e386f8 pinned=True
bundle segment guard off=12200 len=13436 sha256=b471c996… fnv=87d13be7 pinned=True
bundle segment mod   off=25636 len=104760 sha256=2210e24a… fnv=90e1e169 pinned=True
standalone OVL24 mod local (MenuOverlay.mod): 104760 B sha256=2210e24a… pinned=True
OVL24 resource pack local (a7c2_ui.pack): 84032 B sha256=55b4ccba… pinned=True
```

任何 `pinned=False`、`LOCAL … NOT PINNED — refuse to start` 或 req helper 不匹配即停；禁止替换成 fix1 mod。版本锁常量为 `39119_08.2026013101`，不得在相机上降/升版本。

### 5.2 cold 入口、版本与 RAM staging

预期顺序（日志会有机器信息，以关键字和状态为准）：

1. `path_decision`：`path_kind=cold-direct-0D29`；`device_seen`/`device` 显示 VID `0x054C`、PID `0x0D29`。若日志说 `found hot 0x0336` 或 `unexpected PID`，立即停止；检查 `phase.json`/`events.jsonl`，不要热认证。
2. `switch 0x0D29 -> 0x0336 (direct StartSenser; no StopSenser)`，随后 `direct path OK: 0x0D29 -> 0x0336, auth OK`。若认证失败或 0336 未出现，按驱动故障停止；`install_used` 仍为 0。
3. `version_lock` 事件 `ok=true`，两次读到 `39119_08.2026013101`；`mount_ok`、`bringup_root ok=true`。
4. P0 pack **只读**预检：`/tmp/images` 是目录，`/tmp` 是 `/dev/nflasha10 vfat rw`。目标 `/tmp/images/a7c2_ui.pack` 只允许以下状态：
   - 不存在 → `update_mode=fresh-absent`，后面才可能新建；
   - 已是精确 fix2/首次旧版相同的 84032 B + `55b4ccba…938fc`（两版字节相同）→ `update_mode=update-verify-reuse-unchanged`、`write_permitted=false`，后续只读回读复用；
   - 大小/哈希/类型不符、目录不是目录、挂载不是 vfat rw → `conflict-or-bad-target-no-write` / `pack-precheck-stop`，exit 3；**不写 pack、不 install**。
5. `/tmp_bt` 重建 tmpfs，23 步脚本全部 `rc=0`，第 23 步 `BASES_OK=1`。四段相机侧回读：core `11032 / 01dfa030`、req `1168 / 12e386f8`、guard `13436 / 87d13be7`、mod `104760 / 90e1e169`，且每段 size+SHA-256+FNV 都 MATCH；`staged-readback-verify.txt` 的 `ok=true`。任一非零/不匹配立即停，不换 guard、不写 pack、不 install。
6. guard swap 后 req header 回读 `e28a10863bd9a508…` 且大小 1168；随后 **F5** 必须同时看到：

```text
STATE hooks=stock v1_build=-1 shim=zero
MLV2_RESULT=0 changed=0
```

   runner 还会要求命令 `rc=0`。只有 `is_stock_zero=true` 才继续；若看到 v2/shim 等旧运行态，写 `F5-stock-gate-stop.txt` 并以 exit 3 停止，**不清理、不 umount、不 install、不重试**。本轮结束；需要新的明确授权与机主处理（常见为拔电池 10 秒冷启）后另行一轮。

### 5.3 watchdog、pack 回读、唯一一次 install

- watchdog 启动后必须读到两次不同的持久心跳/`LAST-KNOWN.txt`（日志 `[WD] gate OK: persistent heartbeat advanced; install permitted`）；I0 清零三条日志并回读 0 字节。任一失败停，且不 install。
- 只有在 F5 之后才允许 pack：absent 路径为 exact path 上传；复用路径不写。回读必须 `PACK_REGULAR=1`、`84032 B`、`55b4ccba…938fc`、`other_entries_unchanged=true`（runner 现在要求正向 `True`，不是未知）。`/tmp/images` 中其他条目/字体不变；`readback-ok` 失败时停止。
- `INSTALL_USED` 从 0 置 1 后只调用一次 install。成功回执应有 `INSTALL_RC=0`、`BASES_OK=1`、`MLV2_RESULT=0 changed=1`；随后同一冷会话有独立 check、A 系列只读验收证据。若 `INSTALL_RC`/结果不是成功、或 post-check 不到 v2/shim，按 runner 的失败分支停止，绝不补第二次。
- 正常返回 exit 0 的路径**仍保持部署态**：不清理 `/tmp_bt`、不 umount、不删持久日志、不删 pack；相机预期留在 `0336`，不自动 `StopSenser`，不自动按任何键。

正常返回后的只读检查：

```powershell
& $env:OVL24_PYTHON .\scripts\preflight.py --postrun-pnp
```

预期 `PASS`，其后保持 OFF 起步交给机主按 [ACCEPTANCE.md](ACCEPTANCE.md) 人工验收。**不要自行按 ON/导航/ENTER/PLAY/S1/MENU/触控。**

## 6. host no-return：强制人工冷启，不补 install

如果日志/summary 出现以下任一：

```text
install.host_result = "no-return"
install.verdict = "host-no-return-owner-battery-cold-restart"
INSTALL_USED = 1
```

表示 60 秒预算内 host 没收到 install 返回（`OSError/TimeoutError: read(12): no data before 60s install deadline` 等）。必须：

1. **立即停止所有操作**；不重试、不补第二次 install、不重跑 runner、不发 `StopSenser`、不清理/卸载、不自行拔 USB 重启。
2. 由机主**拔电池等待 10 秒，再装回冷启**。这是唯一规定的异常处理；不要用普通关机/挂起替代。
3. 保留 `runs\session-…` 日志、`firstlight-ovl24-fix2-summary.json`、`install_used=1`、`lightup-final.json` 等现场；允许事后只读检查这些本地文件。
4. 冷启后只由机主按 [ACCEPTANCE.md](ACCEPTANCE.md) 做人工目验，记录是否出现/可开模块，是否 OFF 默认、1–5/UI、方向。若没有模块或无法确认，只报告 unknown/未通过，**不得自动再部署**。

重要口径：**host no-return ≠ 安装失败，也 ≠ 安装成功**。若读数 `flash-mlv2_install.log` 看似 `MLV2_RESULT=0 changed=1`，它只是待核实的相机侧日志证据；本 fix2 runner 已把该分支改为 exit 3、仍写 `OWNER_NO_RETURN_NOTE`，不会返回 0 或自行验收。无论 flash 日志是否看似完成，都先按机主拔电池 10 秒纪律停手。

## 7. 失败、恢复与再次尝试

- 任何 `exit != 0`（包括 exit 3 的 F5/pack/no-return/其他门禁停止，以及异常 exit 1/2/4）都**不是可自动重试信号**。先读 console、`phase.json`、`events.jsonl`、`FAIL-*`、summary；报明 `install_used` 和是否已发 install。
- 同一冷会话绝不重跑；同一次机主授权也绝不自动变成多次尝试。要另起一轮，必须是新的明确授权、重新 cold 0D29 检查及（异常后）机主拔电池 10 秒冷启；不得覆盖旧日志。
- 不自行做临时卸载/回退动作。回退/保留规则与既有链一致：先保留现场与证据，机主才可决定是否手动 Mods OFF 或精确路径清理；不要删除目录/字体/其他 `.mod`，不要通配删除。需要新卸载工具时不做，只报告。
- 驱动故障只由机主手动修复；见 [TROUBLESHOOTING.md](TROUBLESHOOTING.md)。

## 8. 完成时的交付口径

Agent 最后报告至少包含：解压目录/bundle/runner 的 hash 复核结果、preflight 结果、`runs\session-…` 路径、各门禁通过到哪一步、`INSTALL_USED`、host 结果、相机侧证据、是否 no-return、机主人工目验是否完成。**预检/PASS/四段回读/F5 不是 fix2 实机 GO；没有 `docs/ACCEPTANCE.md` 的机主记录就写 `NOT GO / 待实机验收`。**
