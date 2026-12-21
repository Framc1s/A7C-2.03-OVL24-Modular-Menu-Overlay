# 证据索引与判读边界

> 本页把“证明什么、由谁观察到、不能推出什么”分开。**当前版本为 fix2：机主于 2026-12-21 17:54 +08:00 明确反馈 fix2“现在测试通过了”，这是本包采用的 fix2 实机验收结论。** fix1 为历史：已实际安装，UI 与 1–5 数字徽记由机主 07:40 确认无问题，但物理左右键仍反，整体不是实机 GO。QEMU/主机证据不替代实机；旧版实机成功不代表 fix1 或 fix2。本公开版不含任何图片；原截图、联系表、差异图和实拍图留在未发布工作区，不随 Git 或 ZIP。

## 1. 一页看状态

| 版本 / 断言 | 结论 | 证据与边界 |
|---|---|---|
| **fix2（当前）** | 机主 **2026-12-21 17:54 +08:00** 明确反馈“现在测试通过了” | 本包采用的 fix2 实机验收结论；本次输入没有提供 fix2 的主机 install 回执、部署时间线、照片、日志或逐项目验细节，本页不补写 |
| fix2 的源码/离线证据 | 5 行语义修复（源头常量、bridge 撤销补偿、gateway canonical）；主机真值表 22 checks；QEMU 27/27 checks；公开源码两次重建均匹配 pin | 见 §3、§4、[fix2-truth-table.md](../evidence/fix2-truth-table.md)；这些是离线证据，不能单独称为实机安装回执 |
| 旧版 OVL24 首次实机（历史） | 机主先前直接目验确认首次成功；之后报告左右键方向相反、1–5 数字徽记缺失 | 原照片已因机主版权、Sony 界面元素和环境隐私不足移出公开包；旧版主机当时 60s no-return，后由机主观察闭合，仅旧版有效 |
| fix1 更早一次更新尝试（00:19，历史） | 在 F5 安装前停止；该次 `install=0`、未发送 install、无 no-return 计时 | `f5-*` 快照只记录这次尝试；见 [STATUS.md](STATUS.md) §4.2 |
| fix1 07:27 更新部署（历史） | 机主 07:24 另行授权；通过全部安装前门禁（F5 `hooks=stock / shim=zero`），07:28:22 发出 fix1 **唯一 install**（`install_used=1`）；60.1 s 后 **host no-return**、runner `exit=3`、相机侧当刻 unknown，**无 install 回执** | [STATUS.md](STATUS.md) §4.3；07:27 原始摘要留在未发布工作区，本包仅保留状态摘要与更早快照 |
| fix1 安装与机主目验（07:40，历史） | 机主冷启后确认 fix1 实际安装成功、UI 与 1–5 数字徽记无问题；但 RIGHT 仍返回上一级、LEFT 仍进入下一级；安装由机主观察闭合 | [STATUS.md](STATUS.md) §4.3；没有主机 install 回执，也没有安装后相机侧回读 |
| fix1 整体结论（历史） | **不是实机 GO**：左右键仍反；其单层 bridge 补偿假设被实机否定 | 后来 fix2 定位到共享常量源头并修复；不能把 fix1 的“UI/数字通过”改写为整体通过 |

## 2. 关键固定值与快照

完整 mod/bundle/core/req/guard/pack/旧版 mod 的大小/SHA/FNV 表在 [README.md](../README.md)、[RELEASE_MANIFEST.json](../RELEASE_MANIFEST.json) 与 [SHA256SUMS](../SHA256SUMS) 中。要点：

- **fix2 mod（当前）**：`104760 B`，SHA-256 `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6`，FNV `90e1e169`。
- **fix2 bundle（当前）**：`130396 B`，SHA-256 `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9`，FNV `d0d5f5f3`。
- pack（旧/fix1/fix2 字节相同，未写）：`84032 B`，SHA-256 `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc`，FNV `393ded2c`。
- fix1 mod（历史）：`104772 B`，SHA-256 `89b4c0474bfaa8094aa043d2d64f29f18bc9abcb8a85e648bc646937f4df085e`，FNV `c1856301`。
- fix1 bundle（历史）：`130408 B`，SHA-256 `4f0d985ccf3baac5e835eb7f88fc984868729bc8119995609de78da8acb02941`，FNV `9cc2139b`。
- core/req/guard 与旧版共享：11032 / 1168 / 13436 B，哈希见清单。**本包不分发这些二进制**；哈希只用于识别历史/当前产物与本地构建核对。

### 2.1 新增的 fix2 证据（公开、脱敏）

| 文件 | 内容 | 边界 |
|---|---|---|
| [fix2-source.diff](../evidence/fix2-source.diff) | fix1→fix2 的完整源码文本 diff（4,932 B）：两个头常量、bridge 注释/映射、gateway 条件 | 文本 diff；不含二进制、私有路径或生成的几何表 |
| [fix2-builder.diff](../evidence/fix2-builder.diff) | fix1 builder→fix2 builder 的 diff | 只为可追溯，builder 不在最终产物哈希链中 |
| [fix2-truth-table.md](../evidence/fix2-truth-table.md) | 根因、5 行语义修复、真值表、主机/QEMU/重建摘要 | 说明性汇总；不是安装回执 |
| [fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log) | 本次复跑：fix2 正例 22 checks PASS；还原 fix1 常量的负对照被抓到 | 主机 C 测试，无相机/USB |
| [fix2-keys-truth-table-audit.json](../evidence/fix2-keys-truth-table-audit.json) | QEMU 27 项审计的原始机器可读结果 | QEMU 离线，不是实机 |
| [fix2-other-columns-regression.json](../evidence/fix2-other-columns-regression.json) | 其他 8 类原厂栏目稳定帧与 fix1 同环境基线一致 | QEMU 离线回归 |
| [fix2-qemu-summary.json](../evidence/fix2-qemu-summary.json) | 精简 QEMU 摘要（物理 press、dispatch、depth、gateway、负对照） | QEMU 离线，不是实机 |
| [fix2-mod-audit.json](../evidence/fix2-mod-audit.json) | fix2 交付 mod 的审计：`ok=true`、code/BSS/RLC1 | 对私有交付 mod 的审计；该二进制不随公开包 |
| [fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log) | 本次在工作区外临时副本从公开 fix2 源码重建的脱敏日志 | 临时副本/工具链/生成表/产物均不在发布树 |
| [fix2-rebuild-and-bundle.json](../evidence/fix2-rebuild-and-bundle.json) | fix2 mod/bundle/pack/共享段钉值、两次重建逐字节一致、ABI 测试结果摘要 | 机器可读发布校验摘要 |
| [fix2-public-abi-host-tests.log](../evidence/fix2-public-abi-host-tests.log) | 本次在 WSL/GCC 13.3.0 复跑的 ABI v1.1 主机测试输出 | 明确 SKIP 未随包预编译 `.o` |

### 2.2 保留的 fix1 历史快照

`pack-precheck.json`、`f5-check-smoke.txt`、`f5-stock-gate-stop.txt`、`staged-readback-verify.txt`、`f1-asset-sha-*.txt` 等产自 **00:19 首次尝试或部署前固定 pin 核对**，不是 07:27 第二次部署的原始日志，也不能用来描述 fix2 的安装。07:27 部署的原始证据（如 `ovl24-fix1-20261220/evidence/firstlight-ovl24-fix1-summary.json`、`step-I1-install.txt`、`F5-check-smoke-raw.txt`）留在未发布工作区，本包不附其全量日志；历史摘要见 [STATUS.md](STATUS.md) §4。

| 文本/JSON 快照 | 证明什么 | 文件 |
|---|---|---|
| `static-audit.json` | 原 fix1 静态审计：`ok=true`、56 项、`errors=[]`；发布包未重跑此原脚本 | [static-audit.json](../evidence/static-audit.json) |
| `fix1-preflight.json` | `ok=true`、15 项：旧产物保留、pack 新旧相同、新 mod 结构/重定位、关键未改源一致 | [fix1-preflight.json](../evidence/fix1-preflight.json) |
| `pack-precheck.json` | 00:19 首次尝试的相机侧只读 P0 快照：目标普通文件 `84032/55b4…`，reuse、`write_permitted=false`；其他条目/字体未动。07:27 部署也读取并复用了同一 pin（外部报告） | [pack-precheck.json](../evidence/pack-precheck.json) |
| `f5-check-smoke.txt` / `f5-stock-gate-stop.txt` | **00:19 首次尝试**的 F5 原文 `STATE hooks=v2 v1_build=-1 shim=shim`、`MLV2_RESULT=0 changed=0`；动作 stop、**install not sent**、no cleanup/umount。仅证明那次停止；07:27 部署的 F5 为 `stock / zero` 并通过 | [f5-check-smoke.txt](../evidence/f5-check-smoke.txt)、[f5-stock-gate-stop.txt](../evidence/f5-stock-gate-stop.txt) |
| `staged-readback-verify.txt` | 包内为 00:19 首次尝试的 RAM 四段 size+SHA-256+FNV 全 MATCH（含 fix1 mod）；staging 不等于 install/加载。07:27 部署的外部报告记录同四段同样全 MATCH | [staged-readback-verify.txt](../evidence/staged-readback-verify.txt) |
| `f1-asset-sha-old.txt` / `f1-asset-sha-new.txt` | 00:19 首次尝试的 F1 读到旧 bundle、之后回读新 bundle；staging 缓存更新，不是 install。07:27 部署时 c2.bin 已是 fix1 bundle，未重传 | [old](../evidence/f1-asset-sha-old.txt)、[new](../evidence/f1-asset-sha-new.txt) |
| `fix1-qemu-analysis.json` | fix1 QEMU 物理键 ID/序列、custom 同一性、官方字体旧→新像素带统计、1–5 指标、8/8 非目标回归的数字摘要；不是实机 | [fix1-qemu-analysis.json](../evidence/fix1-qemu-analysis.json) |
| `source-fix1.diff` | fix1 源码 diff 的公开脱敏副本（18,349 B，原 20,549 B）：桥接映射、数字 fallback、字体探测、panel 槽、builder/observer；**原 diff 末尾包含的 63 行官方衍生数字几何表已连同该新文件 hunk 删除**，其余差异未改 | [source-fix1.diff](../evidence/source-fix1.diff) |
| `release-build-ovl24-fix1.log` | **清理前候选**（当时两个本地衍生表还在包内）从源码重建 fix1 mod 的历史日志 | 只作 fix1 历史；fix2 的本次重建见 §7 |

原完整报告、旧版/fix1 全量日志、QEMU 原运行目录、全部截图和实拍原图留在原工作区，不在此公开包。文本证据里的 `/tmp/...` 是相机运行期/一次性构建目录，不是机主个人目录；真实 USB 实例后缀已从文档脱敏移除。

## 3. fix2 根因修复、真值表与证据

### 3.1 根因与 5 行语义改动

固件 2.03 证明物理 **RIGHT 按下 = `0x15010072`**、物理 **LEFT 按下 = `0x15010082`**。fix1 继承的 `ovl15_fullmenu.h` 把两个物理键常量写反，因此共享 `event→ACT` mapper 输出 `ACT_LEFT`（RIGHT 时）/`ACT_RIGHT`（LEFT 时）。fix1 只在 `ovl22_bridge.c` 的 `map_action()` 为 ABI 页面做补偿，`menu_apply()` 覆盖的父级和其他栏目仍反。

fix2（当前源码）：

- `ovl15_fullmenu.h`：`OVL15_KEY_LEFT_PRESS 0x15010082u`、`OVL15_KEY_RIGHT_PRESS 0x15010072u`（2 行）；
- `ovl22_bridge.c` `map_action()`：`ACT_LEFT→PAGE_INPUT_LEFT`、`ACT_RIGHT→PAGE_INPUT_RIGHT`（2 行，撤销 fix1 补偿）；
- gateway：`act->type != ACT_ENTER && act->type != ACT_RIGHT` 才返回，即 RIGHT/ENTER 进入（1 行，恢复 canonical）。

其余为注释/上下文。**不可只换宏而保留 bridge 补偿**（双重交换）。完整 diff 为 [fix2-source.diff](../evidence/fix2-source.diff)；公开源码目录 `source/a7c-menu-overlay/src/ovl24-keys-fix2/` 与 fix2 pin 对应（见 §7 重建）。

### 3.2 主机 C 真值表

[source/a7c-menu-overlay/tests/keys_fix2/test_keys_truth_table_host.c](../source/a7c-menu-overlay/tests/keys_fix2/test_keys_truth_table_host.c) 以物理按下码为唯一输入，包含真实 `menu_model.c`/`menu_grid_data.c`/头文件；[run_host_truth_test.sh](../source/a7c-menu-overlay/tests/keys_fix2/run_host_truth_test.sh) 同时跑正例和仅还原两个常量的负对照。本次输出见 [fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log)：

- fix2：`PASS OVL21 parent context: physical 0x72=RIGHT=expand/deeper, 0x82=LEFT=collapse/back (22 checks)`；
- 负对照：`FAIL physical constant names are still inverted`、`NEGATIVE_CONTROL_CAUGHT rc=1`、`HOST_TRUTH_TEST PASS`。

### 3.3 QEMU 离线记录（fix2）

主场景 `keys_fix2_hub_list`：29 条物理 press 与 29 条命令一一配对、RC=0；`PAGE_DISPATCH in = [4,4,3,3,4,3,3,4,3,3]`，`depth = [2,2,1,0,2,1,0,2,1,0]`；gateway/`PAGE_OPEN` 共 3 次（初始 + 两次重入）；0x72 从未产生 `in=3`、0x82 从未产生 `in=4`，方向反转检查 0；`04-gateway-level2` 帧指纹 `38a0f9c451acde4f` 与 fix1 同状态一致；00–03 帧 raw SHA 与 fix1 official 一致。其他 8 类目用 fix2-custom initrd 与 fix1 同环境基线对比，8/8 稳定帧 raw SHA-256 一致。负对照覆盖 double-swap mapper 与错误 observer 物理码映射。

机器可读：[fix2-keys-truth-table-audit.json](../evidence/fix2-keys-truth-table-audit.json)、[fix2-qemu-summary.json](../evidence/fix2-qemu-summary.json)、[fix2-other-columns-regression.json](../evidence/fix2-other-columns-regression.json)。完整 QEMU 日志/帧图不随包。

## 4. fix1 左右键历史：失败、旧假设与 QEMU 记录

**fix1 的左右键失败是实机结论，已由机主 07:40 反馈确认；当时 fix1 的单层 bridge 补偿假设和 QEMU 预测未在实机成立。** 历史记录如下：

- 此前假设：物理 RIGHT `0x15010072` 经继承映射为 `ACT_LEFT`，物理 LEFT `0x15010082` 经继承映射为 `ACT_RIGHT`；fix1 在 `ovl22_bridge.c` 的 `map_action()` 把继承 `ACT_LEFT→PAGE_INPUT_RIGHT`、`ACT_RIGHT→PAGE_INPUT_LEFT`，gateway 只接受物理 RIGHT 的 `ACT_LEFT` 与 ENTER，不改全局映射/其他栏目；QEMU observer 也改为真实物理键 ID。
- **机主 2026-12-21 07:40 实机反馈**：fix1 仍为 RIGHT 返回上一级、LEFT 进入下一级。该单层交换没有在真机达成预期。
- fix1 在原厂字体环境（`fix1_target_final`）与自定义字体环境（`fix1_target_custom`）的历史 QEMU 记录为：`PAGE_INPUT [4,3,3,4,3,3]`、`depth [2,1,0,2,1,0]`、`PAGE_OPEN [1,2]`；即当时软件中物理 RIGHT 打开 hub、进入 list A，LEFT 回 hub、再回 parent。**这些 QEMU 记录与 07:40 实机相反，只保留为被实机否定的软件历史，不是根因或实机修复证据。**
- 旧 mod 在修正 observer 的只读 QEMU 复现：物理 LEFT 直接 GATEWAY/`PAGE_OPEN`，随后物理 RIGHT 只产生 pop；这是旧版反转的软件记录。
- 后来 fix2 的端到端真值表定位真正根因在共享 `ovl15_fullmenu.h` 常量；fix1 的 bridge 交换只是补偿了 ABI 路径，无法修正 `menu_apply()` 的父级/其他栏目。fix2 同时修正源头、撤销补偿、恢复 gateway；详见 §3。

## 5. fix1 1–5 数字徽记：QEMU 对照证据（历史）

### 5.1 原四路对照的读法（仅文字记录）

- **A** 旧 mod + 自定义字体（历史 QEMU 注入 `A7C2MenuIcons.ttf`）：数字形态正确，是旧 QEMU “看起来通过”的原因。
- **B** 旧 mod + 原厂字体：复现实机问题的错误/溢出字形。
- **C** fix1 + 原厂字体：矢量矩形 fallback，1–5 在各自 27×27 色块内；对应本地生成的 `ovl24_badge_digit_rects.h`。
- **D** fix1 + 自定义字体：保留原 PUA 路径。

四帧均为 QEMU 640×480、1× 原始帧的历史记录；原联系表/单帧/7× 逐数字对照/整帧 diff mask 已因画面包含原厂 UI 且无再分发许可移出公开包。**QEMU 画面不是实机；1–5 与 UI 已由机主 07:40 实机目验确认无问题（fix1 历史），fix2 未改这些实现。**

### 5.2 量化结果（来自 [fix1-qemu-analysis.json](../evidence/fix1-qemu-analysis.json)）

- **自定义字体路径不变**：old custom vs fix1 custom 的 00-main / 01-native-menu / 02-mods-off / 03-on-final 全帧像素 diff=0，raw SHA-256 相同；fix1 custom 03-on 最终帧与旧 custom `5fbd0f97…` 相同。
- **同环境原厂字体 old→new**：整帧 changed pixels **1975**，全部落在 5 个数字带（x63..93；y 起点 59/112/165/218/271，高度至 40）；**数字带外 changed pixels = 0**。000–02 帧不变。
- 每个数字 band 内 changed pixels：1→496、2→334、3→354、4→429、5→362（含旧错误字形溢出的像素）。数字 core（coverage≥0.5）IoU@0.5：1→1.000、2→0.975、3→0.942、4→0.957、5→0.934；质心 Δ 最大 0.45px（数字 5，y）。矢量是清晰硬核心，不是注入 TTF 的灰阶抗锯齿复制；custom 字体环境保留原 PUA 灰阶。
- 跨字体基线差异：old custom vs old official 在数字带外已有 19 个 row-icon 抗锯齿边像素差异，属于两字体本身，不能归因于修复；fix1 official vs custom 仍是同 19 个。
- 6–7 仅生成几何，不在 1–5 实机/视觉结论内。

## 6. 非目标回归、生命周期与构建边界（历史 + fix2 回归）

- fix1 时 旧 mod vs fix1 custom、同一修正物理键 observer 的 8 类原厂栏目长序列：8/8 类别最终稳定帧 raw SHA-256 完全相同；无 GATEWAY / PAGE_OPEN 泄漏，未进入目标页。部分早期动画相位因拍摄节奏略异，但每个旧最终帧在新运行中都有字节相同帧。
- fix1 preflight 核对 `ovl15_fullmenu_mod.c`、`ovl15_fullmenu.h`、`ovl22_backend.c`、`ovl21_native.c`、`menu_model.c` 与旧版字节相同。fix1 修改 `ovl22_bridge.c` 映射/gateway、`overlay_widget_fullmenu.c/.h` 的只读字体探测/数字 fallback/panel 槽，并使用本地生成的 `ovl24_badge_digit_rects.h`。fix2 只改 `ovl15_fullmenu.h` 两行常量与 `ovl22_bridge.c` 映射/gateway 语义（详见 diff）。
- QEMU 历史还覆盖 PLAY/S1/UP/OFF、10 次 ON/OFF、fail-closed 等；重点为左右键、1–5、非目标回归与 custom 零 diff。完整矩阵日志不在包内。
- fix2 的其他栏目回归（QEMU）：8/8 类目稳定帧与 fix1 同环境基线一致；fix2 的渲染源码未改。**这些是离线软件证据。**
- 实机：fix1 历史为已安装、UI/1–5 通过、左右键失败；fix2 当前为机主 17:54 确认“现在测试通过了”。未验收/未扩大声明：`PROGRESS_RESULT`、`ADJUST_FULLSCREEN` 视觉、触控、真实字体抗锯齿阈值、Q11 动态上下 chevron、跨架构/跨编译器旧对象兼容、完全无法启动的相机恢复；本次也未获得 fix2 逐项目验清单，不据总体反馈扩写。
- 最终公开版移除了两个官方衍生几何头（`ovl15_icon_masks.h`、`ovl24_badge_digit_rects.h`）；用户可按 [BUILD_AND_TEST.md](BUILD_AND_TEST.md) §5 从自己的合法输入本地生成。因此公开树不是开箱可直接构建 mod 的完整输入集合；本地补齐后可从公开 fix2 源码重建。生成表/图像/产物不进入 ZIP。

## 7. 发布包自身验证（与历史实机证据分开）

| 检查 | 结果/位置 |
|---|---|
| 发布清单/SHA256SUMS/链接/隐私/禁用文件/图片元数据/ZIP 一致性 | 由 [tools/verify_release.py](../tools/verify_release.py) 与外部 ZIP 审核脚本执行；最终输出、计数、SHA256 和结论见 [RELEASE_AUDIT.md](../RELEASE_AUDIT.md) |
| fix2 从公开源码重建（工作区外临时副本） | 两次 ARM GCC 重建逐字节一致、均 `104760 B / 2210e24a…c189b6`；audit `ok=true, errors=[]`、code 104224、BSS 491520、禁用重定位 0；见 [fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log)、[fix2-rebuild-and-bundle.json](../evidence/fix2-rebuild-and-bundle.json) |
| fix2 mod 审计 | [fix2-mod-audit.json](../evidence/fix2-mod-audit.json)：`ok=true`、code 104224、BSS 491520、code+BSS 595744、RLC1 2/88 |
| fix2 bundle pin | 在私有 fix2 输入中按布局串联核对为 `130396 B / b0154d00…aa82a9`；未把二进制带入公开树 |
| fix2 host 真值表 | 22 checks PASS，负对照被抓到；[fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log) |
| ABI host 测试（fix2 整理后复跑） | WSL Ubuntu 24.04 / GCC 13.3.0：`mock-a`、`mock-b` 各 `PASS (968 checks)`；归一化 A/B identical、A/A byte-identical；旧源码重编 legacy PASS、trace 与 v1.0 baseline byte-identical；strict 拒绝旧式样 PASS；4 个预编译 `.o` 未随包，明确 SKIP。见 [fix2-public-abi-host-tests.log](../evidence/fix2-public-abi-host-tests.log) |
| fix1 历史构建日志 | [release-build-ovl24-fix1.log](../evidence/release-build-ovl24-fix1.log) 为清理前 fix1 历史；与 fix2 的本次重建分开 |

**本页不是法律意见。当前 fix2 实机状态依据机主 17:54 的明确反馈；fix1 历史失败与 no-return 边界保留。本公开包不构成任何部署授权。**
