# 证据快照说明

本目录是原工作区的**精简、可公开快照**，不是全部运行日志。完整 QEMU 运行树、原始报告全文、其他大日志留在原工作区，不在 ZIP 内。  
**当前状态（2026-12-21 17:54 +08:00）**：当前版本为 **fix2**；机主明确反馈 fix2“现在测试通过了”，这是本包采用的 fix2 实机验收结论。**fix1 为历史**：已实际安装，UI 与 1–5 数字徽记由机主 07:40 目验通过，但左右键仍反，fix1 整体不是实机 GO。fix1 的 `f5-*`、`pack-precheck.json`、`staged-readback-verify.txt`、`f1-asset-sha-*.txt` 等是 **00:19 首次尝试/部署前 pin 核对** 的快照，**不是 07:27 第二次部署（通过门禁并发出唯一 install）的原始日志**，也不能用来说 fix2 未安装或 install=0。本次输入未提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节；本目录不补写。历史摘要见 [docs/STATUS.md](../docs/STATUS.md) §4。

## fix2 当前证据（新增）

| 文件 | 来源 / 含义 | 边界 |
|---|---|---|
| `fix2-source.diff` | fix1→fix2 的完整源码文本 diff（4,932 B）：`ovl15_fullmenu.h` 两个物理键常量、`ovl22_bridge.c` `map_action()` 的 2 行撤销补偿、gateway 的 1 行 canonical 条件；含上下文注释 | 文本 diff；不含二进制、私有路径或生成表。5 行语义改动，其余为注释/上下文 |
| `fix2-builder.diff` | fix1 builder→fix2 builder 的差异（路径、头部说明、usage） | builder 不参与最终 mod 哈希链，仅供追溯 |
| `fix2-truth-table.md` | fix2 根因、5 行修复、真值表、主机/QEMU 摘要、重建与 bundle/pack 钉值、状态边界 | 说明性汇总；不是安装回执 |
| `fix2-host-truth-test.log` | 本次在 WSL/GCC 13.3.0 复跑的真实源码真值表：fix2 正例 22 checks PASS；只还原 fix1 两个常量的负对照被抓到（rc=1） | 主机 C 测试，无相机/USB |
| `fix2-keys-truth-table-audit.json` | QEMU 27 项审计的原始机器可读结果 | QEMU 离线，不是实机 |
| `fix2-other-columns-regression.json` | 其他 8 类原厂栏目稳定帧与 fix1 同环境基线一致 | QEMU 离线回归 |
| `fix2-qemu-summary.json` | QEMU 主场景精简摘要（29 条物理 press、dispatch、depth、gateway、负对照） | QEMU 离线，不是实机 |
| `fix2-mod-audit.json` | fix2 交付 mod 的审计：`ok=true, errors=[]`、code 104224、BSS 491520、RLC1 2/88 | 对私有固定 mod 的审计；二进制不随公开包 |
| `fix2-public-rebuild.log` | 本次在工作区外临时副本、仅在该副本补齐两张本地合法生成头后，从公开 fix2 源码两次重建并 `cmp` 的脱敏日志（外部 ARM GCC 9.3.0） | 临时副本、工具链、生成头与产物均未进入发布树/ZIP |
| `fix2-rebuild-and-bundle.json` | fix2 mod/bundle/pack/共享段钉值、两次重建逐字节一致、ABI/truth 测试结果摘要 | 机器可读发布校验摘要 |
| `fix2-public-abi-host-tests.log` | 本次在 WSL/GCC 13.3.0 复跑的 ABI v1.1 主机测试完整输出 | 明确 SKIP 未随包的预编译 `.o`；mock-a/b 各 968 checks |

## 保留的 fix1 历史证据

| 文件 | 来源 / 含义 | 边界 |
|---|---|---|
| `static-audit.json` | 原 fix1 `static_audit.py` 输出（`ok=true`，56 checks，`errors=[]`） | 历史主机静态审计快照；发布包未重跑原脚本 |
| `fix1-preflight.json` | 原 fix1 preflight 输出（`ok=true`，15 checks） | 旧/新资产保留与 pin 核对；不是安装结果 |
| `pack-precheck.json` | 00:19 首次尝试的相机侧 P0 pack 只读判定（普通文件 84032 / `55b4…`，reuse，不写） | 只是预检；不证明修复/安装。07:27 部署也复用了同一 pin（外部报告） |
| `fix1-qemu-analysis.json` | fix1 左右键/custom 同一性/官方字体像素带/非目标回归统计 | QEMU only；其左右键预测被 07:40 实机否定，保留为历史；不是 fix1 实机 GO |
| `source-fix1.diff` | fix1 源码统一 diff 的公开脱敏副本（18,349 B）：桥接左右键、数字 fallback/字体探测、面板槽、builder、observer 相关变更 | 原 20,549 B diff 末尾新增 `ovl24_badge_digit_rects.h` 的全文（119 个官方 raw 衍生矩形）已删除，并附脱敏说明；其余 hunk 未改。不含旧/新二进制、runner diff 或截图；应用 diff 需旧 OVL24 源码与本地生成表 |
| `f5-check-smoke.txt` | **00:19 首次尝试**的 F5 guard 原文 `hooks=v2`、`shim=shim`、`MLV2_RESULT=0 changed=0` | **安装前**门禁停止的历史原文；不是 07:27 部署（其 F5 为 `stock / zero` 并通过），也不能说明 fix1 未安装或 fix2 状态 |
| `f5-stock-gate-stop.txt` | **00:19 首次尝试**的 F5 拒绝，`install not sent`，无清理/无 umount/无 install | 这不是 no-return，也不是安装失败/成功；只是历史 |
| `staged-readback-verify.txt` | 包内为 00:19 首次尝试的 RAM `/tmp_bt` 四段回读 size+SHA-256+FNV 全 MATCH（含 fix1 mod）；07:27 部署外部报告记录同四段同样 MATCH | staging 回读 ≠ install/加载 |
| `f1-asset-sha-old.txt` / `f1-asset-sha-new.txt` | 00:19 首次尝试的 F1 读旧 `/tmp/jiritsu/c2.bin`（旧 bundle `aabd…`）→ 回读新 bundle（`4f0d…`）；07:27 部署时 c2.bin 已匹配 fix1 bundle | 持久 staging 缓存更新，不是 overlay 生效；fix2 的缓存状态本次未提供 |
| `release-build-ovl24-fix1.log` | **清理前候选**（当时两个本地衍生表还在包内）从精选源码重建 fix1 mod 的历史日志，原样保留 | 退出 0；产出 `89b4…`，同 fix1 历史 pin；不是 fix2 的重建结果，不能表述为公开版开箱直接可构建 |
| `release-host-tests.log` | 上一轮 fix1 发布时 ABI 主机测试完整控制台摘要 | 明确打印旧预编译 `.o` 链接 SKIP；968 checks 通过；fix2 本次复跑另见 `fix2-public-abi-host-tests.log` |
| `release-host-mock-a.txt`、`release-host-mock-b.txt` | GCC 13.3 环境两 mock 后端原始输出 | 各 `PASS (968 checks)`；mock 输出非视觉证明 |
| `release-host-legacy-recompiled.txt` | 旧源码用冻结 v1.0 头重编的 legacy 测试输出 | `old_objects_failures=0`；预编译对象直链未做 |
| `release-host-strict-rejects.txt` | strict minor=1 反例输出 | `strict_rejects_failures=0` |

## 原始路径 vs 发布路径

原工作区权威报告（不在本包；此处仅列名称供机主回查）：

- `ovl24-fix1-20261220/reports/fix1-verification-report.md`
- `ovl24-fix1-20261220/reports/fix1-update-deployment-result.md`（00:19 首次尝试，早于 07:27 新部署）
- `ovl24-fix1-20261220/evidence/firstlight-ovl24-fix1-summary.json`、`step-I1-install.txt`、`F5-check-smoke-raw.txt`、`FAIL-evidence-bundle.txt`（fix1 07:27 更新部署与唯一 install 的原始证据）
- `ovl24-fix2-deploy-repo-20261221/` 私有 fix2 交接仓库（本包只取可公开的源码/文本证据；其二进制、部署脚本、runner、host runtime 与私有日志不随公开包）
- `ovl24-first-deploy-20261220/reports/post-inf-deploy-20261220-231725-host-no-return.md`
- `a7c-adaptkit/.agents/skills/a7c-ovl24-deploy/`（安装/回退运行手册来源）

本包的摘要/索引在 [docs/STATUS.md](../docs/STATUS.md)、[docs/EVIDENCE.md](../docs/EVIDENCE.md)、[docs/INSTALL.md](../docs/INSTALL.md)。不要把原路径在本包内当作存在；以本包实际文件链接为准。
