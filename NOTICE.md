# NOTICE：许可、素材与再分发边界

> 生效：2026-12-21（公开版发布门禁）。本页是可执行的发布规则和权利范围说明，**不是法律意见，也不是无侵权保证**。它不修改 [LICENSE](LICENSE) 或任何第三方许可原文。

## 1. 项目自有代码：PolyForm Noncommercial 1.0.0

**仅限项目作者原创且有权许可的代码、测试、构建脚本和文档**，按 **PolyForm Noncommercial License 1.0.0** 提供：

- 全文与条款 URL：[LICENSE](LICENSE)、[LICENSES/PolyForm-Noncommercial-1.0.0.txt](LICENSES/PolyForm-Noncommercial-1.0.0.txt)。
- `Required Notice: Copyright (c) 2026 A7C OVL24 contributors.`
- 它只许可非商业目的；不是 OSI 认可的开源许可证，也不等于可商用、可闭源商用或可再许可。分发时必须随附条款（或 URL）与 Required Notice。
- 这个选择**不覆盖第三方文件，也不构成对 Sony 素材的授权**。明确标有 MIT 的上游文件仍受其自己的 MIT 许可约束，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## 2. 上游许可分开处理，不统一授权

- 随包的四个 MLV2 支持文件有可分别追溯的 **ivica00/bionz-x-research MIT** 来源（经 tinthien7918 快照）；MIT 文本、版权与修改链保留在 [LICENSES/](LICENSES/README.md) 和文件自身 NOTICE 中。**MIT 允许的用途（包括商业用途）不因本项目选择 PolyForm 而被撤销**；PolyForm 只约束项目有权按它许可的原创部分。
- tinthien7918 快照把部分 waisiwei17 来源组件称作 MIT，而 waisiwei17 自己的 LICENSE/NOTICE 明确写 PolyForm Noncommercial 1.0.0。对这部分，两种上游声明**相互冲突，本包不判断哪一种有效，也不把任何一方当成统一许可**。因此本公开版不包含这些 waisiwei17 派生组件，仅保留其 NOTICE/许可作文档归属；如要恢复相关源码或二进制，须先取得相应权利人的明确澄清/许可。
- chanhf 的快照同样存在根 LICENSE（PolyForm）与 NOTICE（自称 MIT）冲突；其文件、素材及许可证副本均不随本包分发，仅作为研究来源列出。详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## 3. Sony 官方素材与图片：当前公开包全部不随包

**Sony 固件、更新/恢复包、原厂字体、UI、图标、菜单截图、由官方像素生成的表，以及机主实拍照片，均不由本项目代码许可证授权，也没有 Sony 的授权、赞助或背书。** 本项目与 Sony Corporation 无隶属关系。

公开版作出以下明确取舍：

- **不包含任何位图/照片/截图**：候选包中的 17 张 QEMU 截图/联系表/差异图及 1 张机主实拍照片均已移出公开包。QEMU 图含原厂 UI 画面；实拍照片虽由机主提供，仍同时涉及机主版权、Sony 界面元素与可能的环境隐私，不能仅凭“机主提供”当作可再分发素材。原始文件留在未发布的工作区，未修改。
- **不包含两种由官方像素/截图衍生的紧凑几何表**：`ovl15_icon_masks.h`（从参考截图提取的侧栏/底栏轮廓矩形）和 `ovl24_badge_digit_rects.h`（从原厂数字 raw 生成的矩形）。二者改由用户在本地、用自己有权使用的输入生成，生成结果不提交、不上传。工具与步骤见 [docs/BUILD_AND_TEST.md](docs/BUILD_AND_TEST.md) §5。
- **不包含**原厂 `.ttf`/`.ltt`、解码 RGBA raw、`a7c2_ui.pack`、固件/备份、可部署 mod/bundle/驱动包；也不附 QEMU 运行环境或整盘镜像。

保留的源码和文档中仍有设备型号、固件/符号/协议常量、接口名称、菜单短标签、功能映射、量测得到的色值与排版规则等互操作信息。这些是为兼容与复现所必需的**事实性/功能性记录**，不是官方字体、图像、图标或固件的副本，也不因此获得任何 Sony 许可或背书。若权利人认为某项仍属其受保护表达，请勿将其用于超出适用法律允许的用途；本项目不作法律保证。

## 4. 公开版操作清单

| 类别 | 具体内容 | 规则 |
|---|---|---|
| **允许发布** | 项目原创源码、脚本、测试、中文文档、文本证据、工具；随包四个 MIT 文件及其完整 notices；[LICENSES/](LICENSES/README.md) 中的归属文本 | 项目原创部分遵守 PolyForm；MIT/第三方文件遵守各自条款并保留 notices；不得声称 Sony 授权或背书。 |
| **需用户本地生成，禁止上传生成物** | `ovl15_icon_masks.h`：`tools/gen_rail_masks.py` 加自己的合法参考帧；`ovl24_badge_digit_rects.h`：`tools/gen_badge_digits.py` 加自己的合法 raw；供自行构建的官方字体/pack/raw/固件输入 | 只在你合法取得的本地环境运行；输出已加入 [.gitignore](.gitignore)。公开仓库、Issue、Release、ZIP 不得包含生成物或输入。 |
| **禁止上传** | 上述官方输入及生成结果；任何 QEMU/相机截图、官方图标/字体、实拍原图或其裁剪/联系表；设备序列号、USB 实例后缀、凭据、私有路径、会话/job 数据；可部署 mod/bundle/pack、备份/固件、驱动配置 | 不因去除元数据、改名、重新压缩、转格式或“仅研究”而变为可发布。机主照片若日后考虑公开，需另行处理机主授权、Sony 画面元素、环境隐私并重新审查；当前版本不包含。 |

## 5. 免责声明

本包按“现状”提供，不附任何明示或默示担保。许可范围以各原文为准；使用、修改、再分发者应自行核对其具体场景。涉及相机写入的历史说明不构成本包提供安装/恢复工具或已获实机验证的表示；本包不含可部署二进制，也不授权任何人自动操作相机、驱动或部署。

