# 发布说明与权利边界

- 本公开部署分支及对应 GitHub Release 由项目权利人发布，面向**非商业研究、学习与设备互操作测试**；禁止商业售卖、付费代装、租售或捆绑商用。
- `deploy/ovl24-fix2-deploy-repo-20261221/` 为 2026-12-21 生成的 fix2 完整部署交接包，为保证其 `SHA256SUMS`（159 项）与 preflight pin 完整，包内文件原样保留；包内 `LICENSE`、`NOTICE`、`README.md` 中“private / no public redistribution”等表述为交接时原文，本次由项目权利人决定在公开仓库发布本部署分支，仅限非商业研究用途。
- 包内 `a7c2_ui.pack` 为基于官方 UI 资源的互操作研究用资源包；`core/req/guard` 等为既有 MLV2 链段；Sony、α7C、α7C II、ILCE-7C、BIONZ X 等商标归各自权利人所有。本项目与 Sony Corporation 无隶属、授权、赞助或背书关系，也不对上述第三方/官方素材作出任何授权或担保；如权利人提出异议，将移除相关资产。
- 部署涉及相机内存叠层与持久资源写入，错误操作可能导致黑屏、卡死等风险；一切写入风险由机主自行承担。请务必先完成可验证的整盘备份，并由机主本人确认与在场操作，严格遵守 `docs/DEPLOY.md`、`docs/SAFETY.md` 与部署 Skill 中的门禁。
