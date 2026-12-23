# 安全边界与停止纪律

## 1. 当前授权边界

- 本仓库的制作/验证只做文件打包、离线主机测试和静态审计；**没有连接或写入相机，没有 install，没有驱动修改，没有访问真实 USB**。
- 公司端执行 Agent 只有在机主明确授权、已复核目标/备份/驱动/安全窗后，才可启动一次 `deploy.ps1`。本包不是公开通用刷机工具，不适用于其他机型、其他固件或其他 mod/pack。
- **状态不是 GO**：fix2 是离线验证候选；预检 PASS、四段回读、F5、host 返回、旧版实机成功都不能代替机主新的目验。只有 [ACCEPTANCE.md](ACCEPTANCE.md) 签完才可变更实机状态。

## 2. 必须保持的硬门

1. **cold 0D29 入口**：相机开机、USB 海量存储，Windows 只看到唯一健康 `054C:0D29`（Status OK / Problem 0 / class `libusb-win32 devices` / service `libusb0`）；在线 0336 数量为 0；无其他 Sony USB PID；无并发 lock/state/runner。
2. **0336 libusb0**：切到服务态后 0336 必须由 libusb-win32/libusb0 正常绑定；Problem 28/无驱动/Class 空则停止，由机主手动处理，Agent 不代改驱动。
3. **版本锁**：两次读 `/version.txt`，必须精确等于 `39119_08.2026013101`；不符即停，不升级/降级，不改语言/字体/Backup。
4. **四段回读**：core 11032、req 1168、guard 13436、mod 104760，每段字节数、SHA-256、FNV-1a-32 全 MATCH；23 步全 rc=0 且 `BASES_OK=1`；否则不写 pack、不 install。
5. **F5 stock/zero**：只有精确 `STATE hooks=stock v1_build=-1 shim=zero` 且 `MLV2_RESULT=0 changed=0`（命令 rc=0）才继续；任何旧 v2/shim/旧运行态立即停，不清理、不重试、不 install。
6. **pack 精确状态机**：只允许 `/tmp/images/a7c2_ui.pack`；只接受不存在/精确旧 pin/精确新 pin；未知、非普通文件、挂载或目录错、哈希不符一律拒绝；旧 pin 替换前必须新鲜精确重查；相机侧回读必须新 size+SHA 且其他条目正向不变；禁止通配/目录删除、删字体或改其他条目。
7. **watchdog**：两次持久心跳/LAST-KNOWN 必须不同且推进，I0 三日志清零回读通过，才可进入唯一一次 install。
8. **install cap=1 / 60 秒 no-return**：只调用一次 `run_step_install`，`INSTALL_USED` 在调用前从 0 置 1；GO 前设 absolute deadline，读操作受同一 60 秒预算约束。host no-return 立即停，不补第二次、不重跑、不发 StopSenser、不清理/卸载。
9. **不自动按键**：不自动 MENU/ON/PLAY/S1/ENTER/导航/触控，不注入键码；正常返回后保持 OFF，由机主手动 ON 一次验收。

以上门禁在 `scripts/firstlight_ovl24_fix2.py`、`scripts/deploy.ps1`、`scripts/preflight.py` 中实现；`scripts/static_audit.py` 和 `tests/` 会验证其文本/纯逻辑语义。修改任何安全门禁前必须重新审计/重算 manifest，不可在部署现场临时改。

## 3. cold 与物理 OFF

**cold 是 USB/链状态，不是物理关机。** 相机要开机并处于 USB 海量存储才可能枚举唯一 0D29。物理 OFF 时没有枚举，不能把“我关了相机”当作 cold 通过。

- 常规部署**不要求**物理 OFF。
- 不需要蓝牙、电脑遥控、飞行模式；不要改这些设置。
- 出现热 0336、0D2B、0994、0D28 或其他 PID：停止。热 0336 禁止热认证/重试；由机主按异常冷启纪律处理。
- USB 海量存储连接方式以机主现有正常连接为准；不要照其他项目改 USB Connection/语言等设置。

## 4. host no-return（唯一既有异常处置）

触发：60 秒内没有 install 返回；summary `install.host_result="no-return"`，`INSTALL_USED=1`，本 fix2 runner 的 `verdict="host-no-return-owner-battery-cold-restart"`。

必须：

1. 停手；不补 install、不重跑、不追加清理/卸载、不自动拔 USB/断连、不发 StopSenser、不自行按 ON。
2. **机主亲自拔电池等待 10 秒再装回冷启**；普通关机可能只是挂起，不算。
3. 保留现场与本地日志（`runs/session-…`），只读查看本地证据。
4. 冷启后只由机主按 [ACCEPTANCE.md](ACCEPTANCE.md) 观察；如果看不到模块/无法确认，只记录未通过或未知，不能自动重部署。

口径：**host no-return ≠ 安装失败，也 ≠ 成功**。即使只读拉回的 flash 日志看似 `MLV2_RESULT=0 changed=1`，也只是待核实的相机侧证据；fix2 runner 已将该路径作为 exit 3 安全停止并写机主通知，不再返回 0。

## 5. 驱动和机主手动动作

- Agent 只做只读 PnP/OEM 查询；**绝不自动运行 Zadig、pnputil 安装/删除、安装器、驱动替换/卸载、关闭签名强制、`/force`**。
- 0D29/0336 都必须是 `libusb-win32` / `libusb0`，不是 libusbK/WinUSB/Serial。
- 0336 专用源是 `Sony_USB_Device.inf`（`VID_054C&PID_0336`），不是 `ILCE-7C.inf`（该文件匹配 0D28）。驱动包/OEM 名/实例后缀因机而异，不可硬编码他人机器的实例或发布号。
- 首次没有 0336 驱动时，部署会在 install 前安全停；机主手动绑定 0336 后要拔电池 10 秒冷启，再次从 cold 0D29 检查并通过新的单次授权，不能热重试。
- 失败驱动安装不要连续重试、不要删正常 0D29 包；记录原文并上报。

## 6. 允许的相机写入与禁止项

既有链的写入面仅限：staging `/tmp_bt`（RAM）、冷转服务态的既有 `StartSenser` 认证、精确 staging 所需的临时/持久文件、唯一一次 install、`/tmp/jiritsu` 日志/watchdog、以及严格精确的 `/tmp/images/a7c2_ui.pack` 路径（仅在上面的门通过后）。失败时不得擅自扩展动作。

禁止：

- 修改/删除 `/tmp/images` 目录、三份原厂字体、其他 `.mod`、语言、系统字体、`Backup.bin`/`Backup.bak`、固件/系统分区；禁止 `rm -rf`、通配删除、目录删除。
- 使用其他 mod/pack、改 pin 绕过、临时替换 guard/core/req/watchdog/staging 来“试一下”。
- 重置相机、配对其他设备、格式化、升级/降级固件、清 camera settings、修改危险网络/蓝牙配置。
- 并发运行两个部署入口、自动重跑、失败后脚本自动 rollback/清理、补发 install、调用 StopSenser。
- 通过调用旧 fix1 runner/旧包/旧版实机 GO 来绕过本包。
- 把带真实 USB 实例后缀、本机路径、token、session/job 信息的原始日志复制回仓库或公开渠道。

## 7. 失败、回退与保留现场

- 任一门禁/异常/非零退出 = STOP。先保存 `runs/session-…`、`phase.json`、`events.jsonl`、summary、原始 stderr/console。不要在失败现场直接重复执行 start。
- 不发明新回退脚本。回退/卸载沿用既有链的机主手动流程；先保留现场和证据，再由机主决定。任何删除必须精确核对当前 size+SHA 和精确路径，且不得动其他文件。
- 异常的机主动作优先级：停止操作 → 保留日志 → 机主拔电池 10 秒冷启（若已 install/no-return/卡死等）→ 只读重查状态 → 报告具体错误并等新授权。
