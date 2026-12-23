# host runtime 路径适配说明

随包 host runtime 是既有主机运行时的**去路径化副本**，用于消除旧工作区和 Linux `/root` 工具链路径的隐式依赖。原文件与适配后文件的完整逐字节 diff 不放入本仓库，因为原文件含制作机私有路径；以下为全部行为变更摘要，便于审计。

| 文件 | 原来源 SHA-256 | 本包内 SHA-256（完整值见 `assets/manifest.json`） |
|---|---|---|
| `a7c_jiritsu.py` | `f6c9b177d09294a8ff7688bc388ca3042008dd2c8b4838a530734120deb2ddd7` | 见 manifest `host_jiritsu` |
| `usb_lock.py` | `8b2f8d001e8e9fc18b715a71d9f093d523db45577f79b3977f9f1a51dee7a62e` | 见 manifest `host_usb_lock` |

## `a7c_jiritsu.py`

- 删除硬编码的旧 Windows 用户虚拟环境提示和 PMCA 绝对默认值；`PMCA_ROOT` 改为只读 `OVL24_PMCA_ROOT`（兼容 `PMCA_ROOT`），目录无效时 import 即 fail-closed。
- `STATE_FILE` 优先用 `OVL24_HOST_STATE_FILE`（runner 指向 `runs/state/root.json`），避免写入仓库资产目录。
- 删除与既有联调者/主机名有关的注释和默认锁 owner，统一为 `ovl24-operator`；不改变 USB 协议、认证算法、设备类选择或命令。
- **保留**显式 backend：`l1.get_backend(find_library=libusb_package.find_library)`；backend 为 None 时不注入欺骗性 hook。
- 其余约 2400 行相机协议/文件/根 shell 逻辑原样保留；该文件仍是执行主机 runtime 的真实依赖，部署前 pin 在 `assets/manifest.json`。

## `usb_lock.py`

- 锁/MAILBOX 目录由 `A7C_USB_LOCK_DIR` 确定（未设为原相对布局），runner 设为 `runs/locks`；`USB-BUSY.lock` 的 `O_CREAT|O_EXCL`/陈旧锁协议与 owner 校验保持不变。
- 注释/示例 owner 改为中性 `ovl24-fix2-operator`；不改变锁语义。

## 仍需外部提供

- Sony-PMCA-RE checkout（`OVL24_PMCA_ROOT`）；本包不复制其代码。
- Python `pyusb`/`libusb-package` 等锁定包（见 `requirements.lock`）；本包不安装、不带 wheel。
- libusb-win32 驱动/Zadig/INF；只由机主手动准备。

## `payload/launch.so`

`a7c_jiritsu.py` 的 `LAUNCH_SO = HERE/payload/launch.so` 是 `_ensure_root()` 的真实文件读取依赖：440 B，SHA `c22deba2d43a6643c628a0dd5e7f524fa7b50dcc766fcee0eb37d667895c4b24`，与 host 端 `LAUNCH_SHA256` 一致。该 payload 原样随包放入 `assets/host/payload/launch.so` 并在 manifest `host_payload` 中固定；候选 hub-42 目录没有带入它，本包已修复。host runtime 的 `RAM_PATCH_DIR` 只被本次 runner 不调用的独立 `rampatch` 子命令使用，不作为部署依赖。
