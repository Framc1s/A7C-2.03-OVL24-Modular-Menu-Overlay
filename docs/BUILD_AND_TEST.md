# 构建、测试与可复现范围

> 本发布包只做**本地文件构建/主机测试**。不连接相机、USB、SD 卡或驱动；不运行 install、认证、`StopSenser` 或任何部署脚本。  
> 本次整理机：Windows + WSL Ubuntu 24.04，GCC 13.3.0；ARM 重建用 WSL 内 `arm-linux-gcc (Buildroot 2020.08 / GCC 9.3.0)`，Python 3.12（包内不附工具链）。

## 1. 包里可复现什么

| 级别 | 内容 | 本包是否完整支持 |
|---|---|---|
| A | 发布完整性校验 | 是：`tools/verify_release.py` + `SHA256SUMS` |
| B | ABI v1.1 主机测试（mock-a/b、旧源码重编 legacy、strict 反例） | 是：需要 C99 GCC/Clang；按 §3 |
| B2 | fix2 按键主机真值表（真实 `menu_model.c` + 物理按下码 + fix1 负对照） | 是：需要 bash、C 编译器、python3；按 §3.4 |
| C | 从公开 fix2 源码重建 mod | 条件：需要 ARM GCC binutils + Python 3，并先用 §5 在本地生成两个被移除的官方衍生头；缺表时编译会报缺头，生成后再构建 |
| D | 重新生成两个紧凑几何表 | 是：`tools/gen_rail_masks.py` 需 Pillow 与合法本地参考帧；`tools/gen_badge_digits.py` 需 NumPy 与合法本地 raw。输入/输出均不随包、不上传，按 §5 |
| E | 重新跑 QEMU/实机 | **不随包**：需要本地合法官方输入、QEMU rootfs/initramfs 套件和专用环境；本公开版不含任何 QEMU/实机位图，只有文字/JSON 摘要，按 §6 |

原工作区中旧版 OVL24 的 live deploy runner/guard、驱动恢复脚本、测试资源和大 QEMU 运行树均未打进本包；不要用本包伪造这些输入。

## 2. 从公开 fix2 源码重建 mod

源码树包含构建脚本所需的 fix2 fork 文件、ABI 实现、汇编入口、softfp stub，以及**最小 MLV2 打包/链接依赖**：`work/sony-a7c-lut-and-menu/fw202_src/mlv2/{pack_smod.py,mod_v2.ld,reference_layout_a7c203.txt,NOTICE}`。无需联网。ARM 交叉工具链不在包内，且 fix2 builder 要求由环境显式提供 `ARM_GCC`。

**先完成 §5 的本地生成**。公开版不包含 `ovl15_icon_masks.h` 与 `ovl24_badge_digit_rects.h`；缺任一个时编译会报告缺头。生成的表只留在你的本地 checkout，已被 [.gitignore](../.gitignore) 排除，**不要提交或上传**。

在发布目录根执行，例如在 WSL/Linux（**建议将 `OVL24_BUILD_OUT` 指到发布目录之外的临时目录**，避免 `build/` 落进发布树）：

```bash
cd source/a7c-menu-overlay

# 路径示例：换成你自己的 ARM GCC binutils 安装目录
export ARM_GCC=/path/to/arm-linux-gcc/bin/arm-linux-gcc
# 可选：ARM_LD / ARM_NM / ARM_OBJDUMP / ARM_READELF 指向同目录同名工具
export OVL24_BUILD_OUT="$(mktemp -d)/ovl24-fix2-mod"

bash build_ovl24_keys_fix2.sh mod
sha256sum "$OVL24_BUILD_OUT/MenuOverlay_ovl24_parent_context.mod"
wc -c "$OVL24_BUILD_OUT/MenuOverlay_ovl24_parent_context.mod"
cat "$OVL24_BUILD_OUT/mod_audit.json"
```

**本次已在公开 fix2 源码上实测**（在 WSL 的 `/tmp` 临时副本中补齐两个本地合法生成头，外部 ARM GCC 9.3.0 连续构建两次，退出 0）：两次输出逐字节相同：

```text
104760  bytes
2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6
FNV-1a-32 = 90e1e169
```

`mod_audit.json` 为 `ok=true, errors=[]`；ELF 硬门：`code=104224`、`BSS=491520`、`code+BSS=595744 < 614400`；所有对象/最终 ELF 禁用重定位 0、最终 ELF 无重定位节；RLC1 2 libs / 88 relocs。脱敏构建日志见 [evidence/fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log)，机器可读摘要见 [evidence/fix2-rebuild-and-bundle.json](../evidence/fix2-rebuild-and-bundle.json)、[evidence/fix2-mod-audit.json](../evidence/fix2-mod-audit.json)。

> fix2 builder 的默认输出目录是 `$ROOT/../../build/fix2-mod`（相对 `source/a7c-menu-overlay` 即发布根下的 `build/`）。本次用临时副本并把 `OVL24_BUILD_OUT` 指定到发布树外；**生成物/构建目录均未进入发布树或 ZIP**。若你选择默认输出，请自行确保该本地目录不被提交或打包，并清理后再运行 `verify_release.py`。

常用目标只支持 `mod`；若缺少工具链/源码会立即报错退出（非 0），不要绕过硬门或修改校验脚本。**fix2 源码对应 `104760 B / 2210e24a…c189b6`，不是 fix1 `104772 B / 89b4c047…df085e`，也不是旧版 `103620 B / 43d7c54c…af658`。**

bundle 不是从公开树可重建的对象（core/req/guard 是逐字节复用的既有链段，本包不附二进制）。本次只在私有 fix2 部署输入中只读核对：`core(0,11032) || req(11032,1168) || guard(12200,13436) || mod(25636,104760)` 串联得到 `130396 B / b0154d00…aa82a9`，pack 仍 `84032 B / 55b4ccba…938fc`。详细钉值见 [evidence/fix2-truth-table.md](../evidence/fix2-truth-table.md) §6。

## 3. ABI v1.1 主机测试

在发布目录根执行。以下命令全部使用相对路径；如使用 WSL，只需从你挂载到 WSL 的位置进入该目录，不要写死机主目录：

```bash
OUT="$(mktemp -d)/a7c-ovl24-abi-out"
PAGE_ABI_OUT="$OUT" bash source/a7c-menu-overlay/tests/page_abi/run_host_tests.sh
```

> **安全提示**：测试脚本开头会 `rm -rf "$OUT"`。`PAGE_ABI_OUT` 必须是可随意删除的临时目录，**不要**设为发布目录、源代码目录、主目录或任何需要保留的路径。建议每次使用新 `mktemp -d` 子目录。脚本需要 C99 编译器（优先 `gcc`，否则 `CC`/`ZIG`）；不需要网络、相机或 SD。想保留输出供阅读，用上面的 `OUT` 并把它放在临时工作区。

### 3.1 本次（fix2 同步后）实跑结果

- `mock-a`：`RESULT: PASS (968 checks)`；`mock-b`：`RESULT: PASS (968 checks)`；A/B 归一化输出一致，A 重跑逐字节一致；无堆分配符号引用。
- 旧源码 + 冻结 v1.0 头重编：`old_objects_failures=0`；其 legacy trace 与 `frozen_v1_0/legacy_trace_baseline_a.txt` **逐字节相同**。
- 同一旧源码以 strict minor=1 重编的反例：`strict_rejects_failures=0`，旧式绘制被 strict 拒绝。
- 输出末尾：`ALL PAGE_ABI HOST TESTS PASSED (mock-a + mock-b; same page fixtures; no heap allocator symbols)`；退出码 0。
- 完整输出见 [evidence/fix2-public-abi-host-tests.log](../evidence/fix2-public-abi-host-tests.log)。上一轮 fix1 发布时的同内容日志（[release-host-tests.log](../evidence/release-host-tests.log) 等）保留为历史，本次未改写它们。

**对测试脚本做的发布副本变更**（自 fix1 公开版以来保持）：原脚本无条件直链 4 个预编译冻结 v1.0 `.o` 做 `old_binary_objects`；这些 Windows COFF 对象内嵌原构建机的绝对路径，而且只适配特定工具链，故**未纳入发布包**。发布副本在四个 `.o` 缺席时明确打印 `SKIP frozen precompiled-object link...`；仍执行并检查旧源码重编、legacy trace、strict 反例和 968 checks 主体。原环境历史报告记录过预编译对象直链 PASS，但本发布包**没有**重跑该项，也不对该二进制兼容作外推。源码语义/测试用例未改，只改了测试驱动中与夹具可用性相关的分支。

### 3.2 运行器选项

- `CC='gcc'` 或 `CC='clang'` 指定 C 编译器；原环境还用过 `zig cc`，本包未附 zig。
- `PAGE_ABI_SANITIZE=1` 可请求 ASan/UBSan 构建（原环境报告 968 checks 亦通过，本发布包未复跑 sanitizer 版本）。
- `PAGE_ABI_OUT=<临时目录>` 必须显式设为可丢弃目录，见上。

### 3.3 历史静态审计快照（本包不重跑）

[evidence/static-audit.json](../evidence/static-audit.json) 是原 fix1 `static_audit.py` 的输出快照（`ok=true`、56 项检查、`errors=[]`）；它需要原工作台的固定资产/脚本集，本发布包没有带旧 runner/私有资产，因此**未在发布包中重跑**，仅作为历史证据保存。fix2 公开包自身完整性由 [RELEASE_AUDIT.md](../RELEASE_AUDIT.md) 和 `verify_release.py` 覆盖。

### 3.4 fix2 按键真值表主机测试

在发布目录根执行（需要 bash、C 编译器、python3；没有相机/USB）：

```bash
bash source/a7c-menu-overlay/tests/keys_fix2/run_host_truth_test.sh
```

- 正例使用 fix2 的真实 `menu_model.c`/`menu_grid_data.c` 与 `ovl15_fullmenu.h`，唯一输入是物理按下码：`PASS OVL21 parent context ... (22 checks)`。
- 负对照只在临时头副本中把两个方向常量还原为 fix1，`FAIL physical constant names are still inverted`，退出码非 0 被抓到（`NEGATIVE_CONTROL_CAUGHT rc=1`），最后 `HOST_TRUTH_TEST PASS`。
- 本次输出见 [evidence/fix2-host-truth-test.log](../evidence/fix2-host-truth-test.log)。该测试**不**验证“只改宏但保留 bridge 补偿”；fix2 源码已同时撤销补偿。

## 4. 只读 pack 判定工具自检

[tools/check_pack_update.py](../tools/check_pack_update.py) 不访问相机/驱动、不写文件。你有本地合法 pack 时可在主机侧做**决策**（不是写入）：

```bash
python tools/check_pack_update.py \
  --candidate <本地候选 a7c2_ui.pack 的路径> \
  --expected-new-size 84032 \
  --expected-new-sha256 55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc \
  --observed-old-size 84032 \
  --observed-old-sha256 55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc \
  --allowed-old 84032:55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc
```

输出 `REUSE_EXISTING` 仅表示新/旧 pin 相同可校验后复用；其它情况应返回相应 STOP/决定。fix2 的 pack 与旧/fix1 相同（未写）。真正的 pack 写入/替换只可由另行授权、已审查的部署链进行（见 [INSTALL.md](INSTALL.md)）。

## 5. 两个本地几何表（不随包；从自己的合法输入生成）

这两个文件是 fix1 与 fix2 编译所需，但属于**官方像素/截图衍生内容**，最终审查已把它们移出公开树。输入和输出都不随包、**不得上传到 GitHub/Issue/Release**；仅在本地 checkout 生成供自己构建。若你没有合法、可核验的输入，就停在这一步，不要从他人的备份/网盘下载。

### 5.1 `ovl15_icon_masks.h`：轨迹矩形表

由 [tools/gen_rail_masks.py](../tools/gen_rail_masks.py) 从你自己的 **640×480 合法参考帧**生成（历史参考页 566）。需要 Python 3 与 Pillow。生成器做阈值分割与矩形覆盖；参考图、原厂瓦片/图标像素不随发布包：

```bash
python tools/gen_rail_masks.py \
  --ref <本地有权使用的 640x480 参考帧.png> \
  --out source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl15_icon_masks.h
```

输出应显示 `rail_rects=304 bot_rects=46 factor=0.35`，且数据布局与清理前的 304/46 个矩形相同。生成器来自项目自己的旧 helper，已删除其中内嵌的完整结果常量、绝对路径和旧工具名默认值；只保留算法并强制显式传入本地输入/输出。

### 5.2 `ovl24_badge_digit_rects.h`：1–5 数字矢量回退表

由 [tools/gen_badge_digits.py](../tools/gen_badge_digits.py) 从合法本地解码 RGBA4444 数字 raw 生成。输入是**不在本包内**的官方解码 raw：

```text
<raw_dir>/g01_i0693.rgba4444   (digit 1)
<raw_dir>/g01_i0696.rgba4444   (digit 2)
<raw_dir>/g01_i0697.rgba4444   (digit 3)
<raw_dir>/g01_i0698.rgba4444   (digit 4)
<raw_dir>/g01_i0699.rgba4444   (digit 5)
<raw_dir>/g01_i0700.rgba4444   (digit 6)
<raw_dir>/g01_i0701.rgba4444   (digit 7)
```

每个恰好 27×27×2 = 1458 B。仅在你有权使用这些本地输入时，安装 NumPy（本包不附，上游 BSD-3-Clause）后运行：

```bash
python tools/gen_badge_digits.py \
  --raw-dir <本地合法 raw 目录> \
  --out source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl24_badge_digit_rects.h \
  --audit <临时输出目录>/badge_digits_audit.json
```

脚本会检查精确长度，按 coverage≥0.5 生成矩形，并断言重建掩码与阈值掩码相等；同一输入输出确定。不要从非官方/他人备份下载受限原厂字体或 raw；从你拥有使用权的 ILCE-7C/相应官方资源在本地按公开工具提取，别把提取物提交到公开仓库。6–7 仅生成几何。此前在审查临时目录用本机原始输入重跑，119 个非零矩形（1→5、2→14、3→13、4→9、5→9、6→17、7→7）与清理前表完全一致；第一行注释为 `tools/gen_badge_digits.py`。本次 fix2 重建使用本机既有合法生成头，仅复制到工作区外临时副本，生成物未写回公开包。

### 5.3 再构建

两个头都生成到本地 checkout 后，回到 §2 执行 builder。它们已被 `.gitignore` 排除；`git status` 不应出现这两个文件。构建后 `build/` 也只留本地。fix2 公开版的临时副本重建结果见 [RELEASE_AUDIT.md](../RELEASE_AUDIT.md) 与 [evidence/fix2-public-rebuild.log](../evidence/fix2-public-rebuild.log)。

## 6. QEMU / 实机证据为何不随包

- QEMU 运行需要原厂 rootfs/内核/initramfs、官方字体/资源 pack、注入字体、`ui-observe` 等，以及数十万文件的运行目录；其中含大量原厂字节/受限资产与隐私路径。历史 full-run 目录与 4.62 GiB 全交接包**不属于**本发布包。
- 最终公开版**不保留任何截图、联系表、照片或 diff mask 图片**；仅保留文字说明、统计字段、[fix1-qemu-analysis.json](../evidence/fix1-qemu-analysis.json) 的 fix1 历史数值摘要，以及 fix2 的 [fix2-truth-table.md](../evidence/fix2-truth-table.md)、[fix2-qemu-summary.json](../evidence/fix2-qemu-summary.json)、[fix2-keys-truth-table-audit.json](../evidence/fix2-keys-truth-table-audit.json)、[fix2-other-columns-regression.json](../evidence/fix2-other-columns-regression.json)。QEMU 仍不能在无本地合法环境时重跑。
- fix2 的 QEMU 主场景 `keys_fix2_hub_list`：27/27 checks；29 条物理 press 配对；`PAGE_DISPATCH in=[4,4,3,3,4,3,3,4,3,3]`、`depth=[2,2,1,0,2,1,0,2,1,0]`；gateway 3 次；方向反转 0；8/8 其他栏目稳定帧与 fix1 同环境基线一致。**QEMU 是软件证据，不是实机。**
- 实机结论：**fix2 当前**依据机主 2026-12-21 17:54 +08:00 的明确反馈“现在测试通过了”；本次没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节。**fix1 历史**：07:40 机主确认已安装、UI 与 1–5 数字徽记无问题，但左右键失败；07:27 更新部署为 host no-return，无 install 回执。任何新实机写入都另按 [INSTALL.md](INSTALL.md) 获授权。
- 若要新增 QEMU 证据：在受控离线环境重建独立 initramfs（勿改真实 `Backup.bin`/相机语言），使用原厂字体与自定义字体两组；保留全部过渡帧/完整日志，做布局、父菜单遮挡、非目标回归和生命周期检查；**不要**用 injected 字体替代原厂字体环境。QEMU 永远是软件证据，不是实机结论。

## 7. 依赖与许可

- 本包不附 GCC/Clang/ARM 工具链、QEMU、Python、NumPy、Pillow、Zadig、libusb-win32、pyusb、libusb_package 或任何驱动/固件。使用者按其自身许可从上游取得。
- 四个 MLV2 打包/链接支持文件来自 ivica00/bionz-x-research 的 MIT（经 tinthien 快照），版权/许可原文保留在 [LICENSES/](../LICENSES/)；项目原创部分的 PolyForm 与第三方/Sony 边界见 [NOTICE.md](../NOTICE.md)、[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)。项目 PolyForm 声明不把 MIT 文件改装成非商业许可。
- 本包只做文件处理；没有对相机、驱动、SD 或系统分区执行任何命令。
