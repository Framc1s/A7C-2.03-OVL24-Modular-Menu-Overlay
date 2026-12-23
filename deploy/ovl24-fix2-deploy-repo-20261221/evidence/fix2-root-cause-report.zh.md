# 归档：OVL24-fix1 左右反向根因分析与离线 fix2 修复

> 本文件是 2026-12-21 根因审计报告的归档副本，供 fix2 交接追溯；原报告里的历史归档链接未分发的已改为纯文本；保留的来源链接指向本包内同名证据文件。历史路径仅是审计记录，不构成公司电脑部署依赖。公司电脑请使用本仓库 `docs/KEYS_FIX2.md`、`evidence/README.md` 与打包资产。报告中的“未部署”指该次调查当时；本仓库同样没有执行 fix2 实机部署。


日期：2026-12-21（Asia/Shanghai）
状态：**只读调查 + 离线独立 fix2（未部署、未连接/写入相机、未改 UI 数字或其他图标）**。
本报告不宣称 fix2 实机通过；fix1 已安装是采纳机主 2026-12-21 07:40 的确认。

## 0. 结论摘要

1. **fix1 的新分支确实进入了产品，不是编译/安装/反汇编不一致。**
   实际安装 mod 为 104772 B、SHA-256 `89b4c0474bfaa8094aa043d2d64f29f18bc9abcb8a85e648bc646937f4df085e`，与 fix1 build 输出、部署包、07:27–07:29 staging 回读 `got_sha256` 一致（见 §2）。它的 104236 B code 段与 fix1 ELF `.text` **逐字节相等**；`ovl22_bridge_handle_action` 的反汇编里确实有 fix1 的交换版 `map_action` 跳转表（`... 9e 9c 99 96 9c 9c 91 93 37 ...`），gateway 也确实是 `ACT_ENTER || ACT_LEFT`（§2、§4）。

2. **真正根因：反的是共享的 event→ACT 映射；fix1 只在 bridge 这一层做了补偿，覆盖范围只到「ABI 页面已激活」的深度（以及 gateway 打开 hub 的那一下）。**
   `ovl15_fullmenu_mod.c` 的 `ovl15_fullmenu_evq_push_hook()` 把物理 RIGHT 的按下事件 `0x15010072` 映射为 `ACT_LEFT`、把物理 LEFT 的 `0x15010082` 映射为 `ACT_RIGHT`（因为 `ovl15_fullmenu.h` 两个宏名被写反）。这个反向 ACT 同时被两条路径消费：

   - `ovl22_bridge_handle_action()`（只在 `page_active==1` 或 gateway 命中时接管）；
   - `menu_apply()`（OVL21 全菜单状态机：category→subtab→list→value 的所有层级、**“我的菜单”父级上下文**，以及另外 7 个原厂栏目）。

   fix1 只改了前者：bridge 的 `map_action` 把 `ACT_LEFT` 译成 `PAGE_INPUT_RIGHT`、`ACT_RIGHT` 译成 `PAGE_INPUT_LEFT`，gateway 改成接受 `ACT_LEFT`。**`menu_apply()` 一行未改**，于是：
   - `ACT_LEFT` 在 `menu_apply()` 里仍然是“折叠/返回上一级”（`expand LIST→SUBTAB→COLLAPSED`）；
   - `ACT_RIGHT` 仍然是“展开/进入下一级”（`COLLAPSED→SUBTAB→LIST`，LIST 上再进入 value/子页）。
   物理 RIGHT 仍产生 `ACT_LEFT`，物理 LEFT 仍产生 `ACT_RIGHT`，所以在所有走 `menu_apply()` 的深度，按键**依旧反向**。机主看到的「RIGHT 当前返回上一级，LEFT 当前进入下一级」正是 OVL21 父菜单层（以及其它原厂栏目）的行为。

3. **为什么 fix1 的 QEMU 没抓到：它的场景在进入 gateway 之前，自己就是用 `right`（=0x15010072）来折叠菜单、用 `left`（=0x15010082）来展开菜单的；审计只断言了进入 ABI 页之后 `PAGE_DISPATCH in=` 的值。**
   fix1 `fix1_target_final` 在 `03-on` 之后到 `04-gateway-level2` 的命令是
   `right,right,down×4,left,down,left,down,down`，物理码是
   `0x72,0x72,0x62×4,0x82,0x62,0x82,0x62,0x62`。
   这串命令只有在“0x72 是折叠/返回、0x82 是展开/进入”的旧 `menu_apply` 语义下才能从 `category=4, subtab=0, expand=LIST` 走到 `GATEWAY cursor=2 entry=2 cat=0 subtab=1`。该次 QEMU 的 `GATEWAY/PAGE_OPEN` 日志确实在这串命令之后出现（§5）。这不是“observer 又反了”就能解释的：fix1 observer 的 `right` 已经注入 `0x15010072`（物理 RIGHT）；错误在于代码只修了 bridge，而测试只断言了 bridge 覆盖的深度。

4. **不能只把宏再换回去。** 若只交换 `ovl15_fullmenu.h` 的 `LEFT_PRESS/RIGHT_PRESS`（而不撤掉 fix1 在 bridge 里的补偿），bridge 会把已校正的 `ACT_RIGHT`（来自物理 RIGHT）再译成 `PAGE_INPUT_LEFT`，形成**双重交换**：ABI 页面方向会再次翻转。正确的最小修复是“**修源头 + 撤销补偿**”：
   - `ovl15_fullmenu.h`：`OVL15_KEY_LEFT_PRESS=0x15010082`、`OVL15_KEY_RIGHT_PRESS=0x15010072`（恢复物理名）；
   - `ovl22_bridge.c`：`ACT_LEFT→PAGE_INPUT_LEFT`、`ACT_RIGHT→PAGE_INPUT_RIGHT`（恢复 canonical）；
   - gateway：接受 `ACT_RIGHT || ACT_ENTER`（恢复 canonical）。

   实际代码改动只有 **5 行**（2 个宏值、2 个 return、1 个条件），其余是注释。`menu_model.c`、widget 数字/图标、ABI 核心、页面定义全部未改。离线 fix2 mod 为 104760 B、SHA-256 `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6`；**没有部署**。

## 1. 读取的证据与最新部署口径

- `fix1-verification-report.md`（历史归档，本包未分发）：fix1 离线声明、哈希、QEMU 序列与“仅 bridge 修复、未改 menu_apply”的原始说明。
- 最新（07:27–07:29）部署证据：`staged-readback-verify.txt`（历史归档，本包未分发）、`events.jsonl`（历史归档，本包未分发）、`firstlight-ovl24-fix1-summary.json`（历史归档，本包未分发）、`phase.json`（历史归档，本包未分发）、`FAIL-evidence-bundle.txt`（历史归档，本包未分发）。本轮 host 在唯一一次 install 收到 **60 s no-return**，`install_used=1`、`phase=P10-finished`、`install=host-no-return-camera-side-unknown`；**没有成功 install 回执、没有安装后 readback**。机主 07:40 确认 fix1 实际安装、UI/1–5 数字目验无问题，并反馈物理左右键仍反向——本报告把该人工确认作为相机侧安装成功依据，但**不把 host no-return 改写成成功**。
- `source-fix1.diff`：报告链接的 `evidence/source-fix1.diff` 在 07:28 重跑前被归档；本轮读的是逐字节相同的 `evidence/_previous-20261221-072800/source-fix1.diff`（历史归档，本包未分发）（SHA-256 `33E099F2186D32662FADC1D451EE89D3E62BB6B3F00E13A8AB6BB2F2755E4251`，20549 B；`_previous-20261221-001937` 同哈希）。
- fix1 源码：`a7c-menu-overlay/src/ovl24-parent-context-fix1/`；fix2 独立源码：`a7c-menu-overlay/src/ovl24-keys-fix2/`（只与 fix1 两个文件不同，见 §6）。

## 2. 固件事实：物理 RIGHT=0x15010072、物理 LEFT=0x15010082（独立于 observer 重新核对）

读取 `a7c-adaptkit/firmware/2.03/.../lib/libObj.so` 与 `.../lib/viewUnified2.so` 原始字节，不是引用 observer 注释：

| 物理键 | libObj `KEY_TACT` 名表（8 B/项） | viewUnified2 硬件 remap 记录（12 B/项，file offset） | 按下 / 释放（EventQueue id） |
|---|---|---|---|
| **RIGHT** | `0x14495b0`: code `0x1af` → ptr `0x103bc55` → `"KEY_TACT_RIGHT"` | `0xb95f44`: `{0x1af, 0x15010070, 0x7ffffffe}` | **0x15010072 / 0x15010071** |
| **LEFT** | `0x1449520`: code `0x15` → ptr `0x103bb06` → `"KEY_TACT_LEFT"` | `0xb95f50`: `{0x15, 0x15010080, 0x7ffffffe}` | **0x15010082 / 0x15010081** |

- `callback_convert`（libObj `0x11fc80` 入口）按 `event[2]` 映射后对 `base+2`（按下）/`base+1`（释放）调用 `EventQueue` 的路径见既有实测：ENTER 按下 `0x15010042`、MENU 按下 `0x150100f2` 均与 `base+2` 相符（fix1 报告/OVL5D 报告）。本轮 `keys_truth_table_audit.py` 直接检查上表两行原始字节。
- 文档互证：`a7c-menu-overlay/docs/钩点-2.03.md:36-37`、`docs/ovl5d-gallery-focus-hide-20261216.md:48,56`；以及 mining 记录“KEY_TACT_RIGHT = 0x1AF 已验证（Fn 里右移一格）”。
- 因此 fix1 对“硬件物理键名”的取证本身**是对的**；错的是“只改 bridge 就够”的范围结论。

## 3. fix1 已安装 mod 的构建源 / 反汇编 / 符号核对

| 项目 | 值 |
|---|---|
| fix1 build mod | 104772 B，SHA-256 `89b4c047…df085e`，FNV-1a-32 `c1856301` |
| fix1 部署包 mod | 与 build mod **byte-equal**，同 SHA |
| 07:27–07:29 staging readback | `got_size=104772`、`got_sha256=89b4…df085e`、`got_fnv1a_32=c1856301`，`match=true`（`staged-readback-verify.txt`（历史归档，本包未分发）） |
| fix1 mod code 段 | 104236 B；与 `build/ovl24-parent-context-fix1/menu_overlay_ovl24_parent_context.elf` 的 `.text` **全段相等**（本轮脚本 `keys_truth_table_audit.py` 断言） |
| fix1 ELF / mod 符号 | `ovl22_bridge_handle_action` @ `0x11094`（ELF size 1376）、`ovl15_fullmenu_evq_push_hook` @ `0x172c`（size 1204）、`ovl15_apply_raw.constprop.0` @ `0x5d8` |

反汇编证据（`build/ovl24-parent-context-fix1/arm_disasm_full_ovl24.txt`）：

- **event→ACT 仍反向**：`ovl15_fullmenu_evq_push_hook` 在 `0x19e8` 取 literal `0x1ac0 = 0x15010072`，`cmp r4,r3` 后 `beq.w 0x1bc4`，`0x1bc4: movs r3,#3` = **ACT_LEFT**（`menu_types.h` 枚举 `ACT_LEFT=3, ACT_RIGHT=4`）。另一边经 `0x1a8e..0x1aa6` 的 `0x15010092−0x10=0x15010082` 路径落入 `movs r3,#4` = **ACT_RIGHT**。
- **bridge map_action 确实已交换**：`ovl22_bridge_handle_action` 的 `tbb [pc,r3]`（`0x112e6`）后 9 个字节为 `9e 9c 99 96 9c 9c 91 93 37`。`r3=act->type-1`：ACT_LEFT(3) → 第 3 字节 `0x99` → `0x1141c: movs r6,#4`（`PAGE_INPUT_RIGHT=4`）；ACT_RIGHT(4) → 第 4 字节 `0x96` → `0x11416: movs r6,#3`（`PAGE_INPUT_LEFT=3`）。
- **gateway 确实改为接受 ACT_LEFT**：`0x11124: ldr r2,[r0]; cmp r2,#5; beq; cmp r2,#3; bne …`，即 `ACT_ENTER(5) || ACT_LEFT(3)`。
- **bridge 先于 menu_apply**：`ovl15_apply_raw.constprop.0` 的 `0x608: bl 0x11094 <ovl22_bridge_handle_action>`，`cmp r0,#0; bne 0x778`（消费并返回 0），否则 `0x61c: bl 0x3408 <menu_apply>`。
- **进入前 gateway 吃键但不交换**：fix1 `ovl15_apply_raw` 进入 bridge 之前没有别的 key 转换；gateway 命中时调用 `open_hub()` 后 `return 1`（该次 action 被消费、**不产生 PAGE_DISPATCH**），未命中就返回 0 落到 `menu_apply`（旧反向）。所以“gateway 在进入前已消费键”是**存在且有意**的，但它不是造成残余反向的原因。

## 4. 端到端真值表（逐层语义）

### 4.1 固定层（fix1 已安装版）

| 层 | 物理 RIGHT | 物理 LEFT |
|---|---|---|
| 物理键名 | RIGHT | LEFT |
| 固件原始键命名（libObj） | `KEY_TACT_RIGHT=0x1af` | `KEY_TACT_LEFT=0x15` |
| 硬件 remap 基值（viewUnified2） | `0x15010070` | `0x15010080` |
| EventQueue 按下 / 释放 | `0x15010072` / `…71` | `0x15010082` / `…81` |
| fix1 头文件常量 | `OVL15_KEY_RIGHT_PRESS=0x15010082`（名字与值相反） | `OVL15_KEY_LEFT_PRESS=0x15010072`（名字与值相反） |
| fix1 event→ACT（`evq_push_hook`） | **ACT_LEFT (3)** | **ACT_RIGHT (4)** |
| `menu_apply()` 对 ACT 的语义（fix1 未改） | ACT_LEFT → LIST→SUBTAB→COLLAPSED（**折叠/返回**）；VALUE→LIST 返回 | ACT_RIGHT → COLLAPSED→SUBTAB→LIST（**展开/进入**）；LIST→第四级/value |
| fix1 bridge `map_action()`（仅 `page_active==1`） | ACT_LEFT → `PAGE_INPUT_RIGHT(4)` | ACT_RIGHT → `PAGE_INPUT_LEFT(3)` |
| fix1 gateway（`page_active==0`，仅状态精确命中时） | 接受 ACT_ENTER 或 ACT_LEFT：**开 hub**、消费 action；否则落到 `menu_apply`（反向） | 不接受 ACT_RIGHT → 落到 `menu_apply`（on gateway row: `enter_fourth_from_list` 对 synthetic arrow/no-child 是安全 no-op；其他层级/栏目仍是展开/进入） |
| ABI 页面行为（fix1） | hub(depth1)：`PAGE_INPUT_RIGHT → core_decl_activate → push "mymenu.demo.list" depth2`；list A(depth2)：`→ ITEM_ACTIVATED`（rc7，leaf，深度不变） | hub(depth1)：`PAGE_INPUT_LEFT → core_leave_declarative_level → depth==1 → page_core_return_to_native → NATIVE_FALLBACK(rc6)`，`exit_page_to_ovl21`，回到 OVL21 gateway 行；list A(depth2)：`→ core_pop_top → depth1 hub (POPPED rc3)` |
| **实际 UI 方向（fix1）** | **在 `menu_apply` 覆盖的 OVL21 父层/其他栏目 = 返回/折叠 ✗；在 ABI 页内 = 进入/更深 ✓** | **在 `menu_apply` 覆盖的父层/其他栏目 = 展开/进入 ✗；在 ABI 页内 = 返回 ✓** |

### 4.2 fix2 修复后（源头 canonical + bridge 撤销补偿）

| 层 | 物理 RIGHT | 物理 LEFT |
|---|---|---|
| fix2 头文件常量 | `OVL15_KEY_RIGHT_PRESS=0x15010072` | `OVL15_KEY_LEFT_PRESS=0x15010082` |
| fix2 event→ACT（`evq_push_hook`，`ovl15_fullmenu_mod.c` 未改） | **ACT_RIGHT (4)** | **ACT_LEFT (3)** |
| `menu_apply()`（canonical） | 展开/进入/更深（`COLLAPSED→SUBTAB→LIST`；LIST→value/子页） | 折叠/返回（`LIST→SUBTAB→COLLAPSED`；VALUE→LIST） |
| fix2 bridge `map_action()` | ACT_RIGHT → `PAGE_INPUT_RIGHT(4)` | ACT_LEFT → `PAGE_INPUT_LEFT(3)` |
| fix2 gateway | ACT_RIGHT 或 ACT_ENTER：gateway 条件命中时开 hub；否则落 `menu_apply`（canonical） | ACT_LEFT：折叠/返回；gateway 不接 |
| ABI 页面行为 | hub(depth1)→push list A(depth2)；list A(depth2)→leaf ITEM_ACTIVATED (rc7) | list A(depth2)→pop hub(depth1)；hub(depth1)→native fallback(depth0) |
| 其他 7 个原厂栏目 | `menu_apply` canonical：展开/更深（与机主 2026-12-18 23:36 确认的 OVL11 全局键义一致） | canonical：折叠/返回 |
| **实际 UI 方向（fix2）** | **全链路 = 进入/更深 ✓** | **全链路 = 返回/折叠 ✓** |

> 说明：fix2 修正共享 mapper 后，另 7 个原厂栏目的左右键方向也从“当前反向”恢复为机主确认过的 canonical 语义。这是根因修复的直接结果（它们和“我的菜单”共用同一 `menu_apply`），不是视觉/内容改动；本轮 `overlay_widget_fullmenu.c|h`、`ovl24_badge_digit_rects.h`、`menu_model.c`、`ovl21_native.c`、`ovl22_backend.c`、ABI 核心与 fix1 **逐字节相同**。

### 4.3 候选解释逐项排除

| 候选 | 结论 | 证据 |
|---|---|---|
| gateway 在进入前把方向键二次交换 | 否（仅“开 hub 时消费”一次，无再映射） | §3 反汇编 `0x11124`；gateway 命中 `open_hub(); return 1`；未命中 return 0 → `menu_apply`。 |
| modular hub / list A 两套方向路径不同 | 否，二者都是 declarative list，走同一 `core_decl_dispatch`（`page_core.c:1505-1536`）；hub depth1、list A depth2 的差别只是 `core_leave_declarative_level` 的 `depth>1` 分支 | `page_mymenu.c` / `page_demo_list.c` / `page_core.c:1467-1479,1527-1532`；QEMU in/depth 序列。 |
| native handler 先处理键 | 否。`ovl15_apply_raw` 先 bridge、后 `menu_apply`；`ovl21_native.c` 只做 native rail 绘制/切换，不消费键 | `ovl15_fullmenu_mod.c:501-512`；fix1 disasm `0x608→0x61c`。 |
| 条件分支只覆盖部分深度 | **是——这就是根因**。bridge 补偿只在 `page_active==1`（或 gateway 精确命中）生效；`page_active==0` 的 OVL21 层级与另外 7 类仍走旧反向 `menu_apply` | §4.1；fix1 QEMU 自己的父层导航命令序列。 |
| 编译时实际源/对象与审查源不一致 | 否 | fix1 build mod == 部署 mod == staging readback；mod code == ELF `.text`；反汇编含新 tbb 与 canonical 差异；build 脚本 `FORK=src/ovl24-parent-context-fix1`。 |
| observer 与真机命名不一致（fix1 `right=0x72` 是否正确） | fix1 observer 现在确实 `right→0x72`、`left→0x82`；与固件名表一致。问题不是 observer，而是测试只验证了 ABI 页内 | §2；fix1 QEMU `input.key.press` 配对（§5）。 |
| 双重交换导致整体不变 | **否（fix1 未双重交换）**：fix1 只换 bridge，源头未改，所以 ABI 页内确已“修好”、父层未修。若只改宏不撤 bridge 才会双重交换（fix2 counterexample 捕获） | §3；host test 反例。 |

## 5. fix1 QEMU 为什么 PASS：它自己的父层导航就还在用反向键

`fix1_target_final/attempt1/steps.jsonl` 的 `cmd` 与串口 `input.key.press`（物理码）逐一配对（22 条）：

| # | 命令（可能反名） | 实际按下物理码 |
|---:|---|---|
|1|menu|0x150100f2|
|2|left|0x15010082|
|3|enter|0x15010042|
|4|right|**0x15010072**|
|5|right|**0x15010072**|
|6-9|down×4|0x15010062×4|
|10|left|0x15010082|
|11|down|0x15010062|
|12|left|0x15010082|
|13-14|down×2|0x15010062×2|
|15|right|0x15010072 (`GATEWAY`, `PAGE_OPEN count=1`)|
|16|right|0x15010072 (`PAGE_DISPATCH in=4 depth 1→2`)|
|17-18|left×2|0x15010082×2 (`in=3 depth 2→1→0`)|
|19-20|right×2|0x15010072×2|
|21-22|left×2|0x15010082×2|

- 用真实 `menu_model.c` 从 `menu_state_init()`（category=4, subtab=0, focus=LIST, expand=LIST）模拟：第 4 个 press `0x72` 必须按 **ACT_LEFT→EXPAND_SUBTAB** 才能把列表折叠；第 5 个 `0x72` 再按 **ACT_LEFT→COLLAPSED**；第 6–9 个 `0x62`(DOWN) 在 COLLAPSED 把 category 4→5→6→7→0；第 10 个 `0x82` 按 **ACT_RIGHT** 在 COLLAPSED 展开到 SUBTAB；第 11 个 DOWN 选到 subtab=1（“我的菜单”那页）；第 12 个 `0x82` 按 **ACT_RIGHT** 展开到 LIST；第 13–14 个 DOWN 把 cursor 移到 2（=orig_count=2，`模块化页面` 行）；第 15 个 `0x72` 才到 gateway 条件命中并打印 `GATEWAY`。**这一串能到 GATEWAY 本身就是 OVL21 父层仍反向的直接证据**。
- 该次 `fix1-qemu-analysis.json`/验收只抽取了 `PAGE_DISPATCH in=[4,3,3,4,3,3]`（全部在进入 ABI 之后），没有任何“父层 category/subtab/list 的物理键期望状态”断言。fix1 的 `fix1_reg_seq_*` 也同样用 `right,right,left,left` 来回到同状态（`fix1_reg_seq.steps`），而 `fix1_target_custom` 只做 ABI 页内序列。
- fix1 所声称的“QEMU 物理 RIGHT 进入 hub、LEFT 返回”在 **ABI 页内** 成立（上表 #15–#22 的 `in=4/3` 与 `depth` 序列正确）。这与机主“实机仍反向”不冲突：机主在父层/入口仍看到旧 `menu_apply` 反向；fix1 的自动化断言从未覆盖那里。

## 6. 最小修复（offline fix2）

完整 diff：[evidence/keys-fix2/fix2-source.diff](fix2-source.diff)（fix1→fix2，81 行中含注释；**语义代码仅 5 行**）。

```diff
--- a/ovl15_fullmenu.h   (fix1)
+++ b/ovl15_fullmenu.h   (fix2)
-#define OVL15_KEY_LEFT_PRESS     0x15010072u
-#define OVL15_KEY_RIGHT_PRESS    0x15010082u
+#define OVL15_KEY_LEFT_PRESS     0x15010082u
+#define OVL15_KEY_RIGHT_PRESS    0x15010072u

--- a/ovl22_bridge.c      (fix1)
+++ b/ovl22_bridge.c      (fix2)
-    case ACT_LEFT:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_RIGHT;
-    case ACT_RIGHT:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_LEFT;
+    case ACT_LEFT:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_LEFT;
+    case ACT_RIGHT:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_RIGHT;
...
-        if (act->type != ACT_ENTER && act->type != ACT_LEFT) return 0;
+        if (act->type != ACT_ENTER && act->type != ACT_RIGHT) return 0;
```

- 只改 `src/ovl24-keys-fix2/ovl15_fullmenu.h` 与 `ovl22_bridge.c`（其余 54 个源文件与 fix1 逐字节相同；`overlay_widget_fullmenu.c/h`、`ovl24_badge_digit_rects.h`、`menu_model.c`、`ovl21_native.c`、`ovl22_backend.c`、`page_*`、`page_abi/*` 不变）。
- 新 builder：`build_ovl24_keys_fix2.sh`（只改 OUT/FORK 与注释；diff 见 [fix2-builder.diff](fix2-builder.diff)）。build 产物 `build/ovl24-keys-fix2/MenuOverlay_ovl24_parent_context.mod`，**104760 B**，SHA-256 `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6`，mod audit `ok=true errors=[]`、code 104224、BSS 491520、RLC1 2/88、all objects & final ELF prohibited relocs=0。
- 未构建 bundle、未改 deploy 包、未写相机、未执行任何 install/USB 命令。**fix1 目录/构建/证据/SHA256SUMS 保持未覆盖**。

## 7. 新验证（全部离线；QEMU 输入只用物理键码命名）

### 7.1 主机真值表测试（真实 `menu_model.c`）

文件：[tests/test_keys_truth_table_host.c](../tests/test_keys_truth_table_host.c)。
编译：`gcc -O0 -w -I src/ovl24-keys-fix2 -I src ../ovl24-fix1-20261220/tests/test_keys_truth_table_host.c -o /tmp/keys_truth_fix2`

- **fix2 通过 22 项断言**（[host-test-fix2.txt](host-test-fix2.txt)）：从 `menu_state_init`(cat4,LIST) 起，physical `0x82`(LEFT)一次层级：LIST→SUBTAB→COLLAPSED；physical `0x72`(RIGHT)→SUBTAB→LIST；DOWN×4 到 cat0 COLLAPSED；RIGHT→SUBTAB、DOWN→subtab1、RIGHT→LIST、DOWN×2→cursor2（gateway 行）；在 gateway 行 `0x82`(LEFT) 折叠回 SUBTAB（**不**开 hub），`0x72`(RIGHT) 保持 gateway 入口方向。
- **反例（fix1 头文件编译同一测试）**：输出 `OVL15_KEY_RIGHT_PRESS=0x15010082 OVL15_KEY_LEFT_PRESS=0x15010072`，立即 `FAIL physical constant names are still inverted`，**非零退出**（[host-test-counterexample-fix1.txt](host-test-counterexample-fix1.txt)）。这证明测试能抓住原反向映射，而不是自证。

### 7.2 QEMU：只用物理键码命名的新 harness + 主场景

新 harness（独立副本 `a7c-menu-overlay/qemu-native-bridge/ovl24-keys-fix2/`，diff：`fix2-qemu.diff`（历史归档，本包未分发））：

- `src/ui-input-command.h` 只接受 `k` + 8 位十六进制（数字即 **physical press EventQueue id**），例如 `k15010072`=物理 RIGHT、`k15010082`=物理 LEFT；`snapshot`/`back` 是非键控制。**不再接受 left/right/up/down/enter/menu 等语义别名**。
- observer `ui-observe-ovl18.c`：`base = code - 2`，用真实 `callback_convert` 注入 `event[2]=1`（press）和 `0`（release），记录 `input.key.press=<code>`；`menu`(0x150100f2) 的 native menu-open 触发按 code 判定。
- driver/camera 只放行 `k<8hex>`（及 `back`/`snapshot`）；场景全部代码化。

主场景 `phys_keys_hub_list.steps`（29 个键命令全部 `k…`）关键顺序：
`…(03-on) → 0x82,0x82,0x62×4,0x72,0x62,0x72,0x62,0x62 → [04-gateway] → 0x72 → 0x72 → 0x82 → 0x82 → 0x72 → 0x72 → 0x82 → 0x82 → 0x82 → 0x72 → 0x72 → 0x72 → 0x82 → 0x82`
（即：物理 LEFT×2 折叠父层、物理 RIGHT 从 cat4 一路展开到 gateway；进入 hub 后 RIGHT 下钻，LEFT 返回/退出；再 RIGHT×2 重入；退出后父层 LEFT 折叠、RIGHT 展开、RIGHT 再入 hub、RIGHT 进 list A、LEFT×2 退回）。

结果（`keys_fix2_hub_list/attempt1`，RC=0；[audit JSON](keys-truth-table-audit.json) 27 项全部 PASS）：

| 指标 | 实测 |
|---|---|
| 记录到的 press 序列 | 与 29 个 `k…` 命令完全一致（29=29）；无 left/right 命令 |
| `PAGE_DISPATCH in` | `[4,4,3,3,4,3,3,4,3,3]` |
| `PAGE_DISPATCH rc`（枚举） | `[2 PUSHED, 7 ITEM_ACTIVATED, 3 POPPED, 6 NATIVE_FALLBACK]`，退出后再重复 hub/list/back |
| `depth` | `[2,2,1,0,2,1,0,2,1,0]`（hub=1、list A=2、leaf right 不改变 depth、pop 2→1→0） |
| `GATEWAY` / `PAGE_OPEN count` | 3 次 / `1,2,3`（初始 + 2 次重入） |
| 方向反转检查 | 0 处（0x72 从未产生 in=3；0x82 从未产生 in=4） |
| `04-gateway-level2` 指纹 | `38a0f9c451acde4f` = fix1 同一视觉状态（`fix1_target_final`）——父层视觉状态未变 |
| UI 冻结对照 | 00–03 帧 raw SHA 与 fix1 official 完全相同（例如 03-on `4cc5ccc9…`）；渲染源码逐字节相同 |

“不同 depth”覆盖：hub(depth1)、list A(depth2)、list A leaf RIGHT(rc7, depth2 不变)、LEFT pop(depth2→1)、hub LEFT native-fallback(depth1→0)、以及 OVL21 父层 SUBTAB/LIST/COLLAPSED（gateway 前后）。另含 `06b-list-a-leaf-c72` 快照与 3 次 gateway 重入。

### 7.3 反例 / 负向检查（audit 内自检，均被捕获）

`keys_truth_table_audit.py` 的 `self_tests()` 输出：

- **双重交换**：`truth_predicate([(0x15010072,3),(0x15010082,4)])` 必须返回非空 → `PASS counterexample double-swap is CAUGHT`；正确 `(0x72,4),(0x82,3)` 通过（negative control）。
- **错误 observer**：命令 `k15010072` 但串口记录 press 为 `0x15010082` → `name != recorded` 被捕获（`PASS`）。
- （另：若只交换 `ovl15_fullmenu.h` 而保留 fix1 bridge，mapper 会把 0x72→ACT_RIGHT、bridge `map_action` 再译成 in=3，符合同一“double-swap”反例，audit 直接判失败；host 测试对错误头文件亦非零退出。）

### 7.4 其他原厂栏目非目标回归

场景 `phys_keys_other_columns.steps`：同样的物理码（0x82/0x72/0x62/0x42/0xf2）走 cat4→5→6→7→0→1→2→3 的 list 状态（每个 category 用 canonical 键序 `0x82,0x82,0x62,0x72,0x72`，即 LEFT LEFT DOWN RIGHT RIGHT），逐类 capseq 取最终稳定帧。

- 渲染源码未变，故**同一状态**的 raw RGBA4444 SHA-256 应与 fix1 基线完全一致；基线 `fix1_reg_seq_new` 是 custom 字体环境，因此本轮用 fix2-custom initrd 对齐环境。
- 结果见 [other-columns-regression.json](other-columns-regression.json) 与 §8。

### 7.5 运行脚本与复现

- 主机测试：见 §7.1 命令；`keys_truth_table_audit.py --run .../keys_fix2_hub_list/attempt1`。
- QEMU 构建/运行（WSL，离线）：`qemu_run_scenario_fix2.sh keys_fix2_hub_list fix2-official phys_keys_hub_list`；custom 回归 `keys_fix2_other_columns fix2-custom phys_keys_other_columns`。
- 证据：`ovl24-fix1-20261220/evidence/keys-fix2/`（build logs、diffs、host 输出、audit JSON、other-columns JSON）、`a7c-menu-overlay/qemu-native-bridge/ovl24-keys-fix2/runs/`。
- 第一次主场景在额外插入的 `snap:13-parent-list-after-exit` 处等待“新原生帧”超时（驱动要求每个 snap 都有新帧，RC=1；目录 `keys_fix2_hub_list_timeout13` 保留）；超时前已产生 00–08 帧且 `04-gateway` 指纹同样为 `38a0f9c451acde4f`。去掉这个多余快照后重跑 `keys_fix2_hub_list` RC=0，上表为 RC=0 结果。该超时与键方向断言无关。

## 8. 其他栏目回归结果（custom 字体、与 fix1 基线同环境）

- `keys_fix2_other_columns`（`fix2-custom` initrd；RC=0）：**8/8 类目的最终稳定帧 raw SHA-256 与 fix1 `fix1_reg_seq_new` 基线逐字节一致**（[other-columns-regression.json](other-columns-regression.json)，`ok=true`）：

| 类别 | 稳定帧 raw RGBA4444 SHA-256（fix1 基线 = fix2 命中） |
|---|---|
| cat4（AF·MF） | `5fbd0f97117f9d948a23405295f7af50ee3fdff1d1c19db4c8e5c661e6d45c36` |
| cat5（播放） | `134ae03d81fb1210a760ac8ab7ab81c6747fc1e0aee98dc4b1149da7e58bafcf` |
| cat6（网络） | `acf999c0a139b1f86edd53ef4bc58adf9f64b93969ea542523683ae62a12dcb2` |
| cat7（设置） | `094a52c2085e1e8fda306e0b690a1efdba7cf06f31e05fbc8a67a270a943b492` |
| cat0（★我的菜单） | `df768bb7818134c86dcd7e3a33306c58822b92bda891c5bc9f45b96d0d1e0add` |
| cat1（主） | `d9f0207de34ee49093571b1a557e84025e34b877a0b61f9271bf368bdd09c89f` |
| cat2（拍摄） | `ffbfff5b2a37ac368b69e45ccc72fc8037b87c84a1ef4b2fff30802dc3b50d11` |
| cat3（曝光·颜色） | `bb5cab5ef764c6727c7f19d321f5b88094ae9809751f9684cdcdd681e3451829` |

- 说明：同一场景在 `fix2-official`（原厂字体）下跑过一遍 `keys_fix2_other_columns_official`，其帧哈希与 custom 基线不同只是因为字体环境不同（fix1 报告 §3.3 已披露两字体的行图标抗锯齿边/数字字形差异），**不是代码回归**；为能逐字节对比，才用 custom initrd 重跑并得到上表 8/8 命中。`fix2-official` 的 `03-on` 等 00–03 帧仍与 `fix1_target_final` official 一致（见 §7.2）。两份运行目录都保留。
- 这些类目在 fix2 下同样按 canonical 物理键方向导航（`0x72` RIGHT=展开/更深，`0x82` LEFT=折叠/返回）；其最终画面与 fix1 完全相同（渲染层未改），只有“用哪个物理键到达同一状态”由根因修复变正确。

## 9. 边界与未做事项

- **没有**执行实机部署、install、StopSenser、USB/相机写入；没有修改相机语言/Backup/字体/图标/UI；fix2 仅为离线源码+构建+QEMU。
- 没有修改 fix1 历史报告/源码/构建/证据；没有覆盖 SHA256SUMS。
- fix2 的其它栏目方向恢复为 canonical 是对 `menu_apply` 共享反名 ACT 的根因修复（有意行为变化，非视觉改动）；是否把它作为下一版候选部署由主审裁定。
- 未来若获授权部署 fix2，机主最小复测：从“我的菜单”父层开始验证 **RIGHT=展开/进入、LEFT=折叠/返回**（不止 ABI 页内）；再验证 模块化页面 hub→单 A→LEFT 返回→重进；同时 1–5 数字/其它图标仍应与 fix1 画面一致。
