# OVL24-fix2 故障停止矩阵与排查

先记住：**任何失败或未知状态都停止，不在同一冷会话重跑、不补 install、不自动改驱动、不自动清理。** 先读 `runs\session-<时间>\ovl24-console.out`、`ovl24-console.err`、`phase.json`、`events.jsonl`、`firstlight-ovl24-fix2-summary.json`、`FAIL-*` 与 `host-guard-result.json`，再决定是否把外部环境/驱动问题交给机主手工处理。发现异常照片/屏幕可只读记录，不改相机配置。

## 1. 先看退出码与宿主状态

| 退出码/字段 | 含义 | 立即动作 |
|---|---|---|
| `0` / `host_result=returned` | host 流程正常返回（是否实机通过仍未定） | 不自动按键；只读 `--postrun-pnp`，把相机交给机主按 [ACCEPTANCE.md](ACCEPTANCE.md) |
| `3` | 安全停止：F5 stock 门、pack 检查/回读、no-return、其他已捕捉门禁等 | 读 summary 定位；保留现场；**不重试**；看 `install_used` |
| `install_host_result=no-return` / `verdict=host-no-return-owner-battery-cold-restart` | 60 秒没收到 install 返回，已用 1 次 | 停止；**机主拔电池 10 秒冷启**；不补 install；只由机主冷启后目验 |
| `4`（常见）或 `1`/`2` | 会话/前置/运行异常中止；以 summary/console 为准 | 停止；记录具体错误；不重跑；可能已写 staging 但未必 install，报告 `install_used` |
| wrapper `124` | 480 秒外层硬超时，host Python 被终止 | 不知道相机处于何处；按异常/no-return 纪律停手，机主拔电池，不重试、不补 install、不自行清理 |
| wrapper `125` | wrapper 没读到子进程退出码 | 查 `runs\session-…` 的 exit/summary，按实际 `install_used` 报告；不要重跑 |

`preflight.py` 返回 `0` 通过、`2` 失败。`verify_sha256sums.py` 返回非零时不要改哈希来过门，重新从完整 ZIP 解压/获取正确文件。

## 2. 离线/preflight 失败

| 现象 | 原因/判据 | 处置 |
|---|---|---|
| `Python must be 64-bit 3.11/3.12/3.13` | 当前解释器不支持 | 用外部准备的 Python 3.11–3.13 x64；设置 `OVL24_PYTHON` |
| `missing Python packages: …` | venv 未装 requirements | 由公司环境准备 `pip install -r requirements.lock`；不手改 preflight 跳过依赖 |
| `OVL24_PMCA_ROOT is not set` / PMCA root check failed | 外部 PMCA 路径缺失/接口文件不对 | 设置正确复核 checkout；不把未知上游当输入 |
| `libusb backend unavailable` | pyusb/libusb-package 未装或 DLL 不可加载 | 核对锁定依赖；不要用换驱动绕过 backend；NoBackendError 是 host 问题 |
| `USB/camera/driver were NOT inspected` 出现在 offline 日志 | 正常：offline 本来不碰 USB | 要实际部署门请显式运行 `--live-pnp`，不是 offline 错误 |
| `PnP probe could not run` / `Get-PnpDevice` 错误 | 不是 Windows/PowerShell 不可用、执行策略或权限问题 | 在 Windows PowerShell 5.1+ 里确认只读 PnP 可用；不要把 live 门降级成 offline |
| `manifest_pins_exact` 失败或 `SHA256SUMS` 错 | 解压不完整/文件被改/混入 fix1 | 重新解压；不要通过改 manifest 或 `SHA256SUMS` 绕过 |
| `not listed` / 多余文件 | 在仓库里产生了额外运行日志/缓存 | 部署前保持 repo 干净；运行日志应在 `runs/`（被忽略/运行态）；按完整性报告处理，别删原始证据来隐瞒 |
| lock present / host ready state present | 有并发 runner、上次失败遗留锁或 host state | 先确认没有活动 runner；读 `runs\locks\USB-BUSY.lock`/`runs\state\root.json`；不要在有 runner 时删。按 [SAFETY.md](SAFETY.md) 的并发/失败纪律处理 |

## 3. cold 0D29 / 0336 / 驱动类

| 现象 | 原因/判据 | 处置 |
|---|---|---|
| `online 0D29 count is 0` | 相机没开机、线/口、不是海量存储、物理 OFF 或只有 WPD/其他 PID | 由机主确认相机开机、USB 海量存储、数据线；看只读 PnP；不要把物理 OFF 当 cold |
| `online 0336 count is 1` 或日志 `found hot 0x0336` | 已处于服务态，不是 cold | **不热认证**；停止；机主拔电池 10 秒冷启再检查 cold 0D29 |
| 只出现 0D2B/0994/0D28 或 PID 不在 0D29 | 不是 USB 海量存储 cold 入口 | 停止；机主手动设为 USB 海量存储/重连后再只读查；不改其他设置 |
| 0D29 `Status=Problem`, `Problem=28`, Class/Service 空 | 驱动未绑定/错绑 | 只由机主手动准备 libusb-win32；Agent 不改驱动；不要走 runner |
| 0D29 Service 不是 libusb0 或 Class 不是 `libusb-win32 devices` | 选成了 WinUSB/libusbK/其他驱动 | 停；由机主按 0D29 的 Zadig/专用驱动步骤修复；不要删正常包或用 `/force` |
| FriendlyName 不是 `ILCE-7C` | 型号/驱动名称可能不对 | 停；核对是否 A7C、选对设备；不要对错误设备写入 |
| 0336 没出现 / `service authentication failed` / `0x0336 never appeared` | 初次切换后 0336 未绑定或健康检查未过 | 停止（install 未发）；机主在 0336 在线时用 Zadig 只选 `054C:0336` → `libusb-win32`，或用专用 `Sony_USB_Device.inf` 手动安装；随后拔电池 10 秒冷启，重新 cold 0D29 + 新授权 |
| `--postrun-pnp` FAIL（0336 问题、service 空、Problem 28） | 在线 0336 未正确绑定或状态未到服务态 | 不要把“libusb0 服务存在/旧 phantom 正常”当通过；只按机主手动驱动恢复，完成后冷启，再从头一轮 |
| `StopSenser` 相关/需要清理 | 不允许 | 不要发 StopSenser；不要自行回退；保持现场，机主拔电池 10 秒冷启 |

## 4. staging / F5 / pack 门

| 现象 | 判据 | 处置 |
|---|---|---|
| `replay incomplete/failed` 或 rc 非 0 | 23 步未全过 / `BASES_OK` 非 1 | 停；不换 guard、不写 pack、不 install；保留输出 |
| staged readback mismatch | 四段任一 size/SHA/FNV 不符 | 停；不替换正常文件碰运气；记录哪段不符；不 install |
| `F5-stock-gate-stop.txt` / `f5_stock_gate ok=false` / `is_stock_zero=false` | 非精确 `stock/v1_build=-1/zero/MLV2_RESULT=0/changed=0`；常见是旧运行态仍加载 | 仅 exit 3 安全停止；不清理/umount/install；保留现场。需新授权与机主处理（通常拔电池 10 秒冷启后重查）；若冷启后仍非 stock，停止上报，别循环重试或清场 |
| `update-replace-exact-old` 的 recheck 不匹配 | 旧 pack 已变/类型不对/未知 | 不写、不删；停止；上报当前 size+SHA，禁止通配/目录删除 |
| `pack-precheck-stop` / `conflict-or-bad-target-no-write` | 目标不是允许的精确旧/新 pin，或 `/tmp/images`/挂载不对 | 停；install 未发；不把目标改名/删除；由机主决定是否人工恢复 |
| `pack-readback` mismatch / `other_entries_unchanged` 非 True | 相机回读不精确或无法确认其他条目未变 | 停；即使 part 上传成功也不 install；保留现场；不自动回退 |
| `watchdog gate FAIL` / 心跳不推进 | 看门狗没起来/持久写失败 | 停；不 install；保留日志；不绕过 |
| I0 回读非 0 | 旧日志未清/通道问题 | 停；不 install；不要用旧日志冒充；记录原文 |

## 5. 安装后 / no-return / 主机外层超时

| 现象 | 判据 | 处置 |
|---|---|---|
| 60 秒 no-return | `install_used=1`, `install.host_result=no-return`, `verdict=host-no-return-owner-battery-cold-restart` | 按 [SAFETY.md](SAFETY.md)：停手；机主拔电池 10 秒冷启；不补 install、不重跑、不清理；冷启后只人工目验 |
| no-return 但 flash 日志看似 changed=1 | `fresh_flash_log_completed_hint=true` 仅证据 | 仍 exit 3 安全停止；不要写成成功/GO；仍按机主 10 秒冷启，再目验 |
| install 返回但 STATE 不是 v2/shim | `install` 结果非成功或 `not-lighted` | 停；不补第二次 install；保存 FAIL/现场；按未知/未通过报告 |
| 黑屏/卡死/异常重启/持续花屏 | 任何一级 | 立即停；不要继续翻转；机主拔电池 10 秒冷启；只读取证 |
| wrapper 480s 硬杀 | host-guard-result `hard_kill_triggered=true` | 视为异常/不确定相机状态；不重跑；按 no-return 同等保守处置并报明 |

## 6. 复测和“看似修好了”

- 相机在 fix1 之前留下的 v2/shim 运行态，或上一次失败留下的 `/tmp_bt`，可能让 F5 stock 门失败；这是门禁在保护，不是要清掉它再试。
- 四段回读/F5/QEMU/主机 PASS 都只是安装前或离线证据。no-return 后的 flash 日志也不替代机主目验。
- 若方向、1–5、UI 或其他栏目不符合 [ACCEPTANCE.md](ACCEPTANCE.md)，**记录实际现象并停止**；不要用另一套按键/重装/清场来“最后试一次”。
- 保留 `runs\session-…` 原始证据；如果把日志发给其他人，先去掉真实 USB 实例后缀、本机用户名/绝对路径、任何 token。

## 7. 取得帮助时最少要报告

1. 使用的是哪个解压目录/资产 hash 复核结果；是否从该 ZIP 干净解压。
2. 失败阶段/事件名、原始错误文本、退出码、`install_used`、`host_result`、`camera_side_result`、`stop_senser_sent=false`。
3. 只读 PnP 的 PID/Status/Problem/Class/Service/FriendlyName 摘要（去掉实例后缀）。
4. 已做过的机主动作（有没有拔电池 10 秒/是否重连）与是否仍在原冷会话。
5. 当前现场保留路径/文件；**不要只贴一句“失败”或只给计划**。
