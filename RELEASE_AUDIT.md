# 发布隐私与许可审计（fix2 公开整理版）

> 审查对象：`a7c-github-release-20261221/` 及同名 ZIP　｜　日期：2026-12-21　｜　范围：只读检查现有公开树、同步 fix2 公开源码与文本证据、更新文档/清单，随后本地复验；**没有访问相机/USB/驱动，没有部署，没有公开发布**。  
> **文件发布门禁：GO（仅指整理后的这一保守公开范围，不是法律意见、不保证无侵权，也不是部署授权）。**  
> **fix2 实机状态：机主于 2026-12-21 17:54 +08:00 明确反馈 fix2“现在测试通过了”；本包据此记录 fix2 的实机验收结论。** 本次输入没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节，本包不补写；fix2 的通过仅依据该机主报告。**fix1 为历史**：已实际安装，机主 07:40 目验 UI 与 1–5 数字徽记无问题，但物理左右键仍反（RIGHT 返回上一级、LEFT 进入下一级），fix1 整体不是实机 GO；其 07:27 更新部署发出唯一一次 install 后 60.1 s host no-return，没有主机 install 回执（当刻相机侧 unknown），安装成功由机主冷启后目验闭合。更早 00:19 的 fix1 首次尝试在 F5 安装前停止（`install=0`）只是历史。

## 1. 本次 fix2 更新：范围与变化

- **版本与状态文字**：全树把“当前版本”从 fix1 更新为 **fix2**；按机主 17:54 反馈写 fix2 实机“测试通过”。删除了上一版把 fix1 写成“分析中/停止部署/整体未通过”的**当前态**表述（这些只作为 fix1 历史事实保留）；fix1 的 UI/1–5 通过但左右键失败、fix1 的 no-return 与无回执边界、旧版两个回归及 fix1 00:19 F5 停止记录**原样保留为历史**，未改写历史证据文件。
- **源码同步**：公开源码 fork 由 `source/a7c-menu-overlay/src/ovl24-parent-context-fix1/`（fix1）替换为 `source/a7c-menu-overlay/src/ovl24-keys-fix2/`（fix2）。新 fork 的 54 个文件与私有 fix2 仓库同名路径逐字节一致，**只排除** `ovl15_icon_masks.h` 与 `ovl24_badge_digit_rects.h` 两张本地合法生成的官方衍生几何表（它们仍在私有 fix2 输入中存在，但从不进入公开树）。fix1 fork 和旧 `build_ovl24_parent_context_fix1.sh` 从当前源码树移除；fix1 的脱敏 diff 与历史构建日志保留在 `evidence/`。
- **5 行语义修复**（完整差异 [evidence/fix2-source.diff](evidence/fix2-source.diff)，4,932 B）：
  1. `ovl15_fullmenu.h`：`OVL15_KEY_LEFT_PRESS` `0x15010072u→0x15010082u`、`OVL15_KEY_RIGHT_PRESS` `0x15010082u→0x15010072u`（2 行）；
  2. `ovl22_bridge.c` `map_action()`：`ACT_LEFT` 返回 `PAGE_INPUT_LEFT`、`ACT_RIGHT` 返回 `PAGE_INPUT_RIGHT`（2 行，撤销 fix1 补偿）；
  3. `ovl22_bridge.c` gateway：进入条件从接受 `ACT_LEFT` 恢复为接受 `ACT_RIGHT`（1 行）。
  其余为注释/上下文。根因是共享 event→ACT 映射从源头把物理 RIGHT/LEFT 写反；fix1 只在 ABI 页面 bridge 路径补偿，父级/其他原厂栏目仍反。fix2 同时修正源头、撤销补偿、恢复 gateway canonical；不能只改宏而保留补偿（会双重交换）。
- **同步的构建/测试文件**：新增私有 fix2 的 `build_ovl24_keys_fix2.sh`（与私有一致）、`build/include/gnu/stubs-soft.h`（编译桩）；`src/overlay_api.h` 与 `src/page_abi/README.md` 采用私有 fix2 的去私有引用版。`tests/keys_fix2/test_keys_truth_table_host.c`、`run_host_truth_test.sh` 为新增公开物理码真值表测试（22 checks + 仅还原 fix1 常量的负对照），逻辑同私有 fix2 主机测试，仅调整相对路径/注释。`tests/page_abi/` 的公开版 SKIP 预编译 `.o` 约定保持不变。
- **新增/更新的公开证据**：`fix2-source.diff`、`fix2-builder.diff`、`fix2-truth-table.md`、`fix2-host-truth-test.log`、`fix2-keys-truth-table-audit.json`、`fix2-other-columns-regression.json`、`fix2-qemu-summary.json`、`fix2-mod-audit.json`、`fix2-public-rebuild.log`、`fix2-rebuild-and-bundle.json`、`fix2-public-abi-host-tests.log`。这些都是文本/JSON 或脱敏构建日志，不含二进制、私有 runner、host runtime、个人日志、图片或生成表。原 fix1/旧版证据文件不改。
- **全树文档**：`README.md`、`docs/STATUS.md`、`docs/EVIDENCE.md`、`docs/INSTALL.md`、`docs/SAFETY.md`、`docs/TROUBLESHOOTING.md`、`docs/ARCHITECTURE.md`、`docs/BUILD_AND_TEST.md`、`docs/EXTENDING.md`、`docs/CONTRIBUTING.md`、`docs/PAGE_ABI_V1.1.md`、`VISUAL_SPEC.md`、`source/README.md`、`evidence/README.md`、`assets/README.md`、`.gitignore` 已同步；固定 pin 表更新为 fix2 当前值 + fix1/旧版历史值。`NOTICE.md`、`THIRD_PARTY_NOTICES.md`、`LICENSES/` 的许可/归属文本未改。
- **清单与发布物**：`RELEASE_MANIFEST.json`、`SHA256SUMS`、ZIP 及其 sidecar 重建。当前树 **175 个 payload + 2 个元数据文件 = 177 个文件**；分类：`assets 1`、`docs 21`、`evidence 28`、`meta 1`、`source 119`、`tools 5`。上一轮 fix1 清理版为 161 payload / 163 文件；新增的是 fix2 源码/测试/证据/构建桩，减少的是旧 fix1 fork 与旧 builder（净 +14 文件）。最终字节数以 [RELEASE_MANIFEST.json](RELEASE_MANIFEST.json) 的 `categories/package_totals` 为准；ZIP 大小/SHA-256 只在外部 sidecar，不在归档内自引。
- **没有带入**：私有部署仓库的 mod/bundle/pack/core/req/guard/launcher/watchdog 二进制、`scripts/deploy.ps1`、`firstlight_ovl24_fix2.py`、完整 `a7c_jiritsu.py` host runtime、USB 锁/驱动工具、个人 runs/日志或绝对路径；`assets/` 仍只有说明文件。这些仅用于私有部署，不属公开源码/证据快照。

## 2. 隐私、许可与素材检查（沿用保守政策）

1. **原创许可**：项目原创代码/测试/构建脚本/文档仍为 **PolyForm Noncommercial 1.0.0**；不是 OSI 开源许可。`LICENSE` 与 `LICENSES/PolyForm-Noncommercial-1.0.0.txt` 原样保留；不提供商授权、不暗示 Sony 隶属/赞助/背书。
2. **四个第三方 MLV2 文件**：`source/a7c-menu-overlay/work/sony-a7c-lut-and-menu/fw202_src/mlv2/{pack_smod.py,mod_v2.ld,reference_layout_a7c203.txt,NOTICE}` 保留各自可追溯到 ivica00/bionz-x-research 的 **MIT** 与原文；不把 MIT 文件改成 PolyForm。`LICENSES/` 的原文与 `THIRD_PARTY_NOTICES.md` 保留；tinthien/waisiwei、chanhf 的上游许可冲突未裁决，其冲突组件及无关许可副本仍排除。
3. **官方素材/衍生**：公开树与 ZIP **0 张图片**（18 张旧候选图仍只在未发布工作区；原因仍是 Sony 界面/机主版权与环境隐私，不是仅去 EXIF）。**不包含** `ovl15_icon_masks.h`、`ovl24_badge_digit_rects.h`、原厂字体 `.ttf`/`.ltt`、官方 raw、`a7c2_ui.pack`、固件、备份、`nflasha` 或可部署 mod/bundle；也不含可执行文件/ELF/dll/pyc/嵌套归档。原厂衍生表仅允许用户按 [docs/BUILD_AND_TEST.md](docs/BUILD_AND_TEST.md) §5 从自己的合法本地输入生成，输出被 [.gitignore](.gitignore) 排除且不得上传。
4. **隐私/凭据**：`tools/verify_release.py` 对 177 个文本文件（含 `.diff`、`.json`、`.log`、`.sh`、`build/include/gnu/stubs-soft.h`）扫描：Windows/WSL 用户目录、Unix home、AppData、file URI、主机名、私钥/token/API key/JWT、cookie/authorization、session/job id、UUID、真实 USB 实例后缀、复合 USB  chassis 实例、私有 IPv4/localhost 端口、邮箱及内部工作区/harness 标记均 **0 命中**；`fix2-public-rebuild.log` 中所有临时/工具链路径已用 `<build-temp>` / `<external-arm-gcc>` 替换。公开复现命令只使用占位符与 `/tmp` 临时目录。
5. **未发现额外公开权利依据**：新增的 fix2 证据是项目源码 diff、主机/QEMU 摘要、哈希与脱敏构建日志；未包含官方字体/raw/截图/几何表或私有部署实现的源码/二进制。许可状态与上一轮相同：**保守公开范围 GO，不是法律认证或对所有事实/权利的绝对保证**。

## 3. 可复现性与源码同步证明

- **固定源码哈希**：`source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl15_fullmenu.h` = `75ec4b3715bd473d4395c8718d6fb27230ed7ff5beda093c6c711d16b953d733`；`ovl22_bridge.c` = `53b9f89391ff78109c067a2b0dd663ab99cc703ad104756429b0a95ade602f8d`。公开 fork 与私有 fix2 同名文件逐字节一致（除明确不随包的两张生成表）；`ovl15_fullmenu_mod.c`、`menu_model.c`、`ovl22_backend.c`、`ovl21_native.c` 与 fix1/旧版相应未改文件保持原哈希（见 `RELEASE_MANIFEST.json.source_sync`）。
- **两次确定性重建（工作区外临时副本）**：把公开树复制到 `/tmp` 下的临时副本，只在副本内放入本机合法生成的两张头；用外部 WSL `arm-linux-gcc (Buildroot 2020.08 / GCC 9.3.0)` 连续两次执行 `build_ovl24_keys_fix2.sh mod`（`ARM_GCC` 显式传入，`OVL24_BUILD_OUT` 指向副本外临时目录），两次退出 0，模长/哈希均：

```text
104760 B
2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6
FNV-1a-32 90e1e169
```

  两次输出 `cmp` 逐字节相同，且 `mod_audit.json` 为 `ok=true, errors=[]`；ELF `code=104224`、`BSS=491520`、`code+BSS=595744 < 614400`；RLC1 2 libs / 88 relocs；所有对象/最终 ELF 禁用重定位 0、最终 ELF 无重定位节。记录见 [evidence/fix2-public-rebuild.log](evidence/fix2-public-rebuild.log)、[evidence/fix2-rebuild-and-bundle.json](evidence/fix2-rebuild-and-bundle.json)、[evidence/fix2-mod-audit.json](evidence/fix2-mod-audit.json)。**工具链、临时副本、生成头、输出对象/mod/ELF 均未进入发布树或 ZIP。**
- **bundle/pack pin 核对**：在私有 fix2 部署输入上只读确认 `core(0,11032)||req(11032,1168)||guard(12200,13436)||mod(25636,104760)` 串联为 `130396 B / b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9`（等于 fix2 bundle pin），`a7c2_ui.pack` 为 `84032 B / 55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc`（与旧/fix1 相同，未写）。**没有把这些二进制从私有仓库带到公开树**；公开清单只记钉值与布局。
- **主机/QEMU 测试（全部无相机/USB）**：
  - fix2 真值表 C 测试：正例 `PASS ... (22 checks)`；负对照还原 fix1 常量后 `NEGATIVE_CONTROL_CAUGHT rc=1`、`HOST_TRUTH_TEST PASS`（[evidence/fix2-host-truth-test.log](evidence/fix2-host-truth-test.log)）。
  - ABI v1.1 主机测试本次复跑：WSL Ubuntu 24.04 / GCC 13.3.0，退出 0；`mock-a`/`mock-b` 各 `PASS (968 checks)`，归一化 A/B 相同、A 重跑逐字节相同；旧源码重编 legacy PASS 且 trace 与 v1.0 基线逐字节相同；strict 拒绝旧式样 PASS；无堆分配符号；4 个预编译冻结 `.o` 未随包，明确 SKIP（[evidence/fix2-public-abi-host-tests.log](evidence/fix2-public-abi-host-tests.log)）。
  - fix2 QEMU 离线结果：主场景 27/27 checks、29 条物理 press 配对、gateway 3 次、方向反转 0、8/8 其他栏目稳定帧与 fix1 同环境基线一致；负对照 double-swap/错误 observer 被抓到。摘要与原始机器结果见 [evidence/fix2-truth-table.md](evidence/fix2-truth-table.md) 及 `fix2-*.json`。**QEMU 不是实机。**

## 4. 最终复验记录

以下为本次固定文件集后的最终复验（命令均在工作区/临时目录本地执行，不写发布目录以外状态，不触碰相机）：

| 检查 | 最终结果 |
|---|---|
| `python -B tools/verify_release.py` | **PASS**，退出 0；`payload_files=175 metadata_files=2 total_files=177`；`text_files_scanned=177 image_files_scanned=0 markdown_files=24 links_checked=245`；禁用后缀/目录/路径/二进制归档/隐私模式/图片元数据均 0；`SHA256SUMS` 176 项（175 payload + manifest）全匹配 |
| 逐项 SHA256 | `SHA256SUMS` 与 manifest.files、`categories`、`package_totals` 独立重算一致；包内无未列/缺失文件 |
| Markdown 相对链接 | 24 个 Markdown、245 个相对链接全部解析到包内现存文件；外部来源 URL 仅作公开归属 |
| 独立隐私/secret 扫描 | 复跑 fix2 私有脱敏扫描规则（带 `--root` 指向发布树、输出到临时文件）：0 命中；`verify_release.py` 全文本扫描隐私/凭据/内部标记亦 0；无真实 USB 实例后缀/私有绝对路径/个人数据 |
| 图片/二进制/素材 | 0 张位图；无 PNG/JPEG/GIF/WebP；无 ELF/PE/字体/压缩包/可部署后缀 magic；两张衍生表文件不存在；`assets/` 仅 README；无私有 runner/host runtime/watchdog |
| ZIP 完整性/一致性 | Python `zipfile.testzip()` 返回 `None`（CRC 全通过）；177 个条目均为单一顶层目录 `a7c-github-release-20261221/`；无目录逃逸/重复/符号链接/可执行位；解压到干净临时目录后与最终树逐字节（size+SHA-256）一致；sidecar 哈希与外部重算一致；按固定时间戳/排序/压缩参数的确定性重建再次得到相同 ZIP 字节与 SHA-256 |
| 历史证据 | 原 fix1/旧版证据文件、`evidence/source-fix1.diff`、fix1 构建/主机/QEMU 日志与旧版历史文字未删除、未改写；新增 fix2 文件清单与哈希见 manifest/files 与 SHA256SUMS |

> 注：上面所述独立隐私扫描、ZIP CRC/逐字节/确定性重建的具体命令输出与最终 ZIP 的字节数/SHA-256 由发布步骤记录在工作区根同名 `.zip.sha256` sidecar；归档不能内嵌自己的哈希。本轮没有把 ZIP 的最终 SHA-256 写回包内文件（否则会改变 ZIP 哈希）。

## 5. 仍需机主决定（不阻塞当前公开整理）

1. **保持当前保守范围（建议）**：现范围可按 [NOTICE.md](NOTICE.md) 公开。若要恢复 18 张旧候选图片、两张官方衍生几何表、任何 Sony 衍生素材或被排除的 tinthien/waisiwei/chanhf 组件，须先取得清晰可核验的权利许可/机主决定并重新审查；不要从原工作区直接加入。
2. **更宽松/商业许可**：项目原创为 PolyForm NC 1.0.0；若要商用或更宽松发布，需另行取得必要权利人许可。单改根 LICENSE 不消除 MIT 的既有权利，也不把 Sony 素材/被排除组件纳入。
3. **后续相机侧动作**：fix2 的实机状态已按机主 17:54 反馈记录；fix2 的具体安装方式/逐项复验详情本次未提供，保留为未知。任何后续版本、再次部署、进一步验收或卸载都由机主/主审另行决定，本包不含部署工具，也不构成部署授权。

## 6. 上一轮 fix1 清理审计摘要（历史）

- 清理前候选 187 个文件/2,693,784 B，旧 ZIP 1,687,278 B / `68436909…4b9c33`；最终 fix1 版为 163 个文件（161 payload + 2 meta）。本轮 fix2 更新后为 177 个文件（175 payload + 2 meta）。
- 历史隐私修复：移除了 `docs/INSTALL.md` 中具体 Windows USB PnP 实例后缀（改占位符）；校验器内部工作区名改为运行时拼接，并增加结构化 JPEG/PNG 检查、ZIP/二进制 magic、`.diff` 与 UTF-8 扫描；旧 builder 中硬编码构建机路径改为环境/PATH；文档改占位符。
- 历史许可清理：移除全部 18 张图片（17 张 QEMU 截图/联系表/差异图 + 1 张机主实拍）与两张官方衍生几何表；`evidence/source-fix1.diff` 中 63 行 119 个矩形的官方数字几何表 hunk 被删除并附脱敏说明（20,549→18,349 B）；移除 6 份不适用/冲突的上游许可副本。保留 4 个可独立追溯有 MIT 的 MLV2 文件及其 notices；项目原创为 PolyForm；不统一再许可；不声称 Sony 授权/背书。历史固定 pin 与证据见 [docs/EVIDENCE.md](docs/EVIDENCE.md) 与 [evidence/README.md](evidence/README.md)。
- fix1 历史：07:27 更新部署在通过安装前门禁后发出唯一一次 install；60.1 s host no-return、runner `exit=3`、无 install 回执/相机侧 unknown；机主 07:40 冷启后确认安装成功、UI 与 1–5 数字徽记无问题但左右键仍反，整体不是实机 GO。更早 00:19 首次尝试在 F5 停止、`install=0`。这些记录不因 fix2 当前通过而改写。

**最终判断：对整理后的 fix2 源码/文档/脱敏证据公开包为 GO（文件发布门禁），fix2 实机状态仅依据机主 2026-12-21 17:54“现在测试通过了”的明确报告；此 GO 不是法律认证、不是无侵权保证，也不是部署授权。**
