# A7C 2.03 · OVL24 模块化菜单叠层

> 面向 **Sony ILCE-7C（α7C 一代）FW 2.03** 的独立、非官方、非商业研究项目。  
> 这是 **2026-12-21 的 fix2 源码、文档与证据快照**，不是成品刷机包、安装器或可部署资源包。与 Sony Corporation 无隶属、授权、赞助或背书关系。

## 先读：当前状态

**当前版本是 fix2。机主于 2026-12-21 17:54 +08:00 明确反馈：fix2“现在测试通过了”。本包据此记录 fix2 的实机验收结论。fix1 与旧版均为历史。**

| 对象 | 能确认的事实 | 不能写成 |
|---|---|---|
| **fix2（当前版本）** | 共享 event→ACT 映射反向的根因修复：修正 `ovl15_fullmenu.h` 的两个物理键常量、撤销 fix1 的 bridge 补偿、恢复 gateway 的 canonical 条件（合计 **5 行语义改动**）。机主 **17:54** 明确反馈“现在测试通过了”，这是本包采用的 fix2 实机验收结论。 | 主机收到 fix2 install 回执；fix2 的安装时间线或逐项目验明细；未提供的照片、日志或分项结果；本包包含可部署二进制 |
| **fix1（历史，已安装但左右键失败）** | 机主 07:24 另行明确授权后，07:27 开始的更新部署通过安装前门禁并在 07:28:22 发出 fix1 唯一一次 install（`install_used=1`）；主机等待 60 秒后为 **host no-return**（60.1 s，runner `exit=3`，未收到 install 回执，当刻相机侧 unknown）。机主冷启后于 07:40 确认 fix1 已实际安装、UI 与 1–5 数字徽记无问题；但物理左右键仍反：**RIGHT 返回上一级，LEFT 进入下一级**。 | 主机收到 fix1 install 回执；fix1 左右键已修复；fix1 整体实机 GO；把 fix1 的“已安装/UI 通过”写成全部验收通过 |
| **旧版 OVL24（历史）** | 机主此前目视反馈：首次部署成功；随后报告左右键方向相反、二级菜单 1–5 数字徽记缺失。主机当时记录为 60 秒 no-return，后由机主观察闭合。仅对旧版有效。 | 旧版成功等于后续版本通过；本包附有可审阅的实拍图 |
| **更早一次 fix1 尝试（历史）** | 00:19 的首次更新尝试在安装前 F5 门禁停止：旧运行态 `hooks=v2 / shim=shim`，不是 `stock / zero`；该次 `install=0`、未发送 install，也没有 60 秒 no-return 计时。该记录只说明那次尝试，已被后续授权的新部署取代，不代表 fix2 或 fix1 的安装状态。 | 用这次历史停止记录说 fix1 未安装、install=0，或唯一部署止于 F5 |

fix1 的失败及 no-return 证据边界原样保留；时间线和证据边界见 [docs/STATUS.md](docs/STATUS.md) 与 [docs/EVIDENCE.md](docs/EVIDENCE.md)。本次输入**没有提供 fix2 的主机 install 回执、部署时间线、照片或逐项目验细节**，因此不补写这些内容；fix2 的状态仅依据机主 17:54 的明确反馈。

当前 fix2 的精确 mod 为 `104760 B / 2210e24a…c189b6`，bundle 为 `130396 B / b0154d00…aa82a9`；旧版 mod 为 `103620 B / 43d7c54c…af658`，fix1 mod 为 `104772 B / 89b4c047…df085e`，不可混用。本包**不附带可部署 mod、bundle、pack、驱动或官方输入**。

## 本公开版不附图片

最终复核移除了候选版的 17 张 QEMU 截图/联系表/差异图与 1 张机主实拍照片：前者可见 Sony 菜单 UI，后者涉及机主版权、Sony 界面元素及环境隐私；没有足够再分发依据。基线图片元数据扫描未发现 EXIF/GPS、文本块或尾随数据，但清除元数据不能替代权利与同意。**不要从原工作区把照片或截图重新加入仓库/Release。** fix2 的整理没有新增任何图片、照片或官方素材。规则见 [NOTICE.md](NOTICE.md) 与 [assets/README.md](assets/README.md)。

同样不随包的两个由官方像素/截图衍生的本地构建输入表（fix1 与 fix2 相同规则）：

- `ovl15_icon_masks.h`：用 [tools/gen_rail_masks.py](tools/gen_rail_masks.py) 从你合法本地取得的参考帧生成；
- `ovl24_badge_digit_rects.h`：用 [tools/gen_badge_digits.py](tools/gen_badge_digits.py) 从你合法本地取得的 raw 生成。

工具和步骤见 [docs/BUILD_AND_TEST.md](docs/BUILD_AND_TEST.md) §5。生成结果已加入 [.gitignore](.gitignore)，**只用于本地构建，不上传**。ABI v1.1 参考实现、主机真值表测试与主机测试不依赖这些表，可直接复跑。

## 项目目标与边界

在 ILCE-7C 一代 FW 2.03 的既有 mlv2 链和菜单叠层上，验证“**我的菜单 → 模块化页面**”的受控扩展路径：

1. 保留原厂左栏、父菜单上下文与 Menu Core 状态机，只让 ABI 页面占据右侧内容域；
2. 用声明式 list/grid 和严格语义原语表达新页面，限制越界、超长文案、多焦点和重入；
3. 把页面 ABI、视觉规则、部署门禁和证据分开，让后续功能开发者能在边界内添加页面；
4. 对实机结论只承认对应版本、对应哈希与机主反馈：fix2 对应 17:54 的“测试通过”，fix1 对应历史失败。

本包**只整理文件**；本次更新没有连接相机/USB/驱动，没有运行部署，没有公开发布。公开包不含可部署二进制，也不使历史安装说明构成新的部署授权。

| 项目 | 约束 |
|---|---|
| 机型 / 固件 | **Sony ILCE-7C（α7C 一代）FW 2.03**；不是 α7C II，不是其他机型 |
| 相机运行期版本锁 | `/version.txt` 整串等于 `39119_08.2026013101`；不符即停，不升降级固件 |
| USB 入口 | 海量存储（MSC），在线枚举 `054C:0D29`；蓝牙、电脑遥控不是前置条件，也不要改这些设置 |
| 服务工作态 | 经既有链由 0D29 切到 `054C:0336`；两者均须为 `libusb-win32` / `libusb0` |
| 修改域 | `我的菜单` → `模块化页面` hub 及其功能页/子页 |
| 非目标 | 不改曝光、拍摄、播放、网络、设置等原厂栏目；不改全局物理键映射（fix2 修的是继承的硬件键名/映射错误，不扩大键位范围）、语言、`Backup.bin`、系统字体或固件 |
| 容量/深度 | 新功能页祖先链必须落在 `mymenu`，菜单总深度 ≤4；当前实现 `OVL22_PAGE_SLOTS=8`，已用 7 个槽位 |
| 未验收范围 | `PROGRESS_RESULT`、`ADJUST_FULLSCREEN` 仅接口/演示实现，视觉未验收；Q11 开放；触控未验收 |

## 当前版本与关键钉值

仅用于识别历史/当前产物与证据；**不是可部署文件或新版本自动批准**。

| 版本 / 段 | 字节 | SHA-256 | FNV-1a-32 |
|---|---:|---|---|
| **fix2 mod** `MenuOverlay_ovl24_parent_context.mod`（当前） | 104760 | `2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6` | `90e1e169` |
| **fix2 bundle** `ovl24-bundle.bin`（当前） | 130396 | `b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9` | `d0d5f5f3` |
| 共享 core | 11032 | `f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af` | `01dfa030` |
| 共享 req | 1168 | `e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65` | `12e386f8` |
| 共享 guard | 13436 | `b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5` | `87d13be7` |
| 持久 pack `a7c2_ui.pack`（旧/fix1/fix2 相同，未写） | 84032 | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` | `393ded2c` |
| fix1 mod（历史） | 104772 | `89b4c0474bfaa8094aa043d2d64f29f18bc9abcb8a85e648bc646937f4df085e` | `c1856301` |
| fix1 bundle（历史） | 130408 | `4f0d985ccf3baac5e835eb7f88fc984868729bc8119995609de78da8acb02941` | `9cc2139b` |
| 旧版 mod（仅历史对照） | 103620 | `43d7c54c21572565c1b5ec4d2cf4d035bcb11672174956b32c65e31fa91af658` | `908c31c0` |

fix2 对 fix1 的 5 行语义改动、根因、真值表、主机/QEMU 摘要与可复现命令见 [evidence/fix2-truth-table.md](evidence/fix2-truth-table.md)。fix1 的原始历史证据仍在 `evidence/` 中，不删除、不改写。

## 快速导航

| 你要找什么 | 入口 |
|---|---|
| 视觉设计规范 | [VISUAL_SPEC.md](VISUAL_SPEC.md) |
| 当前状态与历史证据边界 | [docs/STATUS.md](docs/STATUS.md)、[docs/EVIDENCE.md](docs/EVIDENCE.md)、[evidence/README.md](evidence/README.md) |
| fix2 根因、5 行 diff、真值表与测试 | [evidence/fix2-truth-table.md](evidence/fix2-truth-table.md)、[evidence/fix2-source.diff](evidence/fix2-source.diff) |
| 安装历史说明（不是本包操作授权） | [docs/INSTALL.md](docs/INSTALL.md)、[docs/SAFETY.md](docs/SAFETY.md)、[docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) |
| 架构、页面 ABI、扩展 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)、[docs/PAGE_ABI_V1.1.md](docs/PAGE_ABI_V1.1.md)、[docs/EXTENDING.md](docs/EXTENDING.md) |
| 构建、测试、本地生成输入 | [docs/BUILD_AND_TEST.md](docs/BUILD_AND_TEST.md)、[source/README.md](source/README.md)、[tools/README.md](tools/README.md) |
| 许可、第三方、素材与贡献 | [LICENSE](LICENSE)、[NOTICE.md](NOTICE.md)、[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)、[LICENSES/README.md](LICENSES/README.md)、[docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) |
| 包内容、校验、审查结论 | [RELEASE_AUDIT.md](RELEASE_AUDIT.md)、[RELEASE_MANIFEST.json](RELEASE_MANIFEST.json)、[SHA256SUMS](SHA256SUMS)、[assets/README.md](assets/README.md) |

## 包内有什么、没有什么

**有**：与 fix2 pin 对应的精选原创源码（`source/a7c-menu-overlay/`）、ABI v1.1 参考实现与主机测试、fix2 源码与本地重建脚本、fix2 主机真值表 C 测试、fix1→fix2 文本 diff、真值表/离线测试摘要、四个带原 MIT 文本的 MLV2 支持文件、本地几何生成工具、中文文档/许可、精简文本/JSON 日志、发布清单与只读校验工具。

**没有**：任何图片/字体/原始 RGBA/官方 pack/固件/备份/可部署 mod 或 bundle、两个官方像素衍生几何头、私有部署 runner/host runtime/watchdog、个人会话/账号/凭据/驱动配置、真实 USB 实例后缀或私有绝对路径、缓存/虚拟环境、旧全量交接 ZIP、构建产物或工具链。

## 许可摘要（非法律意见）

- **项目原创部分**：PolyForm Noncommercial License 1.0.0；不是 OSI 开源许可，仅允许该许可定义的非商业目的。`Required Notice: Copyright (c) 2026 A7C OVL24 contributors.`
- **随包四个 MLV2 支持文件**：独立追溯到 ivica00/bionz-x-research 的 MIT；仍受 MIT 约束，不因项目选择而失去其权限。其它上游/原厂素材不因项目 `LICENSE` 被再授权。
- **上游冲突**：tinthien 快照对 waisiwei 派生部分的 MIT 表述与 waisiwei 的 PolyForm/Notice 冲突，chanhf 的 LICENSE/NOTICE 也冲突；本包**不统一授权、不裁决冲突，并已移除所有相关冲突组件**。保留的归属文本与排除原因见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- **Sony/机主素材**：当前不随包任何官方衍生图像或官方像素几何表；保留的型号、地址、接口名、短标签、量测色值与布局规则是互操作研究记录，不表示 Sony 授权、认可或权利担保。详见 [NOTICE.md](NOTICE.md)。

## 校验

在解压后的发布目录运行：

```bash
python tools/verify_release.py
```

或使用系统工具：

```bash
sha256sum -c SHA256SUMS
```

ZIP 的 SHA-256 和字节数由工作区根同名 `.zip.sha256` 伴随文件记录（归档不能记录自身）。本发布不覆盖此前的全量交接包。

## 仍需机主决定的事（不阻塞当前整理后的公开）

1. **是否保持当前保守范围**：推荐保持；如需恢复已移除的截图、实拍照片、几何表或被排除的上游组件，先取得清晰、可核验的许可/机主选择并重新审查，不可直接 `git add` 原工作区文件。
2. **未来是否寻求更宽松或商业许可**：当前项目原创代码采用 PolyForm NC；如需商业/更宽松发布，需自行取得必要权利人许可，单方面改 `LICENSE` 不会解决第三方/官方权利。
3. **后续相机侧动作**：fix2 已获机主 17:54 的实机验收反馈；任何后续版本、再次部署、进一步验收或卸载均由机主/主审另行决定。**它们与 GitHub 文件发布是不同门禁**；本包不构成任何部署授权。

---

独立非官方研究项目。Sony、α7C、ILCE-7C、BIONZ X 等商标归各自权利人；本项目与 Sony 无隶属、授权、赞助或背书关系。
