# OVL24-fix2 按键根因、修复与真值表

状态：**offline-verified candidate / 待机主实机验收 / NOT GO**。

## 1. 结论

fix1 实机已经安装，机主确认 UI 与 1–5 数字正常，但物理左右键在共享菜单状态机覆盖的层级仍反向。根因不是编译/安装不一致，也不是 observer 单独的问题，而是：

1. firmware 2.03 证明物理 **RIGHT 按下 = `0x15010072`**，物理 **LEFT 按下 = `0x15010082`**；
2. fix1 继承的 `ovl15_fullmenu.h` 把这两个常量名/值写反，因此共享的 `event → ACT` mapper 把物理 RIGHT 映射成 `ACT_LEFT`、物理 LEFT 映射成 `ACT_RIGHT`；
3. fix1 只在 OVL22 bridge 覆盖的 ABI 页面路径上做反向补偿；`menu_apply()`（“我的菜单”父级、gateway 前的父层、离开 ABI 后、以及其他原厂栏目）仍直接消费反转的 ACT，所以这些路径左右仍反。

fix2 做最小根因修复：恢复共享映射源头，撤销 bridge 的补偿，恢复 gateway 的 canonical 条件。**语义改动 5 行**，不改 UI、字体、数字徽记或 pack。

## 2. 固件物理键事实（独立于旧 observer 命名）

原始固件 `libObj.so` 的 `KEY_TACT` 名表和 `viewUnified2.so` 的硬件 remap 表共同给出：

| 物理键 | libObj `KEY_TACT` | viewUnified2 remap base | EventQueue 按下 / 释放 |
|---|---|---|---|
| **RIGHT** | `KEY_TACT_RIGHT`，code `0x1af` | `0x15010070` | **`0x15010072` / `0x15010071`** |
| **LEFT** | `KEY_TACT_LEFT`，code `0x15` | `0x15010080` | **`0x15010082` / `0x15010081`** |

修复前（fix1）：

| 层 | 物理 RIGHT | 物理 LEFT |
|---|---|---|
| fix1 常量名/值 | `RIGHT=0x15010082`（写反） | `LEFT=0x15010072`（写反） |
| mapper 输出 | `ACT_LEFT` | `ACT_RIGHT` |
| `menu_apply()`（父级/其他栏目） | ACT_LEFT → 折叠/返回（**错**） | ACT_RIGHT → 展开/进入（**错**） |
| bridge 仅在 ABI 页面内补偿 | `PAGE_INPUT_RIGHT`（ABI 页内看似正确） | `PAGE_INPUT_LEFT` |

修复后（fix2）：

| 层 | 物理 RIGHT | 物理 LEFT |
|---|---|---|
| fix2 常量 | `RIGHT=0x15010072` | `LEFT=0x15010082` |
| mapper | `ACT_RIGHT` | `ACT_LEFT` |
| `menu_apply()`（父级/7 个其他原厂栏目） | 展开/进入/更深 | 折叠/返回 |
| bridge `map_action()` | ACT_RIGHT → `PAGE_INPUT_RIGHT` | ACT_LEFT → `PAGE_INPUT_LEFT` |
| gateway（父层进入模块页） | ACT_RIGHT 或 ACT_ENTER 打开 hub | ACT_LEFT 返回/折叠，不打开 hub |
| ABI hub（depth1） | RIGHT：push list A（depth2） | LEFT：`page_core_return_to_native`，退出 ABI |
| ABI list A（depth2） | RIGHT：叶子 `ITEM_ACTIVATED`（rc7，深度不变） | LEFT：pop 回 hub（depth1） |

## 3. 五处语义改动（完整基础源码在 `src/`）

`src/a7c-menu-overlay/src/ovl24-keys-fix2/ovl15_fullmenu.h`：

```diff
-#define OVL15_KEY_LEFT_PRESS     0x15010072u
-#define OVL15_KEY_RIGHT_PRESS    0x15010082u
+#define OVL15_KEY_LEFT_PRESS     0x15010082u
+#define OVL15_KEY_RIGHT_PRESS    0x15010072u
```

`src/a7c-menu-overlay/src/ovl24-keys-fix2/ovl22_bridge.c`：

```diff
-    case ACT_LEFT:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_RIGHT;
-    case ACT_RIGHT:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_LEFT;
+    case ACT_LEFT:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_LEFT;
+    case ACT_RIGHT:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_RIGHT;
...
-        if (act->type != ACT_ENTER && act->type != ACT_LEFT) return 0;
+        if (act->type != ACT_ENTER && act->type != ACT_RIGHT) return 0;
```

其余是注释/差异上下文。完整原始 fix1→fix2 diff 见 [evidence/fix2-source.diff](../evidence/fix2-source.diff)；构建脚本相对 fix1 的差异见 [evidence/fix2-builder.diff](../evidence/fix2-builder.diff)。`menu_model.c`、widget/数字/图标、ABI 核心、页面定义、`ovl22_backend.c`、`ovl21_native.c`、`page_*` 未改；pack 字节不变。

**不能只把宏换回去而保留 fix1 bridge 补偿**：那会把已校正的 ACT 再交换一次，形成双重交换。fix2 同时撤销补偿，因此 bridge 与 `menu_apply()` 终于消费同义 canonical ACT。这个反例必须有测试；离线真值表负对照能抓住。

## 4. 验证证据

### 4.1 主机真值表（真实 `menu_model.c` / 真实头文件）

[tests/test_keys_truth_table_host.c](../tests/test_keys_truth_table_host.c) 以物理按码 `0x72=RIGHT`、`0x82=LEFT` 为唯一输入，从真实 `menu_state_init`/`menu_apply` 验证：

- fix2：**22 项断言全部通过**；父级 `RIGHT` 展开、`LEFT` 折叠，能在 gateway 行区分 LEFT 折叠和 RIGHT 进入。
- 故意还原 fix1 方向常量（同一真实测试）：立即 `FAIL physical constant names are still inverted`，非零退出，负对照被抓到。

可复现脚本：[scripts/run_host_truth_test.sh](../scripts/run_host_truth_test.sh)（在 WSL/Linux 上用外部 `CC` 编译，不需要相机）。
本次打包实际运行输出：[evidence/host-truth-test.log](../evidence/host-truth-test.log)。
历史记录：[evidence/host-test-fix2.txt](../evidence/host-test-fix2.txt)、[evidence/host-test-counterexample-fix1.txt](../evidence/host-test-counterexample-fix1.txt)。

### 4.2 QEMU（已有离线结果，不是新实机证据）

fix2 的 QEMU harness 只用物理八位事件码 `k15010072` / `k15010082` 等，不再接受 left/right 语义别名；与旧 fix1 observer 的关键区别是它不会再用错误的名字“猜方向”。主场景 `keys_fix2_hub_list`：

- 29 条 press 与 29 条命令一一配对，`RC=0`；无 left/right 别名命令。
- `PAGE_DISPATCH in = [4,4,3,3,4,3,3,4,3,3]`，`depth = [2,2,1,0,2,1,0,2,1,0]`；rc 枚举包含 `PUSHED`、`ITEM_ACTIVATED`、`POPPED`、`NATIVE_FALLBACK`。
- `GATEWAY` / `PAGE_OPEN` 共 3 次（初始 + 两次重入）；0x72 从未产生 `in=3`，0x82 从未产生 `in=4`，方向反转检查 0。
- `04-gateway-level2` 帧指纹 `38a0f9c451acde4f` 与 fix1 同状态一致；00–03 帧 raw SHA 与 fix1 official 一致（渲染源码逐字节未改）。
- 其他 8 类目（cat0–cat7）用 fix2-custom initrd 与 fix1 同环境基线对比，**8/8 稳定帧 raw SHA-256 一致**；这验证“方向恢复 canonical，而图形内容不变”，不是新增加 UI。

原始摘要与机器可读结果：[evidence/keys-truth-table-audit.json](../evidence/keys-truth-table-audit.json)、[evidence/other-columns-regression.json](../evidence/other-columns-regression.json)、[evidence/qemu-summary.json](../evidence/qemu-summary.json)。完整 QEMU 日志/大图不随本包分发（见证据索引）。

### 4.3 源码重建

本次使用现成离线 ARM cross-toolchain（外部路径通过 `ARM_GCC` 传入）从仓库中完整源码重建 `build_ovl24_keys_fix2.sh` 的 `mod` 目标：

- 重编 mod = **104760 B / `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6`**，与交付 `assets/mod/MenuOverlay.mod` 逐字节相同。
- `mod_audit.json`：`ok=true, errors=[]`，code 104224 B / FNV `62a2a1be`，BSS 491520，RLC1 2/88，所有对象/最终 ELF prohibited relocs=0。
- 记录：[evidence/rebuild-mod.log](../evidence/rebuild-mod.log)、[evidence/rebuild-result.json](../evidence/rebuild-result.json)。

构建说明：[src/README.md](../src/README.md)。原始构建日志的去本机路径副本：[evidence/build-fix2.sanitized.log](../evidence/build-fix2.sanitized.log)。

## 5. 边界

- 以上是**源码、主机、QEMU 离线证据**。fix2 未在本任务中实机部署，不能写成实机验证或 GO。
- 机主新目验按 [ACCEPTANCE.md](ACCEPTANCE.md)：父级/hub/单 A 的 RIGHT/LEFT、重入、1–5/UI 不回归、其他原厂栏目 canonical、只测 A；不测 progress/adjust，不遍历所有只读项，不做破坏性资源测试，不测触控。
- 其他 7 个原厂栏目的方向恢复是共享 mapper 根因修复的有意结果；视觉状态保持与 fix1 相同。
