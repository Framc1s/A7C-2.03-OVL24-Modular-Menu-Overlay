# 前一版部分交接目录复核记录

本仓库组装前，工作区中存在一个由上一轮部分产出的候选目录（`ovl24-fix2-deploy-handoff-20261221`），**没有**根 `README.md`、`docs/`、`tests/` 文件、有效 preflight 结果或 ZIP。不能把它当作已完成交接包，也不能把空目录当通过测试。

## 复核为真并复用的部分

| 候选产物 | 复核结果 | 在本仓库的位置 |
|---|---|---|
| `MenuOverlay.mod` | 104760 B / `2210e24a…c189b6` / FNV `90e1e169`，与独立源码重建逐字节一致 | `assets/mod/MenuOverlay.mod` |
| `a7c2_ui.pack` | 84032 B / `55b4ccba…938fc` / FNV `393ded2c` | `assets/pack/a7c2_ui.pack` |
| `ovl24-bundle.bin` | `core||req||guard||mod` 四段精确成立，130396 B / `b0154d00…` | `assets/bundle/ovl24-bundle.bin` |
| guard / req | 13436 B `b471c996…` / 1168 B `e28a1086…`；用固定哈希复核 | `assets/runtime/` |
| watchdog | 4670 B `dbb1898e…` | `assets/runtime/a7c_sd_watchdog.sh` |
| `firstlight_run3.py` 精简辅助 | 对照原 run3 的 `probe_cmd` 等函数；被 runner 的 r3 属性使用面均覆盖 | `assets/runtime/firstlight_run3.py` |
| fix2 staging 脚本 | 23 条命令体保持原 reviewed 版本，只有 fix2 头注释/哈希更新；SHA `43497c3f…` | `scripts/mount-script-3a-steps1-23.sh` |
| fix2 源码 diff/构建日志/host/QEMU 摘要 | 文本扫描无私有路径/真实实例后缀，可追溯到真实 fix2 | `evidence/` |

## 发现并修复的缺口

1. 候选目录缺 `assets/runtime/mlv2_core.bin`（runner 的 `PIN_CORE_*` 四段回读需要它）；从既有 fix1 bundle 精确前 11032 B 提取并验证 `f38d18eb…`。
2. 候选 runner 仍以旧 `a7c-adaptkit` 父目录作为 fallback，并要求人工设 `OVL24_ADAPT_ROOT`；现改为完全从仓库 `__file__` 定位 `assets/`、不保留原工作区相对依赖。
3. 候选 runner 的 host runtime 默认指向仓库外父目录；现自带 `assets/host/{a7c_jiritsu.py,usb_lock.py}` 适配副本，并只通过 `OVL24_PMCA_ROOT` 找外部 PMCA。
4. 候选 runner 的 F5 只看 `hooks/shim`，未强制 `v1_build=-1 / MLV2_RESULT=0 / changed=0`；已收紧到五项同时成立。
5. 候选 runner 的 pack 回读在“其他条目”比较未知时仍会接受；现已要求正向 `other_entries_unchanged is True`。
6. 候选 runner 的 host no-return 若 flash 日志看似 changed=1 会 `return 0`；现统一 exit 3 并明确由机主拔电池 10 秒冷启，不再返回成功。
7. 候选 runner 的锁/state 若落在易轮转目录会与并发锁语义冲突；现锁/state 在 `runs/locks`、`runs/state`，与每次会话证据目录分离。
8. 候选目录没有可运行的 preflight/静态审计/测试/文档/许可/完整性清单；这些由本仓库补充并在独立临时根目录验证。
9. 候选宿主 runtime 源码含原主机绝对路径、联调者名字及私用默认 owner；本包仅保留可复现功能逻辑，去标识化并用环境变量解析。
10. 候选目录未包含 host `_ensure_root()` 打开并校验的 440 B `payload/launch.so`。该文件也是 runner 的实际输入；已加入 `assets/host/payload/launch.so`、manifest `host_payload`、静态追踪与主机测试。

结论：复用上表已复核的精确二进制/证据，但不将候选目录整体认可为完成包。最终交付以本仓库目录、根 `SHA256SUMS`、同名 ZIP 与 sidecar 为准。
