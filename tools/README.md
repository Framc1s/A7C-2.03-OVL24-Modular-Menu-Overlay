# 发布工具

这些是跨平台的本地文件工具；它们**不访问 USB、相机、驱动、SD 或网络**，只处理本机文件。

| 工具 | 用途 | 边界 |
|---|---|---|
| [verify_release.py](verify_release.py) | 校验发布清单/`SHA256SUMS`/禁用文件/图片元数据/隐私标记/链接/大小预算；只读 | 不替代 `sha256sum`，不修改包；以本地 manifest 为准；不等同法律审查 |
| [check_pack_update.py](check_pack_update.py) | 主机侧 pack 新建/更新/复用的精确哈希判定 | 仅输出决策（`WRITE_NEW`/`REUSE_EXISTING`/`REPLACE_EXACT_PATH_VIA_APPROVED_CHAIN`/`STOP`）；不写不删，不连接相机；真写入必须由已授权批准链做 |
| [gen_badge_digits.py](gen_badge_digits.py) | 从自有合法本地 raw 生成 `ovl24_badge_digit_rects.h` 几何表 | 需 NumPy（不附）与合法本地官方 raw（不随包）；输出确定；不改相机/字体/语言 |
| [gen_rail_masks.py](gen_rail_masks.py) | 从自有合法本地 640×480 参考帧生成 `ovl15_icon_masks.h` 轨迹矩形 | 需 Pillow（不附）；参考帧不随包；项目整理版已去掉原 helper 的内嵌结果常量和旧机路径；只本地运行 |

## 运行

在发布目录根：

```bash
python tools/verify_release.py
python tools/check_pack_update.py --help
python tools/gen_badge_digits.py --help
python tools/gen_rail_masks.py --help
```

Windows 若 `python` 命令不在 PATH，可调用你确认过的 Python 3 解释器；不要使用未知来源的环境。两个生成器均须自行安装依赖并提供自己的合法输入，示例参数见 [docs/BUILD_AND_TEST.md](../docs/BUILD_AND_TEST.md) §4–§5。**它们的输出是官方衍生数据，已被 `.gitignore` 排除，绝不能提交到公开仓库或 Release。** `check_pack_update.py` 是项目自己的只读历史辅助脚本；本包不附 live runner/driver 工具。
