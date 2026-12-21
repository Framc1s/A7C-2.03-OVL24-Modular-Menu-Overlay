# 完整安装说明（基于已验证的既有部署方式）

> **这是机主/授权执行者的运行手册，不是本包提供的安装程序。** 本发布包不含 live deploy runner、驱动安装器、固件或可部署二进制，也不会自动执行任何相机、USB、驱动或安装动作。  
> **当前状态（2026-12-21 17:54 +08:00）**：当前版本是 **fix2**；机主 17:54 明确反馈 fix2“现在测试通过了”，这是本包采用的 fix2 实机验收结论。本次没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节，本手册不补写。**fix1 为历史**：已实际安装，机主 07:40 目验 UI 与 1–5 数字徽记无问题，但左右键仍反（RIGHT 返回上一级、LEFT 进入下一级），fix1 整体不是实机 GO；其 07:27 更新部署 60 秒 host no-return（未收到 install 回执、当刻相机侧 unknown），安装成功由机主冷启后目验闭合。先读 [STATUS.md](STATUS.md)。本手册描述的是**原工作区中已审查的既有链**的操作口径；本公开包不是安装程序，也不授权任何新的部署或重试。

## 0. 适用范围与总红线

- **唯一目标**：Sony ILCE-7C（α7C 一代），FW 2.03，运行期 `/version.txt` 整串等于 `39119_08.2026013101`。不符、其他机型、其他版本一律停止；不升降级固件。
- **入口是 USB 海量存储（MSC）**。蓝牙、电脑遥控、飞行模式不是前置条件；不要为安装修改相机网络/蓝牙/电脑遥控设置。
- **每一次写入**必须由机主事先明确授权，且只执行一个冷会话、一次 install（`cap=1`）。不自动按 `MENU/ON/PLAY/S1/ENTER`、导航、触控，不自动拔插 USB/关闭相机/拔电池。
- **失败即停**：任一门禁失败、哈希/大小/类型不符、版本不符、超时、黑屏/卡死/花屏/异常重启/未知服务态，立即停止并保留现场。不补 install、不重跑 guard/runner、不补清理、不连续重试。
- **只允许由已审查的既有入口执行**：下述原工作区中的 guard/runner、23 步 staging、pack 处理均不在本发布包内。不要从本包另写或运行新的写入/驱动脚本，不要为了让流程通过而改 driver、DLL、runner 或哈希。
- 本文 PowerShell 例子均为**只读检查**，另有标注的手动驱动步骤仅可由机主管理员执行。涉及 `<...>` 的路径都是占位符，**不是可直接复制的本机绝对路径**。

## 1. 先准备：机主确认、备份与版本

### 1.1 每次写入前，机主必须确认

1. 电池接近满电（**建议 ≥80%**；本链无法可靠代读充电状态，必须机主目视），并处于安全时间窗；异常时能在场拔电池 10 秒。
2. 明确授权**这一次**部署/更新，确认目标版本、mod/bundle/pack 大小和 SHA-256；分清旧版、fix1（历史）与 fix2（当前）。fix2 的实机通过是机主 17:54 的反馈，不等于对未来任何写入的授权。
3. 异常物理动作只由机主做：拔 USB、拔电池、重新开机等。
4. 已阅读本次人工验收与停止条件（本文 §8、§9）。

### 1.2 可验证备份（不随包分发）

- 历史报告口径：nflasha 整盘 **18/18 分区**镜像与清单哈希完整；`nflasha10` 承载 `/etc` 与 `/tmp`（约 12,288 KB，vfat），备份时原有三份字体且没有 `a7c2_ui.pack`。
- 每次写入前，须在本地重新只读复核这份可验证备份仍可读且清单/关键镜像哈希一致；**没有可验证备份，不得写相机**。备份属于机主私有资产，绝不放进 GitHub 发布包，也不要交给第三方。
- 区分介质：`/tmp_bt` 是 **RAM tmpfs**（冷启清空）；`/tmp` 在 nflasha10 闪存，`/tmp/images/a7c2_ui.pack` 与 `/tmp/jiritsu/c2.bin` 是**持久**文件，冷启不会清除。

### 1.3 版本锁与产物钉值

1. 写入前对两个独立工作树做快照/tag，保持工作树干净；旧 mod/pack/runner/bundle/证据/旧 QEMU run 只读保留。**只有验收通过才可标 verified**。
2. 对本次批准 manifest 中的 mod、bundle、core、req、guard、pack、runner/guard/后端 DLL 逐个计算字节数和 SHA-256（及适用时的 FNV-1a-32）；调用前后复核。下表含 **fix2 当前值** 与 fix1/旧版历史值，**不是可部署文件**，也不是未来版本自动许可：

   | 对象 | 字节 | SHA-256 | FNV-1a-32 |
   |---|---:|---|---|
   | core | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` | `01dfa030` |
   | req | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` | `12e386f8` |
   | guard | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` | `87d13be7` |
   | **fix2 mod（当前）** | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` | `90e1e169` |
   | **fix2 bundle（当前）** | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` | `d0d5f5f3` |
   | fix1 mod（历史） | 104772 | `89b4c0474bfaa8094aa043d2d64f29f18bc9abcb8a85e648bc646937f4df085e` | `c1856301` |
   | fix1 bundle（历史） | 130408 | `4f0d985ccf3baac5e835eb7f88fc984868729bc8119995609de78da8acb02941` | `9cc2139b` |
   | pack（旧/新相同） | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` | `393ded2c` |
   | 旧版 mod（仅对照） | 103620 | `43d7c54c21572565c1b5ec4d2cf4d035bcb11672174956b32c65e31fa91af658` | `908c31c0` |

3. **运行期锁**：既有 runner 对相机 `/version.txt` 读取必须得到 `39119_08.2026013101`。不改相机语言、`Backup.bin`/`Backup.bak`、系统字体或系统分区。
4. 仅在主机侧做只读旧/新 pack 判定时，可用本包 [tools/check_pack_update.py](../tools/check_pack_update.py)；它只算候选文件哈希并比较调用者给出的参数，不访问 USB/相机/驱动，不写不删。真正写入必须在批准链里执行。

## 2. 主机环境与 USB 模式

已验证环境示例（不是强制版本 pin）：Windows 10 `10.0.26100`、Windows PowerShell 5.1、Python 3.11.9 venv、pyusb 1.3.1、libusb_package 1.0.30.1。其他系统/版本需另行审查，不要照抄版本号。

1. 相机开机，设为 **USB 海量存储**连接电脑。不要用 WPD/MTP（`0D2B`）、不要依赖蓝牙或电脑遥控。
2. **“cold 0D29”是 USB/链状态，不是物理电源 OFF**：相机已开机、当前只枚举标准 MSC `054C:0D29`，尚未经本链切到服务态 `0336`。物理关机时 USB 不枚举，PnP 门不可能通过；把相机拨到 OFF 不是 cold 入口。
3. 只读在线检查示例（不会打开/认证设备）：

   ```powershell
   Get-PnpDevice -PresentOnly |
     Where-Object { $_.InstanceId -like 'USB*VID_054C*' } |
     Select-Object Status,Class,FriendlyName,Problem,Service,InstanceId
   ```

   **通过条件（同时满足）**：在线 Sony 目标只有唯一 `USB\VID_054C&PID_0D29\...`（后缀因机器而异）；`Status=OK`、`Problem=0`、`Class=libusb-win32 devices`、`Service=libusb0`、`FriendlyName=ILCE-7C`。在线 `PID_0336` 必须为 **0**。不存在 `USB-BUSY.lock`、竞争 runner 或活动主机 state。
4. 若只见 `0D2B`/`0994` 等非 MSC：停止，请机主把相机切回 USB 海量存储后重新只读检查；不要自动改设置、热认证或重试。

## 3. 驱动前置（只由机主手动）

### 3.1 双 `libusb-win32` 绑定

| USB 身份 | 何时出现 | 必须绑定 |
|---|---|---|
| `054C:0D29` | USB 海量存储时 | `libusb-win32`，服务 `libusb0` |
| `054C:0336` | 经既有链首次切到服务模式后 | `libusb-win32`，服务 `libusb0` |

两者都**不是** libusbK、WinUSB、USB Serial。已正常工作的 0D29 不要重装/删除。驱动变更仅由机主明确手动执行；本包/文档作者没有运行、也不会运行 Zadig、`pnputil` 写命令或安装器。

**手动路径参考**：机主以管理员运行 Zadig → `Options → List All Devices` → 只选精确的 `054C:0D29` → 目标 `libusb-win32`。首次经既有链切服务态时才出现 `054C:0336`；若首次切换超时，机主先在 Zadig 只选 `054C:0336` 绑 `libusb-win32`，再按既有纪律重新冷启/连接后重试。不要使用其他项目的 WinUSB/libusbK 说明。

### 3.2 `0336` 缺专用 INF：`Sony_USB_Device.inf` 恢复

历史故障形态（**脱敏示例**）：0D29 auth 成功后直切 0336，PnP 出现 `USB\VID_054C&PID_0336\<host-instance>`，但 `Problem 28 (0x1C)`、`ProblemStatus 0xC0000490`、Class/Service 空。只读根因：**0336 的专用 libusb-win32 INF 不在 DriverStore**，不是签名错误或共享 `libusb0` 文件丢失；phantom 的旧绑定不算在线可用。

- 专用源包必须是 **`Sony_USB_Device.inf`**，DeviceID 为 `VID_054C&PID_0336`。**不要用 `ILCE-7C.inf`**（该快照中它实际匹配 `VID_054C&PID_0D28`，不是 0336）。
- 修复后发布名 `oemNNN.inf` 和实例后缀 `<host-instance>` 只是占位示例；`oem###` 与后缀在各机器不同，必须现场查询，不能写死或公开当机值。

**仅机主管理员手动的恢复步骤**：

1. 只读确认当前 `0336` 在线（`Present=True`），且本地源 INF 的 `DeviceID` 确为 `VID_054C&PID_0336`。如果 0336 不在线，不要为了“修驱动”去运行 runner/认证。
2. 由机主手动安装专用 INF，例如（路径是占位符；**不要由 agent/自动脚本执行**）：

   ```powershell
   # 仅供机主以管理员身份手动执行
   pnputil /add-driver '<机主驱动目录>\Sony_USB_Device.inf' /install
   ```

   也可由机主在设备管理器“从磁盘安装”指向同一 INF，或仅在 0336 在线时用 Zadig 只选 054C:0336 绑 `libusb-win32`。**不加 `/force`**，不先删除任何 `oem###` 包，不卸载正常的 0D29 包，不关闭签名强制；失败即停，不连续重试。
3. 只读验收（全部满足）：
   - `pnputil /enum-drivers` 中存在 Provider `libusb-win32`、Class `libusb-win32 devices`、Original Name `sony_usb_device.inf` 的新包；记录当前 Published Name（不是固定 `oem250.inf`）。
   - 当前在线 0336 实例：`Status=OK`、`Problem=0`、`Class=libusb-win32 devices`、`Service=libusb0`、`Present=True`、`ConfigManagerErrorCode=0`；不再 Problem 28/`0xC0000490`。
   - 实例实际绑定的 `InfPath` 指向上述新 `oem###.inf`（不是旧 0D29/0D28 包），`MatchingDeviceId` 为 `usb\vid_054c&pid_0336`，Provider 为 `libusb-win32`、驱动版本 `1.4.0.0`、`ConfigFlags` 不再是 `0x40 FAILEDINSTALL`。
   - `libusb0` 服务存在、phantom 仍显示 libusb0、仅 0D29 auth OK **都不算** 0336 验收通过。
4. 验收后由机主拔电池 10 秒冷启，重新连接 USB 海量存储，再从 cold 0D29 只读门开始。

### 3.3 主机 backend：`libusb_package.find_library`

- 历史症状：venv 中已有 `libusb_package/libusb-1.0.dll`，但无参 `l1.get_backend()` 返回 `None`，枚举前反复 `NoBackendError`，最后 runner 在 30 秒内退出（exit 4）。这通常不是相机/驱动问题。
- 已应用的精确主机修复（仅作用于主机 `a7c_jiritsu.py` 的 backend 初始化）：

  ```python
  import libusb_package  # noqa: E402
  _be = l1.get_backend(find_library=libusb_package.find_library)
  if _be is not None:
      usb.core._get_backend = lambda: _be
  ```

- 保持 fail-closed：backend 为 `None` 时不装 hook、后续找不到设备就失败。修改前备份原文件并保留 diff，重新钉哈希；不改驱动/DLL 来绕此问题。若仍 `NoBackendError`，停止部署，按主机 backend 修复流程处理。

## 4. 唯一冷会话：受控门禁顺序

下面是既有链（旧版完整运行；fix1 00:19 首次尝试停在 F5，fix1 07:27 另一次更新部署通过全部门禁并发出唯一 install）的低自由度历史顺序。fix2 的安装执行日志未在本次输入中提供，本手册不补写其步骤事实。由机主明确授权的执行者调用**既有**入口；本包无 runner。

### 4.1 入口、认证与版本

1. 启动前再次只读确认 cold 0D29 唯一、在线 0336 为 0、无锁/无竞争。进入既有 `ovl24_guard.ps1` → `firstlight_ovl24.py` 路径（原工作区脚本，**本包不附**）；**每冷会话只调用一次**。
2. runner 记录 `cold-direct-0D29`，读 `/version.txt` 为 `39119_08.2026013101`；0D29 direct 认证并切 0336；随后读 `/version.txt` 等复核；`stop_senser_sent=false`。
3. 任一认证/版本/模式门失败：停止，保留输出，不重试、不改驱动/相机设置。

### 4.2 bundle 上传与 staging 回读

1. 上传已批准 bundle 到持久 `/tmp/jiritsu/c2.bin`：若旧文件恰为已批准的旧 SHA，则按继承的精确逻辑替换并回读；其他情况停止。**此步不是 install，也不是 overlay 生效**。
2. 既有 23 步 staging 脚本建立/重建 RAM `/tmp_bt` tmpfs（约 16 MB），从 bundle 提取 `core / req / guard / mod` 到：

   | 段 | 相机路径 | 期望（fix2 示例；fix1 历史值在括号） |
   |---|---|---|
   | core | `/tmp_bt/mlv2/core.bin` | 11032 B / `f38d…d06af` / FNV `01dfa030` |
   | req | `/tmp_bt/mlv2.req` | 1168 B / `e28a…9f65` / FNV `12e386f8` |
   | guard | `/tmp_bt/mlv2_guard` | 13436 B / `b471…66cc5` / FNV `87d13be7` |
   | mod | `/tmp_bt/mods/MenuOverlay.mod` | 104760 B / `2210e24a…c189b6` / FNV `90e1e169`（fix1 历史：104772 / `89b4…085e` / `c1856301`） |

3. 相机侧必须回读四段的 `wc -c` + `busybox sha256sum` + guard 的 FNV，**全部 MATCH**；G2 再复核 guard 与 req 头，大小/hash 不变。23 条命令体必须全部 `rc=0`，末步出现 `BASES_OK=1`。任一失败：不写 pack、不 install、不重试。

### 4.3 安装前 F5：必须恰好 `stock / zero`

guard `check-smoke` 必须 `rc=0` 且原文为：

```text
STATE hooks=stock v1_build=-1 shim=zero
MLV2_RESULT=0 changed=0
```

这是**安装前**硬门，不是安装后状态。fix1 的 **00:19 首次尝试**在这里看到 `hooks=v2 / shim=shim` 并按门禁停止（该次 `install=0`）；那是历史记录。机主冷启并另行明确授权后，**fix1 07:27 更新部署**在同一门前读到 `stock / zero` 并通过，随后发出 fix1 唯一 install。任何后续尝试若在此看到非 `stock / zero`，仍必须按门禁停止：**不得清理旧运行态绕过，不得继续 pack/install**，按 §9 冷启并另行获授权。

### 4.4 持久 pack：只读预检、精确更新/复用、写后回读

1. `P0` 只读确认 `/tmp` 挂载自 `/dev/nflasha10` 且 vfat rw；`/tmp/images` 是目录；记录原有条目（旧备份时三份原厂字体：`MYingHeiC-Big5-SJ_wIcon.ltt` 1,150,740 B、`MYingHeiC-GB18030-SJ_wIcon.ltt` 2,054,740 B、`Sony_DI_Icons.ttf` 619,664 B）。**不覆盖、不删除任何字体或其他文件。**
2. 目标精确路径：`/tmp/images/a7c2_ui.pack`。根据现有状态：
   - **初始安装**：目标必须不存在；F5 后再确认不存在，才可上传精确路径。写后回读为普通文件、size/SHA 等于批准值，其他条目未变。
   - **更新已存在**：相机侧先只读取得旧文件类型/size/SHA，且必须精确匹配已批准旧规格（本次旧规格 `84032 / 55b4ccba…938fc`）；不符合就 STOP。新 pin 与旧 pin 完全相同 → 校验后**复用，不写**（fix1 的 P0 只读预检即此分支，`write_permitted=false`；07:27 部署回读仍为同 pin）。若新 pin 不同，只能在旧 pin 精确匹配后由批准链替换**唯一精确路径**，不删目录、不 `rm`、不通配；写后回读新 size/SHA，其他条目不变。
   - 目标类型非普通文件、未知旧哈希、缺少旧规格或出现任何其他变化：STOP，不盲目删除/重写。
3. 主机端判定可选用 [tools/check_pack_update.py](../tools/check_pack_update.py)，但输出只是决策，绝不替代实际链和授权。

### 4.5 看门狗、日志、单次 install 与 60 秒 no-return

1. 启动既有 SD 看门狗后，要看到持久心跳推进并出现 `[WD] gate OK: persistent heartbeat advanced; install permitted`。I0 清零并回读三个日志均为 0 B：

   ```text
   /tmp/jiritsu/mlv2_install.log
   /tmp/jiritsu/mlv2_install.stderr
   /tmp/jiritsu/ovl5_trace.log
   ```

2. 同一冷会话 **install 只允许 1 次（cap=1）**，随后不得自动按任何键。
3. 若 60.0 秒 no-return（历史原文 `OSError: read(12): no data before 60s install deadline (last=GenericUsbException())`）：立即停手、保留现场。**不补第二次 install、不重跑 guard/runner、不发 StopSenser、不删日志、不卸载 `/tmp_bt`、不补清理。** 只可在通道仍可用时做只读拉取；通道 dead 就记 dead。
4. **判读**：`host no-return ≠ 安装失败`，也不等于成功；当刻相机侧 `unknown`。安装前 F5/lightup 不是安装后状态。旧版后来由机主观察确认；**fix1 的 07:27 更新部署也发出唯一 install 后 60.1 s host no-return（runner exit=3），历史记录未取得安装回执；机主冷启后于 07:40 确认 fix1 实际安装成功、UI 与 1–5 数字徽记无问题，但左右键仍反（历史）**。安装成功由机主实际观察闭合，不改变 cap=1/no-retry 纪律；fix1 整体不是实机 GO（历史）。fix2 当前实机结论为机主 17:54 的“现在测试通过了”；其安装执行细节本次未提供，不应从 fix1 历史外推。

## 5. 主机结果退出码怎么读（不要被 wrapper 迷惑）

- 外层 PowerShell wrapper 可能 `exit=0`，实际内层 runner 可能 `exit=3`；以 runner 落盘的 summary/exit 文件为准，同时看 install 是否真的发出。
- 旧版：wrapper 0、runner 3、`install_used=1`、60 秒 no-return → host no-return，后由机主观察闭合。
- fix1 00:19 首次尝试（历史）：wrapper 0、runner 3、`install_used=0`、install null、F5 non-stock → **不是 no-return**，也没有安装尝试；是安装前门禁停止。
- fix1 07:27 更新部署（历史）：wrapper 0、runner 3、`install_used=1`、install=`host-no-return-camera-side-unknown`、耗时 60.1 s → host no-return；机主冷启后 07:40 确认安装成功、UI 与 1–5 数字徽记无问题、左右键仍反。没有 install 回执不等于“未安装”；fix1 整体不是实机 GO。
- 分类写结果：host 返回/退出码、相机侧回读、机主观察三层分开；无证据的层写 `unknown`，不要互相代填。

## 6. 结束后的现场纪律

- 成功返回或经批准人工测试时：**只拔 USB**，不拔电池、不让相机自动关机；不重连电脑、不补 install、不重跑入口。
- 当前/异常未知状态：不要尝试“修好再试”，直接按 §9。
- 不自动做资源缺失/坏包破坏性测试；不把 `progress/adjust` 当视觉已验收；首轮不测触控。

## 7. 正常/异常下的精确卸载

### 7.1 分层理解

| 层 | 动作 | 结果 |
|---|---|---|
| 1 | 在原厂菜单手动 **Mods OFF** | 只停用 overlay，不删任何文件；不等于卸载 |
| 2 | 按既有 mlv2 链自身文档停用/收尾 | 本包不定义新卸载脚本；不要用重跑部署入口代替卸载 |
| 3 | 机主拔电池 10 秒冷启 | 清 RAM 注入与 `/tmp_bt`；**不清** nflasha10 上持久 pack 或 `/tmp/jiritsu/c2.bin` |
| 4 | 在**既有 root shell**（必须已有合法入口）精确删除本包持久文件 | 见 §7.2；只动已核对精确路径 |
| 5 | 既有救砖/整盘恢复流程 | 不在本包能力内，见 §9；不能保证修复完全无法启动的相机 |

### 7.2 精确删除顺序（仅机主/明确授权执行者）

1. 若界面可操作，先原厂菜单手动 **Mods OFF**，确认回到原厂界面且其他栏目无残留。无法进入 Mods 页则按异常直接冷启，不要重复按 ON。
2. 按既有 mlv2 链流程停用/收尾；不要自行写 `/proc/162/mem`、`/etc/ld.so.preload`、`/setting`、刷固件或动系统分区。
3. 机主拔电池 10 秒再装回冷启：清 RAM 注入和 `/tmp_bt`。若 `/tmp_bt/mods/MenuOverlay.mod` 仍存在，**仅在** size/SHA 与当前已批准 mod 精确相符时，才在既有 root shell 执行 `busybox rm -f /tmp_bt/mods/MenuOverlay.mod`；冷启后通常已不存在，**不要为了删除它而重建 tmpfs/上传**。
4. 在既有 root shell 先只读确认 `/tmp/images/a7c2_ui.pack` 是普通文件且 size/SHA 精确等于当前安装的已批准版本（旧版 `84032 / 55b4ccba…`；若未来变更则用该版 manifest）。相符后**只**删除精确路径：

   ```text
   busybox rm -f /tmp/images/a7c2_ui.pack
   ```

   不符合则 STOP 并上报，不能删除未知文件。
5. **持久区 `/tmp/jiritsu/c2.bin` 的 staging 缓存**：fix1 历史阶段，它在 00:19 首次尝试时已更新为 fix1 bundle `130408 B / 4f0d985c…b02941`；fix1 07:27 部署读到它已匹配、未重传。它是 staging 缓存，不是 overlay 是否生效的证据。fix2 的部署/安装记录本次未提供，因此**不能假定 c2.bin 现在是 fix2 bundle**；清理前必须先在既有 root shell 只读核对它的实际 size/SHA。若机主/主审决定彻底清理本项目文件，仅在它精确等于你已批准的某一版本 bundle（例如历史 fix1 `130408 B / 4f0d985c…b02941`，或经核实后的 fix2 `130396 B / b0154d00…aa82a9`）时，才可只删除这一精确路径：

   ```text
   busybox rm -f /tmp/jiritsu/c2.bin
   ```

   它不属于已验证最小卸载的生效文件清单；不删除也不代表 overlay 仍在生效，但会留下一个 staging 副本。不要删除 `/tmp/jiritsu` 目录或任何其他文件。旧版曾用的 c2.bin pin 是 `129256 / aabd82ca…22c9c`，不要拿错哈希。
6. **严禁**通配删除（`/tmp/images/*`、`*.pack`、`/tmp_bt/mods/*` 等）、`rm -rf`、删 `/tmp/images` 或 `/tmp_bt/mods` 目录、删三份原厂字体、其他 `.mod` 或未知文件。不要用 `StopSenser`/install/重跑 runner 作为卸载。
7. 删除后只读确认目标文件不存在、三份原厂字体仍在（大小与旧备份一致：1,150,740 / 2,054,740 / 619,664 B）、其他条目未动；冷启后确认原厂菜单正常、Mods 不再加载本包。

## 8. 给机主的人工测试（仅在明确放行后）

### 8.1 放行前提与当前实机状态

- **当前版本 fix2**：机主于 2026-12-21 17:54 +08:00 明确反馈“现在测试通过了”，本包据此记录 fix2 实机验收结论。本次输入未附 fix2 的安装回执或逐项目验细节，本手册不补写，也不把这当作对未来任何写入/再次部署的授权。
- **fix1（历史）**：07:27 更新部署实际安装；07:40 机主目验确认 UI 与 1–5 数字徽记无问题，但左右键仍反、fix1 整体不是实机 GO。fix2 的当前通过不改变这段历史。
- 任何后续版本或新的写入都必须另行获得机主明确授权、经审查并完成完整门禁后，才可由机主做对应版本的人工复测；未授权/未知/异常状态先按 §9，不放行测试。永远由机主/经明确授权者手动按键；agent 只提供读步骤和记录结果。

### 8.2 最小步骤

1. 结束时只拔 USB，机主接手。保持原厂 `Mods` 列表项 **OFF**，确认 `A7CII OVL24 Parent Context` 存在且 OFF；原厂菜单/我的菜单正常，无自动开启、残留、黑屏或异常重启。
2. 机主手动 ON 一次：进入「我的菜单」→「模块化页面」等相关二级页，逐项目视 **1–5** 数字都在徽记内、清晰、无溢出/不偏移（fix1 该 UI/数字项已由机主 07:40 确认通过；fix2 未改该实现，但本次未提供逐项复验细节；任何后续候选仍需确认不回退）；再看「模块化页面」行的物理 RIGHT/LEFT 与重入。
3. 回到原厂 Mods 手动 OFF，再 ON 一次，确认可重入、不卡死、不黑屏、不异常重启。
4. 状态稳定后，才小范围验 `PLAY`/`S1` 暂隐 → `MENU` 仅恢复；`UP` 在挂起时透传原厂语义；之后仍能返回/OFF。
5. 不在首轮做资源缺失/坏包破坏性测试、progress/adjust 视觉验收、触控或扩展页矩阵；实机不含 QEMU 自定义字体，不承诺与 QEMU 抗锯齿一致，须如实记录。
6. 只有机主明确报告**对应版本/哈希**的验收结论，才把该版本记为对应的实机状态；不同版本不互相外推。当前 fix2 的依据是机主 17:54 的“现在测试通过了”。

## 9. 异常与停止条件

### 9.1 立即第一动作

出现黑屏、卡死、无响应、异常重启、持续花屏/撕裂、overlay 残留不恢复、自动开启、串值/错页、非目标栏目变化、未知服务态等：**停止一切写入和重复 ON/导航**。不再运行相机工具或脚本，不反复试错。

由机主**拔电池，等待 10 秒，再装回开机**。普通关机可能只是挂起，不等于 RAM 断电。冷启后只做原厂启动/菜单观察；若仍异常，停止并联系主审，不使用未验证脚本恢复。

### 9.2 分支表

| 现象 | 动作 |
|---|---|
| fix1 历史首次尝试（00:19）：`F5 hooks=v2 / shim=shim` | 该次硬门禁停止、`install=0`；不清理绕过、不 pack、不 install。冷启并另行授权后的 07:27 部署已通过该门并实际安装 fix1；不要用此历史当当前 fix2 状态 |
| 单次 install 60 秒 no-return（旧版与 fix1 07:27 均发生） | 停手保留现场；不补 install/不重跑/不 `StopSenser`/不删日志/不卸 `/tmp_bt`；相机侧 unknown。旧版与 fix1 后来均由机主观察确认安装成功；fix1 的 UI/1–5 通过但左右键仍反，整体不是实机 GO（历史）；不能自动重试 |
| fix1 历史：已安装、UI 与 1–5 通过，但左右键仍反 | fix2 已修根因：源头常量、撤销 bridge 补偿、gateway canonical，共 5 行语义；机主 17:54 确认 fix2“现在测试通过了”。新写入仍需另行授权；不能把旧版/fix1 结论或本次整理当作新部署许可 |
| `NoBackendError` | 停止；核对主机 `libusb_package.find_library` backend；不改驱动/不装包；必要时回主机修复流程 |
| 0336 `Problem 28` / `0xC0000490` / Class/Service 空 | 停止；转 §3.2 专用 `Sony_USB_Device.inf` 机主手动恢复；不热认证、不重试 runner |
| 旧 pack 哈希/类型/挂载/其他条目不符 | STOP；不覆盖/不删除目录/不通配；上报主审 |
| 版本锁/四段回读/23 步/F5 任一失败 | STOP；不写 pack、不 install、不重试；保留输出 |
| 未知/黑屏/卡死等界面异常 | 机主拔电池 10 秒冷启；只读取证；不自动重试 |

### 9.3 恢复边界

历史资料把“相机完全无法启动时 USB 服务模式是否仍可连通”列为未实测盲区。本包不提供固件/分区恢复或救砖工具，**不能保证修复完全无法启动的相机**；不能把旧版照片、QEMU 或验证过的前门禁外推为救砖能力。恢复决策由机主/主审按既有资料处理，不新造破坏性试探。

## 10. 边界声明

本说明总结自既有的 `a7c-ovl24-deploy` Skill、首次旧版部署报告、fix1 两次更新部署记录（00:19 首次尝试在 F5 停止；07:27 更新部署通过门禁并发出唯一 install）及机主 2026-12-21 07:40（fix1）与 17:54（fix2）的反馈。它不保证未来任何版本可安装；不授权绕过任何门禁；不提供下载或安装驱动、固件、官方字体或完整包的许可。权利与许可见 [NOTICE.md](../NOTICE.md) 与 [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)。
