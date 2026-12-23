# OVL24 Parent Context — fix2 私有实机部署交接仓库

> **当前状态：`OFFLINE-VERIFIED CANDIDATE / NOT REAL-DEVICE ACCEPTED / NOT GO`。**
> 这是交给公司另一台 Windows 电脑上的 Agent 的**私有部署交接仓库**，不是公开素材包。
> 本仓库只完成了离线构建、静态审计与主机测试，**没有连接相机/USB、没有 install、没有实机验收**。
> fix2 只有在本仓库 `docs/ACCEPTANCE.md` 的全部机主目验通过后，才可被称为实机通过或 GO。

## 项目与版本

| 项目 | 值 |
|---|---|
| 产品/界面名 | `A7CII OVL24 Parent Context` |
| 候选版本 | **fix2**（OVL24 keys root-cause fix；不是 fix1，不是首次部署旧版） |
| 目标 | Sony A7C / ILCE-7C，系统 2.03 |
| 相机版本锁 | `/version.txt == 39119_08.2026013101`，不符即停，不升降级 |
| 语言/平台 | 私有交接文档为中文；目标主机为 Windows 10/11 x64 |
| 交接日期 | 2026-12-21 |
| 实机状态 | **待机主目验；NOT GO** |

fix2 修复的是共享 `event → ACT` 映射把物理 RIGHT/LEFT 写反的根因，同时撤销 fix1 在 bridge 内的局部补偿并恢复 gateway 的 canonical 方向。完整根因与差异见 [docs/KEYS_FIX2.md](docs/KEYS_FIX2.md)；源差异见 [evidence/fix2-source.diff](evidence/fix2-source.diff)。

## 精确资产

完整逐文件 pin、角色和依赖追踪在 [assets/manifest.json](assets/manifest.json)，根目录还有 [SHA256SUMS](SHA256SUMS)。runner 启动前会再次逐个核对，而不是只信任文件名。

| 角色 | 相对路径 | 字节 | SHA-256（前 16 位，完整值在 manifest） | FNV-1a-32 |
|---|---|---:|---|---|
| fix2 mod | `assets/mod/MenuOverlay.mod` | 104760 | `2210e24a149f6e81…` | `90e1e169` |
| fix2 bundle | `assets/bundle/ovl24-bundle.bin` | 130396 | `b0154d00705f2519…` | `d0d5f5f3` |
| 持久 pack（不变） | `assets/pack/a7c2_ui.pack` | 84032 | `55b4ccbabefcd6b3…` | `393ded2c` |
| core（复用） | `assets/runtime/mlv2_core.bin` | 11032 | `f38d18eb8433aa13…` | `01dfa030` |
| req（复用） | `assets/runtime/mlv2.req` | 1168 | `e28a10863bd9a508…` | `12e386f8` |
| guard（复用） | `assets/runtime/mlv2_guard_compact.elf` | 13436 | `b471c99624910def…` | `87d13be7` |
| watchdog | `assets/runtime/a7c_sd_watchdog.sh` | 4670 | `dbb1898eff73382b…` | `3ede0cda` |
| host root loader（`_ensure_root` 必需） | `assets/host/payload/launch.so` | 440 | `c22deba2d43a6643…` | — |

bundle 的精确布局是 `core(0,11032) || req(11032,1168) || guard(12200,13436) || mod(25636,104760)`。三个复用段与既有链逐字节一致；只有 mod 是 fix2 新产物。禁止在部署中把 fix2 mod 换成 fix1 的 `104772 B / 89b4c047…`；runner 里没有 fix1 mod 的 pin，也有反 fix1 断言。`assets/host/payload/launch.so` 是 host runtime `_ensure_root()` 上传/校验的 440 B loader，缺它会在 root bring-up 失败；它已入 manifest 与测试。

## 快速开始（公司 Windows 电脑）

先完整阅读 [docs/DEPLOY.md](docs/DEPLOY.md)，机主先完成外部环境、驱动、备份与明确授权。最小命令序列是：

```powershell
Set-Location '<解压目录>\ovl24-fix2-deploy-repo-20261221'
$env:OVL24_PYTHON = '<已安装 requirements.lock 的 python.exe 绝对路径>'
$env:OVL24_PMCA_ROOT = '<已复核的 Sony-PMCA-RE 目录>'

& $env:OVL24_PYTHON .\scripts\preflight.py --offline
& $env:OVL24_PYTHON .\scripts\preflight.py --live-pnp

powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 `
  -Python $env:OVL24_PYTHON -OwnerAuthorized -BackupVerified
```

`-OwnerAuthorized` 与 `-BackupVerified` 是强制确认开关，不是自动检查备份的替代品。`preflight --live-pnp` 只读枚举 Windows PnP 元数据，不打开相机；只有它通过后才允许启动一次性 runner。**不要直接运行 Python runner 绕过 wrapper。**

本次打包没有安装上面任何东西；公司电脑仍需准备 Python/依赖、复核过的 Sony-PMCA-RE checkout、由机主手动准备的 libusb-win32 驱动（0D29 与 0336）、Zadig/驱动 INF、可验证整盘备份和电池/授权条件。清单见 [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md)。

## 目录导航

| 路径 | 用途 |
|---|---|
| [docs/DEPLOY.md](docs/DEPLOY.md) | 公司电脑从零开始的完整中文部署手册、预期日志与停止点 |
| [docs/ACCEPTANCE.md](docs/ACCEPTANCE.md) | 仅机主人工执行的 RIGHT/LEFT、重入、1–5/UI、原厂栏目验收表；只测 A |
| [docs/KEYS_FIX2.md](docs/KEYS_FIX2.md) | 根因、5 行语义修复、真值表与 QEMU/主机证据 |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | runner/资产/主机 runtime 的实际依赖与只读/写入边界 |
| [docs/SAFETY.md](docs/SAFETY.md) | 红线、cold 语义、F5/pack/install/no-return 纪律 |
| [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | 故障停止矩阵、日志位置、恢复/保留现场规则 |
| [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md) | 外部依赖、版本来源、PMCA/驱动/备份前置 |
| `scripts/` | fix2 专用一次性 runner、`deploy.ps1`、只读 preflight、静态审计、离线测试、staging/重建支持 |
| `src/` | 生成 fix2 的实际源码与可配置 ARM 工具链的构建脚本（不是只有 diff） |
| `assets/` | mod、bundle、pack、core/req/guard、watchdog、runner runtime 和 host runtime；清单见 `assets/manifest.json` |
| [evidence/README.md](evidence/README.md) | 根因、真值表、QEMU 摘要、主机测试、源码重建与审计日志索引 |
| `tests/` | 主机真值表 C 测试、runner 纯逻辑测试、PnP 谓词反例测试与干净副本可移植性测试 |
| [requirements.lock](requirements.lock) / [requirements.txt](requirements.txt) | 公司电脑精确 Python 依赖 pin（本仓库不含 wheel） |
| [LICENSE](LICENSE) / [NOTICE](NOTICE) | 非商业私有交接许可与第三方/商标声明 |

## 严格边界

- **只打包、本次不部署。** 本次没有运行 deploy/runner 的相机路径，没有 install，没有驱动写入，没有访问真实 USB；离线测试中的 USB 模块都是本地 stub。
- **物理关机 OFF 不是常规部署前提。** 常规起点是相机开机、USB 海量存储、Windows 只看到唯一健康 cold `054C:0D29`；物理 OFF 时不会枚举，不能通过门禁。蓝牙/电脑遥控不需要，不要改它们。
- **只走 cold 0D29 → 0336。** 看到在线 0336 必须停；绝不热认证、绝不发 StopSenser、绝不自动改驱动。
- **一次性 install：cap=1。** 60 秒 host no-return 不重试、不补 install、不清理/卸载现场；**由机主拔电池等待 10 秒再装回冷启**。host no-return 既不是成功也不是安装失败。
- **绝不把旧版/fix1 成功或 host 返回当作 fix2 实机通过。** 没有机主按 `docs/ACCEPTANCE.md` 的新目验，fix2 仍是候选，**NOT GO**。
- **不覆盖历史。** 不覆盖 fix1、公开 GitHub 发布包或相机既有字体/其他 pack；本仓库的运行证据写在自己的 `runs/`。
- **私有非公开。** 不发布、不公开再分发；第三方驱动/INF/firmware 不随包分发，权利归各自所有者。

## 已验证到什么程度

离线验证记录保存在 `evidence/`（可重跑脚本均用仓库相对定位和临时目录）：

- fix2 mod 已用实际源码重建，结果 **104760 B / `2210e24a…c189b6`**，与交付 mod 逐字节匹配；重建日志见 [evidence/rebuild-mod.log](evidence/rebuild-mod.log)。
- bundle 由精确的 core/req/guard + fix2 mod 拼装并验证总 pin；脚本为 `scripts/build_bundle.py`。
- 根因主机真值表 C 测试：fix2 22 项通过，故意还原 fix1 反向头文件的负对照被抓到；见 [evidence/host-truth-test.log](evidence/host-truth-test.log)。
- 既有 QEMU 真值表/重入/其他栏目回归通过摘要见 [evidence/qemu-summary.json](evidence/qemu-summary.json) 与 [docs/KEYS_FIX2.md](docs/KEYS_FIX2.md)；这是离线证据，不是新实机验收。
- 静态审计、runner 纯逻辑/PnP 谓词/干净副本可移植性测试记录见 [evidence/static-audit.json](evidence/static-audit.json)、[evidence/offline-tests.json](evidence/offline-tests.json)、[evidence/offline-tests.log](evidence/offline-tests.log)。

复现/审计命令见 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 和 [evidence/README.md](evidence/README.md)。
