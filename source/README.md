# 源码快照说明（fix2）

本目录是 `a7c-menu-overlay/` 的**精选公开子树**，整理日期 2026-12-21。当前源码对应 **OVL24-fix2**：在用户本地补齐两个合法生成的几何表后，可从本树重建 `104760 B / 2210e24a…c189b6` 的 fix2 mod；ABI v1.1 主机测试与 fix2 按键真值表主机测试无需这些表即可直接复跑。它不是完整历史仓库，也不含可部署二进制或官方素材。

## 内容

```text
source/a7c-menu-overlay/
├── build_ovl24_keys_fix2.sh              # fix2 独立 builder（需显式 ARM_GCC；输出可用 OVL24_BUILD_OUT 指定）
├── build/include/gnu/stubs-soft.h        # softfp 编译桩
├── src/
│   ├── ovl24-keys-fix2/                  # fix2 fork 源码/头/说明（两个官方衍生表已移除，须本地生成）
│   ├── page_abi/                         # ABI v1.1 头 + host 参考实现
│   ├── overlay5a_api.S, overlay_api.h    # 构建所需共享汇编/头
│   └── ovl5_trace.h, ovl5d_api.h
├── tests/page_abi/                       # ABI 主机测试：fixtures/mocks/frozen 头/基线；不含 .o
├── tests/keys_fix2/                      # fix2 物理码真值表 C 测试与负对照 runner
├── tools/ovl24/                          # builder 调用的 layout/audit 工具
└── work/sony-a7c-lut-and-menu/fw202_src/mlv2/
    └── pack_smod.py, mod_v2.ld, reference_layout_a7c203.txt, NOTICE
```

## 来源、同步与发布副本变更

- **fix2 源码同步**：`src/ovl24-keys-fix2/` 取自私有 fix2 部署仓库的同一路径（`src/a7c-menu-overlay/src/ovl24-keys-fix2/`），逐文件复制后**仅排除** `ovl15_icon_masks.h` 与 `ovl24_badge_digit_rects.h` 两张官方衍生几何表；这两张表仍不随公开包。公开目录不再保留 fix1 fork；fix1 的差异与历史证据仍在根 `evidence/` 中。
- **5 行语义修复**（完整 diff 见 [evidence/fix2-source.diff](../evidence/fix2-source.diff)）：
  - `ovl15_fullmenu.h`：两个物理键常量修正为 `LEFT=0x15010082`、`RIGHT=0x15010072`（2 行）；
  - `ovl22_bridge.c`：`map_action()` 的 `ACT_LEFT→PAGE_INPUT_LEFT`、`ACT_RIGHT→PAGE_INPUT_RIGHT`（2 行，撤销 fix1 补偿）；
  - `ovl22_bridge.c`：gateway 条件接受 `ACT_RIGHT`（或 ENTER）而不是 `ACT_LEFT`（1 行）。
  - 其余为注释/上下文；`ovl15_fullmenu_mod.c` 的 mapper、`menu_model.c`、UI/字体/数字/图标实现、ABI 核心、页面、`ovl22_backend.c`、`ovl21_native.c` 与 fix1 逐字节相同。**不能只还原宏而保留 bridge 补偿**，否则会双重交换。
- **builder**：`build_ovl24_keys_fix2.sh` 与私有 fix2 builder 逐字节相同（见 [evidence/fix2-builder.diff](../evidence/fix2-builder.diff)）；它要求显式 `ARM_GCC`（或等价交叉编译器），可选 `ARM_LD/ARM_NM/ARM_OBJDUMP/ARM_READELF` 覆盖、`OVL24_BUILD_OUT` 指定输出目录（默认 `../../build/fix2-mod`，即发布根下 `build/`，不建议留在发布树）。它不会自动检查两个被移除的表，缺表时编译报缺头；请先按 [docs/BUILD_AND_TEST.md](../docs/BUILD_AND_TEST.md) §5 本地生成。
- **共同文件同步**：`src/overlay_api.h` 的注释与 `src/page_abi/README.md` 的发布说明与私有 fix2 版本一致（去除对未随包私有报告路径的引用）。`build/include/gnu/stubs-soft.h` 为 fix2 构建所需，已纳入公开树。
- **公开版保留的测试/说明改动**：`tests/page_abi/run_host_tests.sh` 因 4 个预编译冻结 `.o` 含构建机绝对路径且是特定 Windows COFF 目标，发布包排除它们；脚本在它们缺席时明确 `SKIP` 预编译对象直链，仍运行旧源码重编 legacy 对比/基线、strict 反例和 mock-a/b 968 checks。测试逻辑/断言未变。`src/ovl24-keys-fix2/README_OVL22.md` 在顶部与 Q11/Q12/demo 描述保留发布时说明，并将 builder/版本措辞更新为 fix2。
- **新增按键测试**：`tests/keys_fix2/test_keys_truth_table_host.c` 与 `run_host_truth_test.sh` 是 fix2 的物理按下码真值表测试（22 checks）及负对照；公开副本只调整了相对路径与注释，逻辑与私有 fix2 主机测试一致。本次实跑输出见 [evidence/fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log)。
- **保留的四个 MLV2 MIT 文件**：`work/.../mlv2/` 仅保留重建 mod 所需的最小 MIT 打包/链接文件及其 `NOTICE`，不是完整 MLV2/core；不要把本子树当原项目全仓。
- **隐私/许可清理（自 fix1 起保持）**：`ovl15_icon_masks.h` 与 `ovl24_badge_digit_rects.h` 不随公开子树；请用 [tools/gen_rail_masks.py](../tools/gen_rail_masks.py) 与 [tools/gen_badge_digits.py](../tools/gen_badge_digits.py) 在本地生成后构建；不得上传生成物。公开包不含私有部署 runner、host runtime、watchdog、完整 host runtime、二进制资产或官方输入。

## fix2 源码与 pin 对应

- 本次在**工作区外临时副本**中，仅向该副本放入本机合法生成的两张几何头，用外部 ARM GCC 9.3.0 连续构建两次；两次输出逐字节相同且等于 fix2 pin：

```text
mod size   = 104760 bytes
mod sha256 = 2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6
FNV-1a-32  = 90e1e169
mod audit  = ok=true, errors=[]
```

- ELF 硬门：code 104224、BSS 491520、code+BSS 595744 < 614400；RLC1 nlib=2 / nrel=88；禁用重定位 0。记录见 [evidence/fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log)、[evidence/fix2-rebuild-and-bundle.json](../evidence/fix2-rebuild-and-bundle.json)。
- fix2 的 bundle 为 `130396 B / b0154d00…aa82a9`、pack 仍 `84032 B / 55b4ccba…938fc`；本包不分发这些二进制，只在私有 fix2 输入中核对 pin。哈希表见 [README.md](../README.md) 与 [RELEASE_MANIFEST.json](../RELEASE_MANIFEST.json)。
- 更具体的测试、构建命令与结果在 [docs/BUILD_AND_TEST.md](../docs/BUILD_AND_TEST.md) 与 [evidence/fix2-truth-table.md](../evidence/fix2-truth-table.md)；来源/许可见 [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) 与 [LICENSES/](../LICENSES/)。

## 文件识别

- fix2 逻辑改动 anchors：`ovl15_fullmenu.h` 的 `OVL15_KEY_LEFT_PRESS`/`OVL15_KEY_RIGHT_PRESS`；`ovl22_bridge.c` 的 `map_action()` 与 gateway 条件。
- 保留的 fix1 功能 anchors（fix2 未改）：`overlay_widget_fullmenu.c` 的只读字体探测与 `fm_draw_tab_badge_digit_vector`；`overlay_widget_fullmenu.h` 的 panel 常量；本地生成的 `ovl24_badge_digit_rects.h`。
- 原本地 fork 中的两张官方衍生几何表仍被排除；当前数量/哈希以 [RELEASE_MANIFEST.json](../RELEASE_MANIFEST.json)/[SHA256SUMS](../SHA256SUMS) 为准。
- 构建/测试不要提交 `build/`、`__pycache__`、`.o`、`.exe` 或下载来的官方输入；根 `.gitignore` 已忽略这些常见产物和两张本地生成表。
