# A7C OVL24 fix2（对外 V1.0）可部署版本 + 部署 Skill

> **公开部署分支 · 仅用于非商业研究与学习交流**
> 本分支由项目权利人在公开仓库发布，提供可部署的 fix2 完整交接包与配套部署 Skill。
> 包内含官方衍生资源（如 `a7c2_ui.pack`）与既有 MLV2 链段（`core/req/guard` 等），权利归各自
> 权利人；本项目仅作互操作研究用途，不作授权或担保。详见 [NOTICE.md](NOTICE.md)。

公开仓库 `main` 分支是脱敏后的源码/文档/证据快照，不含可部署二进制，下载后不能直接部署；
本 `deploy` 分支（及同名 GitHub Release 附件）才是完整可部署版本。

## 目录

| 路径 | 说明 |
|---|---|
| `deploy/ovl24-fix2-deploy-repo-20261221/` | 完整可部署交接包（160 个文件，原样保留）：fix2 mod、bundle、`a7c2_ui.pack`、core/req/guard、watchdog、host runtime、runner、`deploy.ps1`、preflight、文档、证据、测试。`SHA256SUMS` 159 项全匹配，`preflight.py --offline` PASS。 |
| `skills/a7c-ovl24-deploy/SKILL.md` | 更新到 fix2 / V1.0 的部署 Skill（含 references：部署手册、安全、验收、排障、依赖、架构、按键修复）。 |
| `skills/a7c-ovl24-deploy/references/` | Skill 自带参考文档副本，可单独把 `skills/a7c-ovl24-deploy/` 复制到 Agent 的 skills 目录使用。 |

## 精确资产 pin

| 对象 | 字节 | SHA-256 |
|---|---:|---|
| fix2 mod | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` |
| fix2 bundle | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` |
| `a7c2_ui.pack` | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` |
| core | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` |
| req | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` |
| guard | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` |

## 快速开始（Windows，完整步骤见部署包 `docs/DEPLOY.md` 与 Skill）

```powershell
Set-Location .\deploy\ovl24-fix2-deploy-repo-20261221
# 1) 机主手动准备：可验证整盘备份、电池≥80%、libusb-win32 绑定 0D29/0336、复核过的 Sony-PMCA-RE
# 2) 建独立 venv 并安装 requirements.lock
py -3.13 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\requirements.lock
$env:OVL24_PYTHON = (Resolve-Path .\.venv\Scripts\python.exe).Path
$env:OVL24_PMCA_ROOT = '<复核过的 Sony-PMCA-RE 目录>'

# 3) 只读校验（不打开相机）
& $env:OVL24_PYTHON .\scripts\verify_sha256sums.py
& $env:OVL24_PYTHON .\scripts\preflight.py --offline
& $env:OVL24_PYTHON .\scripts\preflight.py --live-pnp

# 4) 仅在机主当前时刻明确授权后，运行唯一一次部署
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\deploy.ps1 `
  -Python $env:OVL24_PYTHON -OwnerAuthorized -BackupVerified
```

## 使用前必须知道

- **仅适配 Sony ILCE-7C（α7C 一代）FW 2.03**（`/version.txt == 39119_08.2026013101`）。
- **不能直接覆盖其他 v1.0 底座**：本包要求它自带的 `core 11032 / req 1168 / guard 13436`；
  若相机现有底座是别的版本（例如 core/req/guard = 14756/1396/17532），或装有
  LookPicker / MenuTouchFull / AspectCrop 等插件，装 OVL24 fix2 等于拆掉现有 v1.0 栈，必须先由
  机主另行备份、明确决定是否切换底座。
- **暂无触控**：仅物理按键操作（RIGHT 进入/更深、LEFT 返回/折叠）；触控插件能力在 OVL24 下不可用。
- **单次 install（cap=1）**：60 秒 host no-return 立即停手，机主拔电池 10 秒冷启，不重试不补装。
- **状态口径**：交接包文档生成于 2026-12-21 09:10，当时写 `NOT GO`；机主随后于
  **2026-12-21 17:54** 确认 fix2“现在测试通过了”。fix1 与旧版仅作历史。
- **非商业与权利边界**：本部署包仅供非商业研究与学习交流，禁止商业售卖、付费代装或捆绑商用；
  `a7c2_ui.pack` 等官方衍生资源与 `core/req/guard` 等既有链段权利归各自权利人。详见 [NOTICE.md](NOTICE.md)。
