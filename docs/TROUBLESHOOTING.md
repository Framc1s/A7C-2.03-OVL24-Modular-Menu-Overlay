# 故障排查

> 排查也受安全边界约束：先停止写入，再做只读检查。不要用“再 install 一次/重跑 runner/改驱动/关签名”来试探。完整步骤见 [INSTALL.md](INSTALL.md)。

## 1. 按症状分流

| 症状 | 最可能层次 | 立即动作 |
|---|---|---|
| fix1 **00:19 首次尝试**返回 exit=3，但 `install=0`、`summary.install=null` | 安装前 F5 门禁（**历史**，不是当前） | **不是 no-return、不是安装失败**。那次 F5 读到 `hooks=v2/shim=shim` 非 stock/zero → 立即停；不清理/不绕过/不补 install。后来机主冷启并另行授权，07:27 更新部署已通过 F5 并实际安装 fix1 |
| 唯一 install 后 60 秒无返回（原文 `no data before 60s install deadline`）；fix1 07:27 部署实测 60.1 s、`install_used=1`、runner exit=3 | 主机通道/相机侧 unknown | **host no-return ≠ 安装失败/成功**。停手保留现场：不重试、不补 install、不 `StopSenser`、不删日志、不卸载 `/tmp_bt`、不补清理；仅可只读拉取。旧版与 fix1 后来均由机主观察确认安装成功；fix1 的 UI/1–5 通过但左右键仍反，整体不是实机 GO（历史） |
| **fix2 当前**：机主 2026-12-21 17:54 明确反馈“现在测试通过了” | 当前版本实机验收结论（机主反馈） | 本包只记录该总体反馈；不补写未提供的 fix2 主机 install 回执、部署时间线、照片或逐项目验细节。fix1 失败、旧版回归仍是各自版本的历史 |
| fix1 已安装（07:40 机主确认，历史），UI/1–5 通过，但物理 LEFT/RIGHT 仍反：RIGHT 返回上一级、LEFT 进入下一级 | fix1 的共享映射根因（后由 fix2 定位） | fix2 已修：修正 `ovl15_fullmenu.h` 两个物理键常量、撤销 bridge 反向补偿、恢复 gateway canonical（5 行语义）。不能只换宏而保留 bridge 补偿；不能用旧 QEMU 预测覆盖实机失败；后续新增改动需走离线测试与另行授权 |
| `NoBackendError('No backend available')`、30 秒找不到相机 | 主机 backend（不是相机/驱动） | 停部署；核对主机 `a7c_jiritsu.py` 是否用 `l1.get_backend(find_library=libusb_package.find_library)`，backend 非 None 且未枚举/打开设备；按主机修复流程重新钉哈希。不要改驱动/DLL/装新包绕过 |
| 0D29 auth OK 后 0336 出现，但 Problem 28 / `0xC0000490` / Class 或 Service 空 | 0336 专用 libusb-win32 INF 缺失 | 停；转 [INSTALL.md §3.2](INSTALL.md)；只由机主管理员用专用 `Sony_USB_Device.inf`（DeviceID PID_0336）手动恢复；不要用 `ILCE-7C.inf`，不 `/force`，不删其他 `oem###`，不热认证 |
| 只看到 `0D2B`、`0994`、`0D28` 或在线 0336 | 不在 cold 0D29 入口 | 停止；确认 USB 海量存储且开机、仅 0D29 在线。不要拿物理 OFF 当 cold；不要热认证/`StopSenser`。已在线 0336 → 机主拔电池 10 秒冷启再只读检查 |
| 0D29 的 Service 不是 `libusb0` 或 Class 不是 `libusb-win32 devices` | 驱动绑定/状态 | 停止；这是驱动前置未满足，不是部署问题；由机主按 §3 手动处理；不自动重装已正常驱动 |
| `/version.txt` 不是 `39119_08.2026013101` | 机型/固件不符或状态未知 | 立即停；不升降级固件、不改语言/Backup；不得用其他版本哈希冒充 |
| 四段 staged size/SHA/FNV 任一不符、23 步任一非 0、无 `BASES_OK=1` | 上传/写入/staging 异常 | 不写 pack、不 install、不重试；保留输出与现场并上报 |
| `/tmp/images` 挂载非 nflasha10/vfat/rw，或不是目录；目标不是普通文件 | 持久 pack 前置失败 | STOP；不覆盖、不删目录、不通配。只读记录 mount/目录/类型/哈希后上报 |
| 已有 pack 不是批准旧 pin（大小或 SHA 不符） | 未知旧状态 | STOP；不删除/不重写/不借通配符清理；上报主审 |
| bundle 上传后回读 SHA 不符 | 传输/staging 缓存不一致 | 停止；不继续 23 步、不 install；保留日志。不要静默改 pin 或重写哈希 |
| F5 通过、pack 回读通过，但看门狗未给 `heartbeat advanced` | 看门狗/持久心跳门 | 不 install；停手保留现场，按既有链文档排查；不要跳过门 |
| 黑屏、卡死、无响应、异常重启、持续花屏/撕裂、overlay 不恢复、自动开启、串值/错页、非目标栏目变化 | 相机运行态异常/未知 | 立即停止写入与重复输入；由机主**拔电池 10 秒**再装回冷启；只读取证；不反复试错或用未验证脚本恢复 |
| 进入「模块化页面」后父菜单整块黑掉/布局异常（历史开发回归） | 以前 OVL23 的父菜单清屏缺陷 | 旧版历史问题已由 OVL24 早期修复处理；这不是 fix1 或 fix2 的实机验收依据。新版本按 VISUAL_SPEC 对照；不要自行改状态机/清屏 |
| 后续候选或修改再次出现左右键仍反 | 新回归/映射可能又被交换 | 停手记录实际物理方向、版本/哈希与只读证据，不要用 QEMU 结果覆盖实机；核对物理键码→event→ACT→gateway→bridge→`PAGE_INPUT` 的端到端真值表，特别检查是否只改源头却保留旧 bridge 补偿（双重交换）或 observer 又按旧宏命名；fix1 的 1–5/UI 已由机主确认无问题，不要回退该已通过部分 |

## 2. 只读排查顺序

1. **先看版本/哈希**：本次是旧版、fix1 还是 fix2？mod/bundle/core/req/guard/pack 是否匹配该版本 pin？fix2 为 mod `104760 / 2210e24a…c189b6`、bundle `130396 / b0154d00…aa82a9`、pack 仍 `84032 / 55b4ccba…938fc`；不要把旧版/fix1 哈希当成 fix2。
2. **看结果属于哪一层**：host wrapper/runner 退出码、summary 的 install/exit 字段、相机侧实际回读、机主可见结果分开列出。
3. **看门禁停在哪一步**：PnP cold 0D29 → 0336 驱动/认证 → 版本锁 → 四段回读/23 步/BASES_OK → F5 → pack 预检/回读 → watchdog/I0 → install。哪一步 fail 就停在哪一步，不用后续步骤“补救”。
4. **只读采集**：相关原始输出、hash、PnP/OEM 查询、已有日志；不要写新文件到相机，不补清理。写主机端取证报告也不能掩盖已有失败字段。
5. **物理恢复**：只有机主可拔 USB/拔电池/按按键。异常第一动作是拔电池 10 秒，不是重跑。

## 3. 常见误判

- **“wrapper exit=0 所以成功”**：错。看内层 runner 落盘的 exit/summary；旧版 wrapper 0 但 runner 3/no-return；fix1 00:19 首次尝试 wrapper 0/runner 3 是 F5 stop，07:27 部署 wrapper 0/runner 3 是 60 秒 host no-return（未收到 install 回执，后由机主观察确认安装成功）。
- **“F5 曾 stock/zero，所以现在是”**：错。F5 是安装前值；no-return 后没有安装后回读。
- **“host no-return 就是装坏了/没装上”**：都不成立；当刻相机侧 unknown。旧版与 fix1 后来均由机主观察确认安装成功；fix1 安装成功不等于左右键修复。
- **“QEMU 看数字好了就是实机好了”**：错。软件光栅/原生 ARM 用户态 ≠ 真机屏/GPU/字体/机主目验。
- **“QEMU 看左右键好了就是实机好了”**：错。fix1 的历史 QEMU 曾按当时 observer 记录 RIGHT 进入/LEFT 返回，但 07:40 实机仍反；fix2 的 QEMU 通过也只是离线回归，其实机结论须单独依据机主 17:54 的明确反馈。
- **“旧版实机成功或 fix1 的 UI/1–5 通过就是 fix1 整体 GO”**：错。fix1 已实际安装且 UI/1–5 由机主确认，但左右键仍反，整体不是实机 GO；fix2 则是机主 17:54 反馈“现在测试通过了”。
- **“只看当前一行数字”**：不够；fix1 的 1–5 是由机主逐项目视确认的，fix2 未改这些实现但本次没有逐项细节；后续候选仍需逐项核对不得回退。
- **“修改全局键位或系统字体更快”**：被禁止；会扩大影响范围。fix2 修正的是错误的继承硬件键名常量，不是扩大或重写键位范围。

## 4. 工具/构建常见问题

| 问题 | 处理 |
|---|---|
| 构建脚本缺工具链 | fix2 builder 要求显式 `ARM_GCC=/path/to/arm-linux-gcc`；`ARM_LD/ARM_NM/ARM_OBJDUMP/ARM_READELF` 可覆盖同名工具；脚本不内置任何机器路径 |
| `missing required input` | 确认在 `source/a7c-menu-overlay` 中运行，且未误删 `page_abi`、`work/.../mlv2` 或 `build/include/gnu/stubs-soft.h`；无需网络 |
| 编译报缺 `ovl15_icon_masks.h` / `ovl24_badge_digit_rects.h` | 预期：两张官方衍生几何表不随公开包。按 [BUILD_AND_TEST.md](BUILD_AND_TEST.md) §5 用自有合法本地输入生成到本地 checkout（已被 `.gitignore` 排除），再构建；不得从他人备份下载或上传生成物 |
| 构建日志有 `.text.ovdata` section attribute warning | 历史工具链也出现；不要仅凭 warning 判失败，重点看脚本是否退出 0、禁用重定位硬门、最终 mod SHA 是否匹配下节；若有错误退出即停 |
| ABI 测试 `SKIP frozen precompiled-object link` | 预期：4 个 `.o` 因含构建机路径未随包。968 checks 主体仍运行；不要从网上随便找 `.o` 补进发布包 |
| ABI 测试找不到 C 编译器 | 设 `CC=gcc`/`CC=clang`；本包不附编译器 |
| `PAGE_ABI_OUT` 误指源码/主目录 | 立即停止；脚本会 `rm -rf "$OUT"`。只用新 `mktemp -d` 生成的临时子目录，绝不设为发布目录本身 |
| `gen_badge_digits.py` 报缺 raw/长度错 | 该脚本需要合法自备 raw；包内没有官方 raw。检查 `--raw-dir`、文件名与每个 1458 B；不要下载受限字体/raw 入库 |
| `verify_release.py` 报哈希/缺失 | 文件被编辑/截断/ZIP 解压不全或混入未列文件；重新解压对比外部 sidecar 的 ZIP SHA-256，不要手改清单让错误消失 |

## 5. 恢复边界

本包不提供固件/分区恢复/救砖工具，不能保证修复完全无法启动的相机。历史资料未实测“完全无法启动时 USB 服务模式是否仍可连通”；不要用本包或 QEMU/旧版照片作此保证。恢复由机主/主审按既有资料决定，不新造破坏性试探。
