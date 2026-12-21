# fix2 根因、真值表与离线验证摘要

> 当前版本为 **fix2**。机主于 **2026-12-21 17:54 +08:00** 明确反馈 fix2“现在测试通过了”；这是本包采用的 fix2 实机验收结论。本页其余内容是**主机/QEMU 离线证据**，不是实机安装回执或逐项验收日志；本次输入没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节，本包不补写。

## 1. 根因与 5 行语义修复

fix1 已安装，UI 与 1–5 数字徽记由机主确认通过，但物理左右键仍反。fix2 的根因修复如下（完整差异见 [fix2-source.diff](fix2-source.diff)，4,932 B）：

1. 固件 2.03 证明物理 **RIGHT 按下 = `0x15010072`**、物理 **LEFT 按下 = `0x15010082`**。
2. fix1 继承的 `ovl15_fullmenu.h` 把这两个常量名/值写反，共享的 **event→ACT** mapper 因此把物理 RIGHT 变成 `ACT_LEFT`、物理 LEFT 变成 `ACT_RIGHT`。
3. fix1 只在 `ovl22_bridge.c` 的 `map_action()` 对 ABI 页面路径做反向补偿；`menu_apply()`（父级/其他原厂栏目、离开 ABI 后等）仍消费反转的 ACT。
4. fix2 把源头常量恢复，撤销 bridge 补偿，并把 gateway 的条件恢复为 canonical ACT。**语义改动合计 5 行**；其余为注释/上下文。不能只还原宏而保留 fix1 的 bridge 补偿，否则会形成双重交换。

| 位置 | fix1（历史） | fix2（当前） | 语义行数 |
|---|---|---|---:|
| `ovl15_fullmenu.h` 物理键常量 | `LEFT=0x15010072` / `RIGHT=0x15010082` | `LEFT=0x15010082` / `RIGHT=0x15010072` | 2 |
| `ovl22_bridge.c` `map_action()` | `ACT_LEFT→PAGE_INPUT_RIGHT` / `ACT_RIGHT→PAGE_INPUT_LEFT` | `ACT_LEFT→PAGE_INPUT_LEFT` / `ACT_RIGHT→PAGE_INPUT_RIGHT` | 2 |
| `ovl22_bridge.c` gateway 条件 | 接受 `ACT_LEFT`（或 ENTER） | 接受 `ACT_RIGHT`（或 ENTER） | 1 |

## 2. 物理键真值表（fix2）

| 物理按键 | 固件按下码 | fix2 event→ACT | 父级/其他原厂栏目 `menu_apply()` | bridge/ABI |
|---|---|---|---|---|
| RIGHT | `0x15010072` | `ACT_RIGHT` | 展开/进入/更深 | `PAGE_INPUT_RIGHT` |
| LEFT | `0x15010082` | `ACT_LEFT` | 折叠/返回 | `PAGE_INPUT_LEFT` |
| ENTER | `0x15010042` | `ACT_ENTER` | 确认/也可打开 gateway 的 hub | confirm |

- ABI hub（depth1）：RIGHT push list A；LEFT `page_core_return_to_native` 退出 ABI。
- ABI list A（depth2）：RIGHT 叶子 `ITEM_ACTIVATED`；LEFT pop 回 hub。
- gateway（父层进入模块页）：RIGHT 或 ENTER 打开 hub；LEFT 返回/折叠，不打开 hub。

## 3. 主机 C 真值表（真实 `menu_model.c` / 真实头文件）

在发布目录根运行（需要 bash + C 编译器 + python3，无相机/USB）：

```bash
bash source/a7c-menu-overlay/tests/keys_fix2/run_host_truth_test.sh
```

唯一输入是物理按下码；正例直接包含 fix2 的 `menu_model.c`、`menu_grid_data.c` 与 `ovl15_fullmenu.h`。本次实际输出见 [fix2-host-truth-test.log](fix2-host-truth-test.log)：

```text
=== fix2 positive control ===
OVL15_KEY_RIGHT_PRESS=0x15010072 OVL15_KEY_LEFT_PRESS=0x15010082
PASS OVL21 parent context: physical 0x72=RIGHT=expand/deeper, 0x82=LEFT=collapse/back (22 checks)
OVL15_KEY_RIGHT_PRESS=0x15010082 OVL15_KEY_LEFT_PRESS=0x15010072
FAIL physical constant names are still inverted
NEGATIVE_CONTROL_CAUGHT rc=1
HOST_TRUTH_TEST PASS
```

负对照只在一份临时头文件副本中把两个方向常量还原为 fix1 的方向；同一测试立即失败，证明它确实能抓住 fix1 的源头映射错误。它**不**证明只改头文件且保留 bridge 补偿也能通过；源码同时撤销了补偿。

## 4. QEMU 离线回归（不是实机证据）

| 项 | 结果 |
|---|---|
| 主场景 / RC | `keys_fix2_hub_list` / 0 |
| 审计 | 27/27 checks PASS（[fix2-keys-truth-table-audit.json](fix2-keys-truth-table-audit.json)） |
| 输入 | 29 条物理码 press，29/29 配对一致；不使用 left/right 别名 |
| `PAGE_DISPATCH in` | `[4,4,3,3,4,3,3,4,3,3]`（4=RIGHT，3=LEFT） |
| `depth` | `[2,2,1,0,2,1,0,2,1,0]`（初始进 hub/list、返回、重入） |
| gateway 重入 | 3 次（初始 + 2 次），`PAGE_OPEN` 次数 `1,2,3` |
| 方向反转检测 | 0 处 |
| 同状态指纹 | `04-gateway-level2` = `38a0f9c451acde4f`，与 fix1 同状态相同 |
| 渲染回归 | 00–03 raw SHA 与 fix1 official 相同；custom 环境其他 8/8 栏目稳定帧 SHA 与 fix1 相同（[fix2-other-columns-regression.json](fix2-other-columns-regression.json)） |
| 负对照 | double-swap mapper、错误 observer 物理码映射均被抓到 |

精简机器可读结果见 [fix2-qemu-summary.json](fix2-qemu-summary.json)。完整 QEMU 日志、原始帧和大图不随公开包分发；这些是软件结果，不能替代机主实机反馈。

## 5. 从公开源码重建 mod

公开源码与 fix2 pin 对应。本次在**工作区外临时副本**中，仅向该副本放入本机本地合法输入生成的两张几何头（它们从不进入发布树或 ZIP），用外部 ARM GCC 9.3.0 连续重建两次：

```text
104760  bytes   MenuOverlay_ovl24_parent_context.mod
2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6
FNV-1a-32 = 90e1e169
```

- 两次重建逐字节相同，且都等于 fix2 pin；`mod_audit.json`：`ok=true, errors=[]`。
- ELF 硬门：`code=104224`、`BSS=491520`、`code+BSS=595744 < 614400`；所有对象/最终 ELF 的禁用重定位为 0，最终 ELF 无重定位节；RLC1 2 libs / 88 relocs。
- 记录：[fix2-public-rebuild.log](fix2-public-rebuild.log)、[fix2-mod-audit.json](fix2-mod-audit.json)、[fix2-rebuild-and-bundle.json](fix2-rebuild-and-bundle.json)。
- 公开树不含工具链、产物、两张生成头或构建目录；临时副本与输出均在工作区外，未回写发布树。

## 6. bundle / pack 与共享段（只核对 pin，不分发二进制）

bundle 不是从公开树可重建的对象（核心/req/guard 是逐字节复用的既有链段，本包不附）。本次只对私有 fix2 部署输入做只读核对：

| 对象 | 字节 | SHA-256 | FNV-1a-32 |
|---|---:|---|---|
| fix2 mod | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` | `90e1e169` |
| fix2 bundle | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` | `d0d5f5f3` |
| pack（不变，未写） | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` | `393ded2c` |
| core（复用） | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` | `01dfa030` |
| req（复用） | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` | `12e386f8` |
| guard（复用） | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` | `87d13be7` |

bundle 布局：`core(0,11032) || req(11032,1168) || guard(12200,13436) || mod(25636,104760)`；串联重算得到 130396 B / `b0154d00…aa82a9`，与 fix2 pin 相同。**本公开包不分发这些二进制。**

## 7. 状态与边界

- **fix2 当前状态**：机主 2026-12-21 17:54 +08:00 确认“现在测试通过了”。这是 fix2 的实机验收结论；本页不添加未提供的安装回执、照片、日志、时间或分项结果。
- **fix1（历史）**：已实际安装；机主 07:40 目验 UI 与 1–5 数字徽记无问题，但物理左右键仍反（RIGHT 返回上一级、LEFT 进入下一级），fix1 整体不是实机 GO。07:27 更新部署通过安装前门禁并发出唯一 install，60.1 s 后 host no-return，**没有主机 install 回执**；安装成功由机主冷启后目验闭合。00:19 首次尝试在 F5 安装前停止（`install=0`）。
- **旧版 OVL24（历史）**：机主此前目验首次部署成功，随后报告左右键反转、二级 1–5 数字徽记缺失。
- **未覆盖/未声明**：`PROGRESS_RESULT`、`ADJUST_FULLSCREEN` 仅演示实现，视觉未验收；触控未验收；Q11 的 chevron 规则仍开放；本次未提供 fix2 逐项目验细节，因此不扩大 fix2 的“测试通过”为逐项清单。

机主 17:54 的反馈是本次唯一的 fix2 实机验收依据；它不替代许可审查，也不是法律认证。
