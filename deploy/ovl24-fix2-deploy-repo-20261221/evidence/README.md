# 证据索引

所有证据都是离线构建/主机/QEMU 或历史审阅材料；**没有本次 fix2 实机验收记录，当前 NOT GO**。大型 QEMU 帧图片与完整原日志留在机主历史归档，不塞进本部署包；这里保留可复核的摘要、文本、代码/哈希来源与重跑入口。

| 文件 | 内容 |
|---|---|
| [fix2-root-cause-report.zh.md](fix2-root-cause-report.zh.md) | 2026-12-21 原始根因报告归档副本（历史路径不是部署依赖） |
| [fix2-source.diff](fix2-source.diff) / [fix2-builder.diff](fix2-builder.diff) | fix1→fix2 的实际源码差异与独立 builder 差异 |
| [keys-truth-table.md](keys-truth-table.md) | 真值表与主机/QEMU 快速摘要 |
| [keys-truth-table-audit.json](keys-truth-table-audit.json) | QEMU 27 项审计的原始机器可读结果 |
| [other-columns-regression.json](other-columns-regression.json) | 8/8 栏目稳定帧与 fix1 同环境基线一致 |
| [qemu-summary.json](qemu-summary.json) | 精简 QEMU 证据摘要（非实机 GO） |
| [host-truth-test.log](host-truth-test.log) | 本次在 WSL 用真实 C 源码跑的 22 项正例与 fix1 负例输出 |
| [host-test-fix2.txt](host-test-fix2.txt) / [host-test-counterexample-fix1.txt](host-test-counterexample-fix1.txt) | 历史主机真值表归档输出 |
| [mod_audit.json](mod_audit.json) | 交付 mod 的审计：ok=true，code/BSS/RLC1 |
| [bundle-build.json](bundle-build.json) | bundle 四段来源/offset/哈希和 total pin；当前路径为仓库内 `assets/` |
| [build-fix2.sanitized.log](build-fix2.sanitized.log) | 历史 fix2 mod 构建日志；私有工作区前缀已替换为 `<workspace>/`，未删构建行 |
| [rebuild-mod.log](rebuild-mod.log) | 本次用固定外部 ARM 工具链从仓库源码重建的完整 stdout + 工具警告 |
| [rebuild-result.json](rebuild-result.json) | 重建 mod 与交付 mod 逐字节相同（104760 / `2210e24a…`） |
| [static-audit.json](static-audit.json) | `scripts/static_audit.py` 实际审计结果 |
| [offline-tests.json](offline-tests.json) / [offline-tests.log](offline-tests.log) | `scripts/run_offline_tests.py` 实际测试结果（含干净副本可移植性） |
| [handoff-review.md](handoff-review.md) | 对上一轮部分交接文件的复核、复用与修复记录 |
| [host-runtime-portability.md](host-runtime-portability.md) | host runtime 相对来源的去路径化/去标识化变更摘要 |
| [runner-change-summary.md](runner-change-summary.md) | fix2 runner 相对 fix1 的安全/路径变更摘要 |

## 复现

不需要相机/USB：

```powershell
python .\scripts\static_audit.py --root .
python .\scripts\run_offline_tests.py --root .
python .\scripts\build_bundle.py --check
python .\scripts\verify_sha256sums.py
```

`run_host_truth_test.sh` 在已有 C 编译器/WSL 的机器上可复跑（外部 `CC`，不需要相机）；本次打包实际输出已保存在 `host-truth-test.log`。源码重建需要外部 ARM cross-toolchain，命令与工具变量见 `src/README.md`；本次重建结果已落盘，重建文件不重复打入部署包。

ZIP 的干净解压/CRC/相对路径检查由打包步骤在系统临时根目录执行，最终结果见仓库旁的 `*.zip.verify.json`（不属于仓库/ZIP 内容，避免循环哈希）。
