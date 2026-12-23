# 真值表与离线验收摘要

完整根因与来源见 [fix2-root-cause-report.zh.md](fix2-root-cause-report.zh.md) 与 [../docs/KEYS_FIX2.md](../docs/KEYS_FIX2.md)。本页只列可快速审阅的判定。

| 物理按键 | 固件按下码 | fix2 event→ACT | 父级/原厂栏目 | bridge/ABI |
|---|---|---|---|---|
| RIGHT | `0x15010072` | `ACT_RIGHT` | 展开/进入/更深 | `PAGE_INPUT_RIGHT` |
| LEFT | `0x15010082` | `ACT_LEFT` | 折叠/返回 | `PAGE_INPUT_LEFT` |
| ENTER | `0x15010042` | `ACT_ENTER` | 确认/也可打开 gateway 的 hub | confirm |

## 主机 C 真值表

真实 `menu_model.c` + `menu_grid_data.c` + 真实头文件；物理码输入，无 USB：

```text
OVL15_KEY_RIGHT_PRESS=0x15010072 OVL15_KEY_LEFT_PRESS=0x15010082
PASS OVL21 parent context: physical 0x72=RIGHT=expand/deeper, 0x82=LEFT=collapse/back (22 checks)
```

负对照（同一测试还原 fix1 常量）：

```text
OVL15_KEY_RIGHT_PRESS=0x15010082 OVL15_KEY_LEFT_PRESS=0x15010072
FAIL physical constant names are still inverted
```

完整输出：[host-truth-test.log](host-truth-test.log)。历史归档：[host-test-fix2.txt](host-test-fix2.txt)、[host-test-counterexample-fix1.txt](host-test-counterexample-fix1.txt)。

## QEMU 主场景（离线，不是新实机证据）

| 项 | 结果 |
|---|---|
| 场景/RC | `keys_fix2_hub_list` / 0 |
| 审计 | 27/27 checks PASS（`keys-truth-table-audit.json`） |
| 输入 | 29 条物理码 press，29/29 配对一致；不再用 left/right 别名 |
| `PAGE_DISPATCH in` | `[4,4,3,3,4,3,3,4,3,3]`（4=RIGHT，3=LEFT） |
| `depth` | `[2,2,1,0,2,1,0,2,1,0]`（初始进 hub/list、返回、重入） |
| gateway 重入 | 3 次（初始+2 次），`PAGE_OPEN` 次数 `1,2,3` |
| 方向反转检测 | 0 处 |
| 同状态指纹 | `04-gateway-level2` = `38a0f9c451acde4f`，与 fix1 同状态相同 |
| 渲染回归 | 00–03 raw SHA 与 fix1 official 相同；custom 环境其他 8/8 栏目稳定帧 SHA 与 fix1 相同 |

机器可读：[qemu-summary.json](qemu-summary.json)、[keys-truth-table-audit.json](keys-truth-table-audit.json)、[other-columns-regression.json](other-columns-regression.json)。

## 仍待机主

只有机主按 [../docs/ACCEPTANCE.md](../docs/ACCEPTANCE.md) 在实机确认父级/hub/单 A 的方向与重入、1–5/UI 不回归、其他栏目 canonical，并签核后，fix2 才可标为实机验收通过。**本包状态仍是 NOT GO。**
