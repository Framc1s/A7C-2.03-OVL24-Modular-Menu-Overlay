# runner 相对 fix1 的变更审计（打包审阅用）

fix1 runner 源不在本交接包内（避免误装/覆盖旧版本），此文件记录相对 fix1 源的安全审查结论，完整 fix2 runner 在 `scripts/firstlight_ovl24_fix2.py`。

| 项目 | fix1 来源 | fix2 本包 |
|---|---|---|
| 源文件 SHA-256 | `40b1ff8870655ccadc64a9994fc48b1062b5729765e8fe06615a282fc8e33719` | 见 `assets/manifest.json` `runner` |
| fix2 mod | 不可用于本包（旧 fix1 104772 B / `89b4c047…`） | `104760 B / 2210e24a…c189b6` |
| bundle | 130408 B / `4f0d985c…` | `130396 B / b0154d00…` |
| script23 | `da2fe40b…`（fix1 头注释） | `43497c3f…`（23 条命令体不变） |
| 资产路径 | 原工作区 a7c-adaptkit / 独立 fix1 目录 | 仓库内 `assets/`；`DEPLOY_ROOT` 由 `__file__` 解析 |
| host runtime 路径 | 原工作区固定 Windows 目录 | 仓库内 `assets/host/`，外部 PMCA 只由 `OVL24_PMCA_ROOT` 指定 |
| 热 0336 | 有 in-place auth 分支 | 在任何认证/写入前直接停止，要求 cold/battery 冷启；不调用 StopSenser |
| F5 状态判据 | 仅 `hooks=stock && shim=zero` | 另要求 `v1_build=-1`、`MLV2_RESULT=0`、`changed=0`，命令 rc=0 |
| pack 回读其他条目 | 仅拒绝显式 False | 必须正向 True；未知不放行 |
| host no-return | 若持久 flash 日志看似 changed=1 会返回 0 | 全部 exit 3，写明机主拔电池 10 秒；不返回成功；不补 install |
| lock/state 目录 | 混合于证据目录/固定父目录 | `runs/locks`、`runs/state` 与每会话证据目录分离；可用环境覆盖 |
| 旧证据轮转 keep 列表 | 含旧 runner 名 | 更新为 fix2 文件，避免误移当前 wrapper 文件 |

没有放宽任何既有安全门。runner 的静态审计（`scripts/static_audit.py`）逐项检查：fix2 pin、无 fix1 pin/路径、唯一 install 调用与 cap=1 顺序、60 秒预算、no-return 分支无 `return 0`、F5 五项、pack 精确状态机/正向目录比对、四段回读、watchdog/preclear 顺序、版本锁、无自动按键/StopSenser/service_session 调用。

所有变更均在仓库文件中可直接审阅；`evidence/static-audit.json` 是本次实际离线审计结果。
