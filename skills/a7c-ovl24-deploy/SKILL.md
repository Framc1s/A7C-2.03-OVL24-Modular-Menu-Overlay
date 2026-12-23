---
name: a7c-ovl24-deploy
description: >-
  Sony A7C（ILCE-7C，系统 2.03）OVL24 fix2（对外版本 V1.0，「在 A7C 上装 A7C II 菜单」）
  的实机部署、单次更新与精确卸载运行手册。配合完整部署包 deploy/ovl24-fix2-deploy-repo-20261221
  使用：核对底座兼容性、备份/版本锁/驱动/主机 backend，执行 cold 0D29 门禁、四段回读/23 步/F5、
  持久 pack 处理、install cap=1 与 60 秒 no-return 停手、机主人工验收与精确卸载。
  仅适用于 ILCE-7C FW 2.03 + 本 fix2 完整部署包；不适用于只有源码/文档的公开快照、
  不适用于其他机型/固件，也不能在现有其他 v1.0 底座/插件栈上直接覆盖安装。
---

# a7c-ovl24-deploy（OVL24 fix2 / V1.0 实机部署手册）

本 Skill 是**部署约束、门禁与判据**，不是相机/驱动自动化程序。Agent 只做只读检查、运行离线
preflight 与在机主明确授权后调用 `scripts/deploy.ps1`；绝不自动修改驱动、自动按键、自动拔插
USB/拔电池或自行重试 install。

> 路径约定：下文 `PKG` 指完整部署包目录 `ovl24-fix2-deploy-repo-20261221/`
> （本仓库中为 `deploy/ovl24-fix2-deploy-repo-20261221/`；执行前先 `Set-Location $PKG`）。
> 配套长文在 `references/`：`deploy.md`、`safety.md`、`acceptance.md`、`troubleshooting.md`、
> `dependencies.md`、`architecture.md`、`keys-fix2.md`。

## 0. 先判断：这次到底能不能部署？

按顺序回答，任何一项不满足都 **STOP**，不要假装能装：

1. **你手里是完整部署包，不是公开源码快照。**
   - 公开仓库 `a7c-github-release-20261221` 只有源码/文档/脱敏证据：不含 `.mod` / bundle / pack /
     core / req / guard，也缺两张本地生成的官方衍生头 `ovl15_icon_masks.h`、
     `ovl24_badge_digit_rects.h`，**无法直接部署**。
   -   可部署版本只在本仓库 `deploy/ovl24-fix2-deploy-repo-20261221/`（160 个文件，`SHA256SUMS`
     159 项全匹配），原样纳入自本项目 fix2 完整部署交接包。
2. **目标机型与固件唯一。** 仅 Sony ILCE-7C（α7C 一代）FW 2.03；
   运行期 `/version.txt` 必须整串等于 `39119_08.2026013101`；不升降级固件，不用于 α7C II
   （ILCE-7CM2）、A7M4 或其他机型。
3. **底座必须匹配，不能直接覆盖其他 v1.0 底座。** fix2 需要与部署包逐字节一致的
   `core 11032 B` / `req 1168 B` / `guard 13436 B`（见 §1 pin 表）。如果相机当前装的是别的
   v1.0 底座（例如 core/req/guard 为 14756 / 1396 / 17532 字节的另一套菜单栈），或同时挂着
   LookPicker、MenuTouchFull、AspectCrop 等其它插件：**不能直接部署 / 覆盖**。装 OVL24 等于
   拆掉现有 v1.0 底座与插件；需要机主另行备份、明确决定是否切换底座，并接受风险。
4. **暂无触控。** OVL24 fix2 仅支持物理按键（RIGHT 进入/更深、LEFT 返回/折叠），没有触控；
   依赖 MenuTouchFull 等插件提供的触控能力在 OVL24 下不可用。
5. **部署不是双击安装。** 需要 Windows x64、Python 3.11–3.13 独立 venv（`requirements.lock`）、
   复核过的 `Sony-PMCA-RE` checkout、机主手动绑定 `libusb-win32/libusb0`（`054C:0D29` 与
   `054C:0336`）、可验证整盘 `nflasha` 备份、电池 ≥80%、机主在场并逐次明确授权。
   不满足任一条件就不要进入写入步骤。

## 1. 固定 pin 与版本状态

| 对象 | 路径（相对 `PKG`） | 字节 | SHA-256 | FNV-1a-32 |
|---|---|---:|---|---|
| fix2 mod（当前） | `assets/mod/MenuOverlay.mod` | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` | `90e1e169` |
| fix2 bundle | `assets/bundle/ovl24-bundle.bin` | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` | `d0d5f5f3` |
| 持久 pack | `assets/pack/a7c2_ui.pack` | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` | `393ded2c` |
| core（复用段） | `assets/runtime/mlv2_core.bin` | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` | `01dfa030` |
| req（复用段） | `assets/runtime/mlv2.req` | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` | `12e386f8` |
| guard（复用段） | `assets/runtime/mlv2_guard_compact.elf` | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` | `87d13be7` |

- bundle 布局：`core(0,11032) || req(11032,1168) || guard(12200,13436) || mod(25636,104760)`。
- 禁止把 fix2 mod 换成 fix1（104772 B / `89b4c047…`）或旧版（103620 B / `43d7c54c…`）；
  runner 内置反 fix1 断言。pack 在旧版/fix1/fix2 中字节相同，但只接受精确 pin。
- **状态口径**：部署交接包生成于 2026-12-21 09:10（当时机主尚未验收，文档写 `NOT GO`）。
  之后机主于 **2026-12-21 17:54 +08:00** 明确反馈 fix2“现在测试通过了”，这是对外宣传
  V1.0 与公开发布包采用的 fix2 实机验收结论。fix1 与旧版仅作历史，不能把它们的结论外推到
  fix2，也不能把 fix2 的结论改写成 fix1 通过。

## 2. 机主前置与硬红线

- **机主亲自做**：确认电池 ≥80%、可验证的整盘备份（18/18 分区与清单哈希仍一致）、现场授权、
  Zadig / `Sony_USB_Device.inf` 手动驱动准备、异常时拔电池 10 秒、最终人工按键验收。
  Agent 不得自动运行 Zadig、`pnputil` 写操作、驱动安装器，不关闭签名强制。
- **每次写入前**：机主明确授权**这一次**部署（只部署 fix2 / `2210e24a…c189b6`），并能区分
  fix1/旧版。没有备份/授权/备份不可验证就不写相机。
- **只走 cold 0D29 → 0336**：相机开机、USB 海量存储；Windows 只看到唯一健康
  `USB\VID_054C&PID_0D29`（`Status=OK`、`Problem=0`、`Class=libusb-win32 devices`、
  `Service=libusb0`、FriendlyName 含 `ILCE-7C`）；在线 `PID_0336` 必须为 0；无
  `runs\locks\USB-BUSY.lock`、无 `runs\state\root.json`、无竞争 runner。
  物理关机 OFF 不会枚举，不是 cold 入口；不要依赖蓝牙/电脑遥控，也不要改这些设置。
- **不自动按键**：不自动 `MENU/ON/PLAY/S1/ENTER/导航/触控`；不自动拔插 USB/拔电池/关机。
- **单次 install（cap=1）**：同一冷会话只运行一次 `deploy.ps1`；60 秒 host no-return 立即停，
  不补 install、不重跑 runner、不 `StopSenser`、不删日志、不卸载 `/tmp_bt`、不补清理；
  唯一处理是**机主拔电池等 10 秒再装回冷启**。host no-return 既不是成功也不是失败。
- **失败即停**：版本锁、哈希、pack 类型/挂载、四段回读、23 步、F5、看门狗、日志任一异常 →
  停止并保留现场；同一冷会话不重试。
- **不覆盖历史与他人文件**：旧 mod/pack/runner/证据只读保留；不删 `/tmp/images` 目录、不删
  三份原厂字体、不通配删除、不写 `/setting`、`/etc/ld.so.preload`、不刷固件/分区。

## 3. 低自由度流程（按序，任何 FAIL 立即停）

1. **读文档与状态**：读 `references/deploy.md`、`references/safety.md`、`references/acceptance.md`；
   确认目标为 fix2（对外 V1.0）且机主已确认本次授权。
2. **准备环境（不碰相机）**：
   - Windows 10/11 x64，官方 CPython 64 位 3.11/3.12/3.13 建独立 venv，安装
     `requirements.lock`（详见 `references/dependencies.md`）。
   - 把复核过的 `Sony-PMCA-RE` checkout（tip `a82f5baaa8e9c3d9f28f94699e860fb2e48cc8e0`）
     放在仓库外，设置 `$env:OVL24_PMCA_ROOT = '<绝对路径>'`。
   - `$env:OVL24_PYTHON = (Resolve-Path .\.venv\Scripts\python.exe).Path`
   - 机主手动完成 `054C:0D29` 与 `054C:0336` 的 `libusb-win32 / libusb0` 绑定；0336 首次
     切换后才出现，失败时按 `references/troubleshooting.md` 用专用 `Sony_USB_Device.inf`
     或 Zadig 只选 `054C:0336` 手动处理，禁止用 `ILCE-7C.inf`（它匹配 0D28）。
3. **只读校验**（在 `PKG` 目录执行）：
   ```powershell
   & $env:OVL24_PYTHON .\scripts\verify_sha256sums.py
   & $env:OVL24_PYTHON .\scripts\preflight.py --offline
   & $env:OVL24_PYTHON .\scripts\preflight.py --live-pnp
   ```
   预期：`SHA256SUMS checked=159 errors=0`；`PREFLIGHT mode=offline status=PASS`；
   `PREFLIGHT mode=live-pnp status=PASS`。`live-pnp` 只读枚举 PnP，不打开设备。
4. **唯一一次部署**（仅机主当前时刻明确授权后）：
   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 `
     -Python $env:OVL24_PYTHON -OwnerAuthorized -BackupVerified
   ```
   不要直接运行 Python runner 绕过 wrapper；不要同时开第二个终端重跑。
5. **核对门禁（日志在 `runs\session-<时间>\`）**：
   - 本地 pin 全部 `pinned=True`；cold `054C:0D29` 唯一、在线 0336 为 0；
   - `0D29 → 0336` 认证成功；`/version.txt` 两次读到 `39119_08.2026013101`；
   - pack 只读预检通过（不存在，或精确等于 84032 B / `55b4ccba…938fc` 则复用）；
   - `/tmp_bt` 23 步全 `rc=0`、step23 `BASES_OK=1`；四段回读全 MATCH；
   - **F5 安装前硬门**必须恰好：
     ```text
     STATE hooks=stock v1_build=-1 shim=zero
     MLV2_RESULT=0 changed=0
     ```
     非 `stock/zero`（如 `hooks=v2 / shim=shim`）→ 该次停止，`install_used=0`，不清理绕过；
   - watchdog 持久心跳推进 + 三条日志回读 0 B；`INSTALL_USED` 从 0 置 1，只调用一次 install；
   - 成功回执应为 `INSTALL_RC=0`、`BASES_OK=1`、`MLV2_RESULT=0 changed=1`；host 返回
     exit 0 仍不是实机 GO。
   - **host no-return**：`install.host_result="no-return"` / `install_used=1` →
     立即停手保留现场，机主拔电池 10 秒冷启，之后只由机主做人工目验，不自动重试。
6. **机主人工验收**：按 `references/acceptance.md`，保持 Mods OFF 起步，由机主手动 ON 一次：
   我的菜单 → 模块化页面 → 只读项目 A / 值 01，RIGHT 进入 / LEFT 逐级返回、OFF/ON 重入、
   1–5 数字徽记与 UI、原厂其他栏目正常；首轮不测触控、不做破坏性测试。
7. **异常与卸载**：黑屏/卡死/异常重启/未知服务态 → 停止一切写入，机主拔电池 10 秒冷启。
   卸载先在原厂菜单手动 **Mods OFF**（仅停用）；冷启清 `/tmp_bt`；持久文件只能在既有 root
   shell 中先只读确认精确 size+SHA 后，精确删除 `/tmp/images/a7c2_ui.pack`（及当时仍存在的
   `/tmp_bt/mods/MenuOverlay.mod`）；严禁通配 / `rm -rf` / 删目录。详见
   `references/troubleshooting.md` 与 `references/acceptance.md`。

## 4. 结果口径（写报告必须遵守）

- 分层写：host 退出码 / 相机侧回读 / 机主人工观察；无证据的层写 `unknown`，不互相代填。
- 预检 PASS、四段回读、F5、QEMU/主机测试都**不是**实机 GO；`host no-return` 不等于安装失败
  或成功；安装前 F5 不是安装后状态。
- 当前依据：机主 2026-12-21 17:54 反馈 fix2“现在测试通过了”；不在报告里补写未提供的逐项
  验收细节、主机回执或时间线。
- 报告至少包含：`PKG` 路径与 hash 复核、preflight 结果、`runs\session-<时间>\` 路径、通过到
  哪一步、`INSTALL_USED`、host 结果、相机侧读数、是否 no-return、机主目验结论。

## 5. 许可与安全边界

本完整部署包仅用于**非商业研究、学习与设备互操作测试**，禁止商业售卖、付费代装、租售或
捆绑商用。包内 `PKG/LICENSE`、`PKG/NOTICE`、`PKG/README.md` 为 2026-12-21 交接原文（为保持
`SHA256SUMS` 与 preflight pin 完整未改）；项目权利人已决定在公开仓库的 `deploy` 分支与
Release 发布本部署包。包内 `a7c2_ui.pack` 等官方衍生资源与 `core/req/guard` 等既有 MLV2
链段权利归各自权利人，本项目不作授权或担保；如权利人异议将移除相关资产。部署写入风险
由机主自行承担，务必先做可验证整盘备份并遵守本 Skill 的全部门禁。
