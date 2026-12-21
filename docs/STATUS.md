# 当前状态、证据分层与历史记录

> 状态截至：**2026-12-21 17:54 +08:00**（机主明确反馈）；发布整理日期 2026-12-21。  
> 结论：**当前版本是 fix2。机主于 2026-12-21 17:54 明确反馈 fix2“现在测试通过了”——这是本包采用的 fix2 实机验收结论。** 本包只整理公开文件；本次更新没有访问相机/USB/驱动，没有部署、没有公开发布。

## 1. 三行结论

1. **fix2 是当前版本，机主已确认实机测试通过。** 依据是机主在 2026-12-21 17:54 +08:00 的明确反馈“现在测试通过了”。本次输入没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节，因此本页不补写这些内容，也不把“测试通过”扩写成未提供的逐项清单。
2. **fix2 修复的是共享 event→ACT 映射反向的根因。** 共 **5 行语义改动**：`ovl15_fullmenu.h` 的两个物理键常量、`ovl22_bridge.c` `map_action()` 的两条方向映射、gateway 的一处条件。fix1 只在 bridge 做补偿，所以父级/其他原厂栏目仍消费反转的 ACT；fix2 同时修源头、撤销补偿、恢复 gateway canonical。完整差异见 [evidence/fix2-source.diff](../evidence/fix2-source.diff)，真值表与离线测试见 [evidence/fix2-truth-table.md](../evidence/fix2-truth-table.md)。
3. **fix1 与旧版都是历史，不能混用结论。** fix1 曾实际安装，UI 与 1–5 数字徽记由机主 07:40 目验通过，但物理左右键仍反（RIGHT 返回上一级、LEFT 进入下一级），fix1 整体不是实机 GO。fix2 的当前实机结论不替 fix1 改历史，fix1 的 no-return 与无 install 回执边界也仍然成立。

## 2. 版本状态表

| 版本 | 实机状态 | 证据边界 |
|---|---|---|
| **fix2（当前）** | 机主 **2026-12-21 17:54** 明确反馈“现在测试通过了” | 本包采用的 fix2 实机验收结论；未提供的主机回执、时间线、照片、日志或分项细节不补写 |
| **fix1（历史）** | 已实际安装；机主 07:40 确认 UI 与 1–5 数字徽记无问题；物理 RIGHT 仍返回上一级、LEFT 仍进入下一级；fix1 整体不是实机 GO | 07:27 更新部署在通过安装前门禁后发出唯一一次 install，60.1 s 后 host no-return，**未收到主机 install 回执**；安装成功由机主冷启后目验闭合 |
| 更早的 fix1 00:19 尝试（历史） | 在 F5 安装前门禁停止，`install_used=0`、未发送 install、无 no-return 计时 | 只说明该次尝试；不能用来描述 07:27 部署或当前 fix2 |
| 旧版 OVL24（历史） | 机主此前首次目测成功；随后报告左右键反转、二级 1–5 数字徽记缺失 | 仅对旧版 `103620 B / 43d7c54c…af658` 有效；原照片未随公开发布包 |

## 3. fix2：根因、5 行语义修复与固定值

### 3.1 根因与修复

固件 2.03 的 `libObj.so` `KEY_TACT` 名表与 `viewUnified2.so` 硬件 remap 表给出：

| 物理键 | 固件按下码 |
|---|---|
| **RIGHT** | `0x15010072` |
| **LEFT** | `0x15010082` |

fix1 继承的 `ovl15_fullmenu.h` 把 `OVL15_KEY_LEFT_PRESS`/`OVL15_KEY_RIGHT_PRESS` 两个常量值写反，导致共享 `event→ACT` mapper 输出反义；fix1 又在 `ovl22_bridge.c` 的 `map_action()` 仅对 ABI 页面路径做了补偿。因此 `menu_apply()` 覆盖的「我的菜单」父级、gateway 前父层、离开 ABI 后以及其他原厂栏目仍消费反向的 ACT。fix2：

1. 修正源头两个常量（2 行）：`LEFT=0x15010082`、`RIGHT=0x15010072`；
2. `map_action()` 恢复 canonical（2 行）：`ACT_LEFT→PAGE_INPUT_LEFT`、`ACT_RIGHT→PAGE_INPUT_RIGHT`；
3. gateway 进入条件恢复 `ACT_ENTER` 或 `ACT_RIGHT`（1 行）。

**不能只还原宏而保留 fix1 的 bridge 补偿**：那会把已校正的 ACT 再交换一次，形成双重交换。fix2 源码同时完成三处，故 `menu_apply()`、bridge 与 gateway 消费同一套 canonical ACT。`ovl15_fullmenu_mod.c` 的 mapper 分支本身未改；UI、字体、数字/图标实现、ABI 核心、页面、`ovl22_backend.c`、`ovl21_native.c`、`menu_model.c` 未改；pack 字节不变。

### 3.2 当前钉值

| 对象 | 字节 | SHA-256 | FNV-1a-32 |
|---|---:|---|---|
| **fix2 mod** | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` | `90e1e169` |
| **fix2 bundle** | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` | `d0d5f5f3` |
| pack（旧/fix1/fix2 相同，未写） | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` | `393ded2c` |
| core（复用） | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` | `01dfa030` |
| req（复用） | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` | `12e386f8` |
| guard（复用） | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` | `87d13be7` |
| fix1 mod（历史） | 104772 | `89b4c0474bfaa8094aa043d2d64f29f18bc9abcb8a85e648bc646937f4df085e` | `c1856301` |
| fix1 bundle（历史） | 130408 | `4f0d985ccf3baac5e835eb7f88fc984868729bc8119995609de78da8acb02941` | `9cc2139b` |
| 旧版 mod（历史） | 103620 | `43d7c54c21572565c1b5ec4d2cf4d035bcb11672174956b32c65e31fa91af658` | `908c31c0` |

bundle 布局为 `core(0,11032) || req(11032,1168) || guard(12200,13436) || mod(25636,104760)`。**这些二进制不随公开包分发**；哈希仅用于识别与核对。

### 3.3 fix2 离线证据摘要（不等于实机，但支撑根因修复）

| 检查 | 结果 |
|---|---|
| 主机 C 真值表（真实 `menu_model.c`/真实头，物理码输入） | fix2：`PASS OVL21 parent context ... (22 checks)`；负对照还原 fix1 常量后 `FAIL physical constant names are still inverted`、`NEGATIVE_CONTROL_CAUGHT rc=1`；本次实跑见 [fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log) |
| QEMU 主场景 `keys_fix2_hub_list` | RC=0；27/27 checks；29 条物理 press 与 29 条命令配对；`PAGE_DISPATCH in=[4,4,3,3,4,3,3,4,3,3]`、`depth=[2,2,1,0,2,1,0,2,1,0]`；gateway 3 次；方向反转 0；负对照 double-swap/错误 observer 被抓到 |
| QEMU 渲染/其他栏目回归 | 00–03 raw SHA 与 fix1 official 相同；`04-gateway-level2` 指纹 `38a0f9c451acde4f` 与 fix1 同状态一致；8/8 其他栏目稳定帧 SHA 与 fix1 同环境基线一致；源码渲染部分未改 |
| 从公开 fix2 源码重建（工作区外临时副本） | 两次 ARM GCC 重建逐字节一致：`104760 B / 2210e24a…c189b6 / FNV 90e1e169`；audit `ok=true, errors=[]`；code 104224、BSS 491520、code+BSS 595744 < 614400；RLC1 nlib=2,nrel=88；禁用重定位 0。见 [fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log)、[fix2-rebuild-and-bundle.json](../evidence/fix2-rebuild-and-bundle.json) |
| bundle pin 核对 | 在内存中按上述布局串联 core/req/guard/fix2 mod 得到 `130396 B / b0154d00…aa82a9`，与 fix2 pin 相同；pack 仍 `84032 B / 55b4ccba…938fc`。副本与二进制未进入公开树 |
| ABI v1.1 主机测试（fix2 发布整理后复跑） | `mock-a`、`mock-b` 各 `PASS (968 checks)`；A/B 归一化一致、A 重跑逐字节一致；旧源码重编 legacy PASS 且 trace 与 v1.0 基线逐字节一致；strict 反例 PASS；4 个预编译 `.o` 未随包，明确 SKIP。见 [fix2-public-abi-host-tests.log](../evidence/fix2-public-abi-host-tests.log) |

fix2 的 QEMU/主机证据是**离线软件证据**；fix2 的实机结论来自机主 17:54 的反馈。二者层次不同。`PROGRESS_RESULT`、`ADJUST_FULLSCREEN` 的视觉与触控仍未验收；本次未提供 fix2 逐项目验细节，故不宣称这些项。

## 4. 历史：fix1 的失败与两次更新部署

以下都是 **fix1 历史事实**，不因 fix2 通过而改写，也不用于描述 fix2 的部署。

### 4.1 fix1 的两个回归实际结果（07:40 机主反馈）

| 回归 | fix1 的处理 | fix1 的实际结果 |
|---|---|---|
| 左右键与机主预期相反 | 仅在 `ovl22_bridge.c` 的 `map_action()` 互换继承 `ACT_LEFT`/`ACT_RIGHT`，并改 QEMU observer 的物理键命名；未修共享 `ovl15_fullmenu.h` 常量 | **失败**：机主 07:40 反馈物理 RIGHT 仍返回上一级、LEFT 仍进入下一级。该单层补偿假设未在实机成立；后来的 fix2 根因定位到源头常量 |
| 二级菜单 1–5 数字徽记缺失/错字形 | 只读探测 `FONT_ICONS`；仅精确 size+SHA 匹配自定义字体时走原 PUA，否则在既有 27×27 徽记内画矢量核心 | **通过**：机主 07:40 确认 UI 与 1–5 数字徽记无问题；fix2 未改这些实现 |

fix1 的公开历史 diff 保留在 [evidence/source-fix1.diff](../evidence/source-fix1.diff)（脱敏副本 18,349 B；原 20,549 B 中官方衍生数字几何表的整个新增文件 hunk 已移除，其余差异未改）；fix1 QEMU 数字见 [fix1-qemu-analysis.json](../evidence/fix1-qemu-analysis.json)，fix1 主机静态审计见 [static-audit.json](../evidence/static-audit.json)。fix1 的 QEMU 左右键记录与 07:40 实机相反，保留为被实机否定的软件记录，不能当根因或实机通过证据。

### 4.2 fix1 更早的 00:19 首次尝试（历史，已被后续部署取代）

调用时刻 2026-12-21 00:19:35 +08:00；wrapper 退出码 0，内层 runner `exit=3`，耗时 15.9 秒，hard-kill 未触发。该次通过 cold 0D29、版本锁、P0 pack 只读复用、F1 bundle 校验、F2 RAM `/tmp_bt` 重建/四段回读后，在 **F5 安装前硬门**读到：

```text
STATE hooks=v2 v1_build=-1 shim=shim
MLV2_RESULT=0 changed=0
```

因不满足安装前 `hooks=stock, shim=zero`，按硬门禁 `stop_no_cleanup_no_install` 停止：`install_used=0`、`install=not sent`、`install=null`；**没有执行 P8 install，也没有 60 秒 no-return 计时**。该次停点原文保留在 [evidence/f5-stock-gate-stop.txt](../evidence/f5-stock-gate-stop.txt)、[evidence/f5-check-smoke.txt](../evidence/f5-check-smoke.txt) 等快照中。之后机主按纪律冷启，并在 07:24 另行明确授权了新的更新部署。

### 4.3 fix1 的 07:27 更新部署（历史，唯一一次 fix1 install）

- 机主 07:24 另行明确授权新的 fix1 更新部署。07:27:52 PnP 见唯一 cold `054C:0D29`、无在线 `0336`、无锁/无竞争；07:27:57.532 调用既有入口一次；07:27:59.490 guard 启动。
- 安装前门禁通过：版本锁双读 `39119_08.2026013101`；P0 pack 为 `84032 B / 55b4ccba…938fc`，`update-verify-reuse-unchanged`、`write_permitted=false`，未写 pack；`/tmp/jiritsu/c2.bin` 已是 fix1 bundle `130408 B / 4f0d985c…b02941`；23 步回放 `rc=[0×23]`、`BASES_OK=1`；四段回读全部 MATCH（fix1 mod `104772/89b4c047…/c1856301`）；F5 原文 `STATE hooks=stock v1_build=-1 shim=zero`、`MLV2_RESULT=0 changed=0` 通过；看门狗门与日志预清通过。
- 07:28:22 发出 fix1 **唯一一次 install**（`install_used=1`、attempt=1、cap=1）。等待实测 **60.1 s**（预算 60.0 s）后 `OSError: read(12): no data before 60s install deadline (last=GenericUsbException())`；runner `exit=3`、外层 wrapper `exit=0`；`install.verdict=host-no-return-camera-side-unknown`。
- **没有取得 `INSTALL_RC`、安装后 `BASES_OK`、`POST_CHECK_RC`、安装日志或安装后回读**；通道 dead，失败分支只读拉取 attempted=29、got=0；`stop_senser_sent=false`。`lightup-final.json` 中的 `state_hooks=stock / shim=zero` 是安装前 F5 基线字段，不是安装后状态。
- 机主冷启后，于 **07:40** 明确确认 fix1 实际安装成功、UI 与 1–5 数字徽记目验无问题，同时报告物理 RIGHT 返回上一级、LEFT 进入下一级。因此 fix1 的历史状态是“**已安装、UI/1–5 通过、左右键失败、整体不是实机 GO**”；安装成功由机主实际观察闭合，不是主机收到回执。

## 5. 不能写成什么

| 不能写 | 正确表述 |
|---|---|
| “fix2 的主机 install 回执 / 安装时间 / 逐项复验清单” | 本次输入没有这些内容；只写机主 17:54 的“现在测试通过了”及本包实际保留的离线证据，不补写 |
| “fix2 所有功能/视觉项逐项通过” | 机主给出的总体结论是“测试通过”；本包没有提供逐项细节，`PROGRESS_RESULT`/`ADJUST_FULLSCREEN` 视觉、触控、Q11 动态规则等不作扩大声称 |
| “fix1 未安装 / install=0 / 唯一部署止于 F5” | 那是 00:19 首次尝试的历史；07:27 更新部署通过门禁后已发出唯一 install（`install_used=1`，60.1 s host no-return），机主冷启后 07:40 确认 fix1 已实际安装 |
| “主机收到 fix1 install 回执 / 主机确认安装成功” | 主机只记录 host no-return、runner exit=3、相机侧 unknown；安装成功由机主冷启后的实际观察闭合 |
| “fix1 实机 GO / fix1 已修复 / 全部验收通过” | fix1 已安装，机主确认 UI 与 1–5 数字徽记无问题；但左右键仍反，fix1 整体不是实机 GO |
| “fix1 左右键已修复 / QEMU 已证明” | QEMU 只是软件回归记录，07:40 实机仍反；根因随后由 fix2 源码定位到共享常量，fix2 的通过是另一个版本的机主反馈 |
| “host no-return 就说明安装失败” | host no-return 只说明主机没收到回执；当刻相机侧 unknown；旧版和 fix1 后来由机主观察单独确认安装 |
| “QEMU/主机通过就是实机通过” | 软件证据不能替代机主实机反馈；fix2 的实机结论明确来自机主 17:54 的反馈，fix1 的 UI/1–5 由机主确认但左右键被实机否定 |
| “旧版成功就是后续版本成功” | 旧版有左右键反转与数字缺失两个回归；各版本分别按自己的机主反馈和哈希认定 |
| “F5 通过后所以现在还是 stock/zero” | F5 是安装前门禁；fix1 07:27 的 F5 确曾为 stock/zero，但 no-return 后没有安装后回读，不能当安装后状态 |

## 6. 尚待后续确认或另行决定（不阻塞当前公开整理）

- [x] fix1 已实际安装（机主冷启后于 2026-12-21 07:40 确认）——历史。
- [x] fix1 的 UI 与 1–5 数字徽记由机主目验通过（同上）——历史。
- [x] fix1 左右键失败已由后续 fix2 根因修复处理：共享常量修正、bridge 补偿撤销、gateway 恢复 canonical——源码与离线证据见本页 §3。
- [x] **fix2 实机测试由机主 2026-12-21 17:54 明确确认“现在测试通过了”**。
- [ ] fix2 的具体安装/逐项复验细节：本次输入未提供，保留为未知；如机主日后提供可另行归档，不在此处推测补写。
- [ ] 更宽松/商业许可、恢复任何已移除的图片/几何表/上游组件：需权利人许可或机主明确决定并重新审查（见 [NOTICE.md](../NOTICE.md)）。
- [ ] 后续任何版本变更、部署或卸载：由机主/主审另行决定；本公开包不含部署工具，也不构成部署授权。
