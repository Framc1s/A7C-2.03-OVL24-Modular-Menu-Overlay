# 第三方来源、许可与冲突处理

> 复核日期：2026-12-21。此页说明**当前公开树实际包含**的第三方代码、仅用于归属/研究披露的来源，以及被排除的冲突内容。它不是法律意见；许可原文优先。

## 1. 当前随包的第三方代码

只有 `source/a7c-menu-overlay/work/sony-a7c-lut-and-menu/fw202_src/mlv2/` 下四个支持文件是第三方源码（其余源码在本审计中未找到与本地公开上游快照成块相同的行；概念/API 借鉴不等同于代码副本）：

| 文件 | 直接来源与证据 | 许可 |
|---|---|---|
| `pack_smod.py` | 文件头声明 derived from `ivica00/bionz-x-research` commit `5fcef14f0c441312f91a66c4a91d5572081e1b00` 的 `tools/research/pack_mod*.py`；经 `tinthien7918/sony-a7c-lut-and-menu` 快照 `0ee07d571bf0d475abae45b63b182cb1ec4a7f63` 取得 | **MIT**：© 2026 ivica00；见 [MIT-ivica00-bionz-x-research.txt](LICENSES/MIT-ivica00-bionz-x-research.txt) |
| `mod_v2.ld`、`reference_layout_a7c203.txt`、`NOTICE` | 同一 tinthien 快照的 `fw202_src/mlv2/`；该目录 NOTICE 写明 ivica00 来源并附 MIT 条款 | **MIT**：© 2026 ivica00；tinthien7918 的快照根许可快照为 [MIT-tinthien7918-sony-a7c-lut-and-menu.txt](LICENSES/MIT-tinthien7918-sony-a7c-lut-and-menu.txt) |

上述文件保持上游原文，未被项目 PolyForm 声明重新许可。MIT 的版权与许可声明须随副本保留。`LICENSES/MIT-ivica00-bionz-x-research.txt` 取自公开上游该 commit 的根 `LICENSE`（2026-12-21 核对），`LICENSES/MIT-tinthien7918-sony-a7c-lut-and-menu.txt` 与目录内 `NOTICE` 来自本地快照。

## 2. 仅归属/研究引用，不随包其代码或素材

| 上游 | 本地/公开标识 | 本包处理 | 许可事实与限制 |
|---|---|---|---|
| `waisiwei17/sony-a7c-open-plugin` | https://github.com/waisiwei17/sony-a7c-open-plugin ；本地快照 `f67871da6ef40f407da8bd3b906baab14d508aa5` | **不含其源码/二进制/图片**；因曾作交互/设计参考，保留其 NOTICE 与 PolyForm 文本供归属 | 根 LICENSE 是 PolyForm Noncommercial 1.0.0；NOTICE 的 `Required Notice` 要求显式注明来源。原文：[NOTICE](LICENSES/upstream-waisiwei-sony-a7c-open-plugin-NOTICE.txt)。其文本不把本项目原创代码变成其作品，也不表示其认可本包。 |
| `tinthien7918/sony-a7c-lut-and-menu`（除上述四个支持文件） | https://github.com/tinthien7918/sony-a7c-lut-and-menu ；本地快照 `0ee07d57…`（根 LICENSE 也在[本目录](LICENSES/MIT-tinthien7918-sony-a7c-lut-and-menu.txt)） | **排除其 MenuTouchFull/MenuA7C2 等其余组件** | 根 LICENSE 自称 MIT，NOTICE 写“incorporates and adapts… under MIT”并列为 waisiwei17 来源；waisiwei17 的 LICENSE 却是 PolyForm。上游该处声明冲突未解决；本包不把其作为已确认可用的 MIT 代码，也不据其笼统声明再许可。 |
| `chanhf/sony-a7c-menu-touch-2.03` | 本地目录名 `sony-a7c-menu-touch-2.03-main`；工作区记录给出的 URL 为 https://github.com/chanhf/sony-a7c-menu-touch-2.03 | **完全排除**；其许可证/notice 副本已从公开树移除 | 根 LICENSE 为 PolyForm Noncommercial 1.0.0，NOTICE.md 却写 “License: MIT”；冲突未澄清。此前仅作 offset/known-bug 参考，不随附其源码或素材。 |
| `huannanfeng/a7c-203-look-kit` | https://github.com/huannanfeng/a7c-203-look-kit ；本地快照 `e0ac3c2d086814a4b5643d4f17273008509207c7` | 仅研究参考，**不随包其代码/二进制** | 快照根 MIT 只覆盖原创部署/工具代码，明确排除 Sony 衍生 `zvc_fl4_203.ko`、`zvc_all_sel1.elf`、`hook4.bin`；这些排除项均不在本包。未随附其 MIT 文本，因为不分发其文件。 |
| `ma1co/Sony-PMCA-RE`、`ma1co/fwtool.py`、`ivica00/bionz-x-research`（除经 tinthien 的四个文件） | 公开上游 | 仅方法/归属参考，**不附其程序、固件研究产物或大体量资产** | ivica00 的 `pack_mod*.py` 来源已单列为上表随包 MIT 文件；其主机仿真器等其他内容不随包。其余项目不随包，未主张其许可覆盖本包。 |
| 其他曾查阅的公开/社区项目（如 `QAQLeonard/a7c2-tools`、`cokeenet/zve10-qemu` 等） | 仅研究记录 | **无文件** | 名称只作研究致谢；未复制源码、图标或截图，不表示任何一方背书。 |

表中 URL 仅用于来源识别，不表示本包已获作者/Sony 认可或验证其当前在线内容。

## 3. 上游 PolyForm / MIT 冲突如何处置

1. **不能统一授权**：MIT 与 PolyForm NC 1.0.0 不是同一许可。项目可以为自己有权许可的原创代码选 PolyForm；已经由上游以 MIT 提供的文件仍保留 MIT 权利，不能仅凭项目通知把它们改成“只准非商用”。反过来，把来源不明/另有 PolyForm 声明的组件擅自标成 MIT 也不行。
2. **以文件为单位遵守实际授权**：本包随附的四个 MLV2 文件有独立的 ivica00 MIT 文本；项目自有文件按 PolyForm；二者并列而非合并。未声称“全包 MIT”，也未声称“全包 PolyForm”。
3. **冲突部分实际移除**：tinthien 快照涉及的 waisiwei 派生部分和 chanhf 整套材料均不在本包。若未来恢复，须先取得权利人澄清/许可并重新审查，不能只删 NOTICE、改 README 或选择更宽松文本。
4. **官方素材不参与代码许可讨论**：Sony 固件/UI/图标/字体/截图/官方像素衍生表不属于可被项目 MIT 或 PolyForm 重新授权的代码；当前均不随包，详见 [NOTICE.md](NOTICE.md) §3。

## 4. 未随包的运行/构建依赖

未包含 GCC/Clang/Zig、ARM 工具链、QEMU、Python、NumPy、Pillow、Zadig、libusb-win32、pyusb、libusb_package、驱动或固件。需要时从各自正式来源取得并遵守其许可；本包不重新授权它们，也不以提及名称表示合作或背书。

