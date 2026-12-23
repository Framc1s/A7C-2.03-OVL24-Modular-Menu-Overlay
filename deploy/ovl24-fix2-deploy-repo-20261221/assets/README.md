# 随包精确资产

`manifest.json` 是机器可读的 pin/角色/依赖清单；`bundle/ovl24-bundle.manifest.json` 保留 bundle 自身的历史来源说明。部署前可由 `scripts/preflight.py --offline`、`scripts/static_audit.py`、`scripts/build_bundle.py --check` 校验。

| 路径 | 说明 |
|---|---|
| `mod/MenuOverlay.mod` | fix2 mod，104760 B，SHA `2210e24a…c189b6`；绝不能替换为 fix1 |
| `pack/a7c2_ui.pack` | 持久资源 pack，84032 B，与首次旧版/fix1 字节相同 |
| `bundle/ovl24-bundle.bin` | `core || req || guard || mod`，130396 B |
| `bundle/ovl24-bundle.manifest.json` | 历史交接来源/初版 pin 说明；最终 pin 以 `assets/manifest.json` 为准 |
| `runtime/mlv2_core.bin` | core 11032 B，复用段 |
| `runtime/mlv2.req` | req 1168 B，复用段 |
| `runtime/mlv2_guard_compact.elf` | guard 13436 B，复用段 |
| `runtime/a7c_sd_watchdog.sh` | 相机端 watchdog 脚本，4670 B |
| `runtime/firstlight_run3.py` | runner 所需的精简纯 Python 辅助模块（不访问 USB） |
| `host/a7c_jiritsu.py` | 既有 host runtime 的仓库内路径适配副本，导入时读取 `OVL24_PMCA_ROOT` |
| `host/usb_lock.py` | 既有 USB 单会话锁的仓库内路径适配副本 |
| `host/payload/launch.so` | `_ensure_root()` 必需的 440 B loader，SHA `c22deba2…`，上传前在 host 端逐字节校验 |

`bundle/ovl24-bundle.manifest.json` 是为交接保留的生成快照，其中路径是相对包内布局；所有最终哈希/大小也都在 `manifest.json` 与根 `SHA256SUMS` 中复核。不要把 runtime 文件单独发给相机或替换成其他版本，runner 会逐一验 pin。
