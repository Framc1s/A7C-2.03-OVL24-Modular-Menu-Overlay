# 外部依赖与锁定输入

本仓库故意**不包含** Python wheel、Sony-PMCA-RE 源码、USB 驱动、INF、Zadig、Sony 固件镜像或整盘备份。这些是公司电脑需要另外准备的外部输入；仓库自身只通过脚本位置和相对路径找自己的文件。外部程序用环境变量配置，不隐式读取任何旧的用户目录/工作区。

## 1. Windows 主机

- Windows 10/11 x64，Windows PowerShell 5.1 或更新版本（`powershell.exe` 可用）。
- 可写解压目录，建议纯 ASCII 且避开同步盘/受控文件夹，例如 `C:\OVL24Fix2\`。
- Windows 需能只读运行 `Get-PnpDevice -PresentOnly` 与 `Get-CimInstance Win32_Process`。`preflight --live-pnp` 仅使用这些只读查询，不打开 USB、不写驱动。

## 2. Python 与依赖

使用官方 CPython 64 位 **3.11、3.12 或 3.13**（本包离线测试在 CPython 3.13 上）。不要把系统 Python 当作部署虚拟环境；在解压目录内（或外部可写目录）建独立 venv。`requirements.lock` 的精确 pin 来自既有已验证主机的 Windows 环境；`requirements.txt` 只引用它。

外部准备示例（**本次交付没有执行，也不应把安装写入打包过程**）：

```powershell
Set-Location '<解压目录>\ovl24-fix2-deploy-repo-20261221'
py -3.13 -m venv .venv
.\.venv\Scripts\python.exe -m pip install --upgrade pip
.\.venv\Scripts\python.exe -m pip install -r .\requirements.lock
$env:OVL24_PYTHON = (Resolve-Path .\.venv\Scripts\python.exe).Path
```

锁定内容：

| 包 | 版本 | 用途 |
|---|---|---|
| `pyusb` | 1.3.1 | host USB backend/设备会话 |
| `libusb-package` | 1.0.30.1 | 提供 libusb-1.0 DLL 与 `find_library`；是既有 backend 修复的关键 |
| `pycryptodomex` | 3.24.2 | PMCA camera/auth 协议依赖 |
| `pycryptodome` | 4.6.0 | 既有环境中的兼容依赖 |
| `tlslite-ng` | 0.8.2 | PMCA TLS 依赖 |
| `asn1crypto` | 1.5.1 | PMCA 证书/ASN.1 |
| `axmlparserpy` | 0.0.4 | PMCA APK/XML 解析 |
| `pycparser` | 2.17 | PMCA 间接依赖 |
| `PyYAML` | 6.0.4 | PMCA 配置/数据 |
| `comtypes` | 1.5.0 | Windows 设备接口 |
| `pywin32` | 312 | Windows 文件/设备支持 |
| `pywin32-ctypes` | 0.2.3 | Windows 兼容依赖 |
| `certifi` | 2026.11.20 | TLS CA bundle |
| `ecdsa` | 0.19.2 | tlslite 依赖 |
| `packaging` | 26.4 | 包元数据 |

如公司电脑使用内部 PyPI/镜像，由公司管理员按相同版本准备离线 wheel；本仓库不提供自动下载/安装脚本。

## 3. Sony-PMCA-RE（外部，未打包）

把机主复核过的 `Sony-PMCA-RE` checkout 放在仓库外任意可写目录，并把该目录设为：

```powershell
$env:OVL24_PMCA_ROOT = 'C:\路径\Sony-PMCA-RE'
```

本次复核的 checkout 位于既有主机的 `Sony-PMCA-RE`，`git` tip 为：

```text
a82f5baaa8e9c3d9f28f94699e860fb2e48cc8e0
```

该主机 checkout 的 Windows 工作树因换行等原因显示大量 `M`，不要用 `git status` 的干净程度替代复核；关键是 `pmca/usb/sony.py`、`pmca/commands/usb.py` 等接口与已验证主机一致。若无法确认是同一复核版本，停止，不要把“最新上游”或随机下载的 zip 当部署输入。`preflight --live-pnp` 会检查 `pmca/usb/sony.py` 和 `pmca/commands/usb.py` 是否存在，但不会遍历相机。

`assets/host/a7c_jiritsu.py` 是对该外部 checkout 的最小 host runtime 适配（见 `evidence/host-runtime-portability.md` 的摘要），仍使用 `libusb_package.find_library` 的显式 backend 查找；失败时保持 fail-closed，不通过换驱动绕过。

## 4. USB 驱动（只由机主手动准备）

- 目标 Windows 上 `054C:0D29` 与 `054C:0336` 都要由机主手动绑定为 **libusb-win32 / service `libusb0`**。
- 不是 libusbK、WinUSB、USB Serial；不要混合其他项目的驱动说明。
- 冷态只会看到 `0D29`；`0336` 要在首次 `0D29 → 0336` 切换后才出现。全新电脑若尚未绑定 0336，首次运行会在认证前后安全停止，**不会走到 install**；之后由机主在 0336 在线时用 Zadig（或专用 `Sony_USB_Device.inf` 的设备管理器方式）手动绑定，再拔电池 10 秒冷启并重新从 cold 0D29 检查。详见 [DEPLOY.md](DEPLOY.md) §3。
- 不要用 `ILCE-7C.inf` 代替 0336 专用 INF；不要 `pnputil /force`、不要关闭驱动签名强制、不要删除现有正常 0D29 驱动。Agent 不得自动运行 Zadig/pnputil/驱动安装器；这是机主的手动步骤。
- 本仓库不含驱动、INF、Zadig；公司需要有相应来源与签名文件。

## 5. 相机与备份（外部事实）

- 机主确认 Sony A7C / ILCE-7C、系统 2.03。runner 会两次读 `/version.txt` 并要求精确等于 `39119_08.2026013101`；不符不升降级。
- 机主在场，电池建议 ≥80%，USB 数据线/海量存储连接；不需要蓝牙、电脑遥控，也不要改这些设置。
- **写入前必须有可验证的整盘备份**。本包不带 `Backup.bin`、`Backup.bak`、备份镜像或大体积固件；机主须确认既有备份副本可读且清单哈希仍一致（原既有备份报告标识 18/18 分区与整体清单验证；不要把“历史曾备份”当作本次已复核）。没有可验证备份就不写相机。
- 机主明确本次授权单次部署；异常时能立即在场拔电池 10 秒。
- 这一任务和离线预检不需要也不使用实际相机；只有经机主现场授权的最终部署才使用 `deploy.ps1` 的 live 路径。

## 6. 本仓库内已锁定的输入

`assets/manifest.json` 列出所有随包必要文件及字节数、SHA-256、FNV-1a-32。特别地：

- core：`assets/runtime/mlv2_core.bin`，11032 B，`f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af`
- req：`assets/runtime/mlv2.req`，1168 B，`e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65`
- guard：`assets/runtime/mlv2_guard_compact.elf`，13436 B，`b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5`
- host root loader：`assets/host/payload/launch.so`，440 B，`c22deba2d43a6643c628a0dd5e7f524fa7b50dcc766fcee0eb37d667895c4b24`
- mod：`assets/mod/MenuOverlay.mod`，104760 B，`2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6`
- pack：`assets/pack/a7c2_ui.pack`，84032 B，`55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc`
- bundle：`assets/bundle/ovl24-bundle.bin`，130396 B，`b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9`

`scripts/preflight.py --offline` 只验证这些本地文件和 Python 版本；`--live-pnp` 才另外检查外部 Python 包、PMCA、只读 backend 和 Windows PnP cold 门。两者都不会打开相机。
