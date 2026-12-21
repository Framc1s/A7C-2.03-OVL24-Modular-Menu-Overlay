# 架构：从 mlv2 到页面 ABI

> 目标平台：Sony ILCE-7C FW 2.03。本文描述本发布包中实际保留的 **OVL24-fix2** 源码结构；它是逆向/互操作研究实现，不是 Sony 官方架构。

## 1. 分层总览

```mermaid
flowchart TB
    subgraph STOCK["原厂 / 既有运行时（不在本包）"]
        FW["ILCE-7C FW 2.03 + mlv2 core / req / guard"]
        NAT["原厂 Layer / Panel / Label / TextSprite + 菜单核心"]
        SD["nflasha10: /tmp/images 下三份原厂字体 + 已验签 a7c2_ui.pack"]
    end

    subgraph OVERLAY["OVL21 全菜单 / 原生层（源码在本包）"]
        FM["ovl15_fullmenu_mod.c — 生命周期 / 输入钩子<br/>ovl15_fullmenu.h — 继承事件映射"]
        MODEL["menu_model.c — 导航/焦点/展开状态机"]
        WIDGET["overlay_widget_fullmenu.c — 原生 widget 池"]
        OVL21["ovl21_native.c — SD pack / 图标 / rail 后端"]
    end

    subgraph BRIDGE["OVL22 模块化桥（本包重点）"]
        GATE["ovl22_bridge.c — MyMenu 入口 / 映射 / 层叠"]
        REG["ovl22_pages.c — 页注册与 hub 自动发现"]
        CORE["page_abi host — registry / core / arena"]
        BACK["ovl22_backend.c — 语义原语 → 原生 widget"]
    end

    subgraph PAGES["页面（只使用稳定 ABI）"]
        P0["page_mymenu.c — mymenu hub"]
        P1["page_demo_list.c / grid / dialog / adjust / progress / custom_list"]
    end

    FW --> FM
    FM --> MODEL
    FM --> GATE
    GATE --> REG
    REG --> CORE
    PAGES --> CORE
    CORE --> BACK
    BACK --> WIDGET
    WIDGET --> NAT
    MODEL --> WIDGET
    OVL21 --> WIDGET
    SD --> OVL21
    SD -. 缺失/验签失败 .-> NAT
```

代码入口在 [source/a7c-menu-overlay/src/ovl24-keys-fix2/](../source/a7c-menu-overlay/src/ovl24-keys-fix2/)，主机 ABI 在 [source/a7c-menu-overlay/src/page_abi/](../source/a7c-menu-overlay/src/page_abi/)。

## 2. 构件职责

| 构件 | 主要文件（相对 `source/a7c-menu-overlay/src/`） | 职责与边界 |
|---|---|---|
| mlv2 链 | 不随包分发；构建只需 [最小 MLV2 打包/链接支持](../source/a7c-menu-overlay/work/sony-a7c-lut-and-menu/fw202_src/mlv2/) | 主机把 core/req/guard/mod 上传到 RAM `/tmp_bt`；`core.bin`/`mlv2.req`/guard 与 mod 由既有链加载；本包不运行它 |
| OVL21 全菜单 | `ovl24-keys-fix2/ovl15_fullmenu_mod.c`、`menu_model.c`、`overlay_widget_fullmenu.c`、`ovl21_native.c`、`menu_*.c` | 原厂式全菜单的 ticker、生命周期、焦点/展开状态机、左 rail/原生 widget 池、SD 资源后端；对非目标栏目保持旧行为。fix2 修正的是继承的物理键常量源头，不扩大键位范围 |
| OVL22 桥 | `ovl22_bridge.c`、`ovl22_pages.c`、`ovl22_state.h` | 在 MyMenu 的「模块化页面」行挂 gateway；映射 canonical ACT 到 ABI 输入；在底层保留 OVL21 父菜单；管理页面注册/激活/返回。fix2 撤销了 fix1 的 bridge 反向补偿，不再修改 OVL21 状态机 |
| ABI host | `page_abi/host/*.c` | 页面 registry 校验、Menu Core 栈、固定 arena、严格绘制预算、事件队列、帧事务；独立于 Sony 地址/资源格式 |
| ABI backend | `ovl22_backend.c` | 把 ABI 的 `panel`/`selection`/`text`/`submit_row` 语义原语映射到 OVL21 原生 widget 池；按 archetype 持有标准/弹窗/调整/进度模板 |
| 页面 | `page_mymenu.c`、`page_demo_*.c` | 声明式或 custom 业务内容；只 include 稳定 ABI 头和本工程页面工具头；不直接接触 Sony 地址、字体或图像句柄 |

## 3. 状态、内存和可重定位约束

- 可写状态集中在 BSS carve-out：既有 OVL21/桥用静态 BSS，页面自身只通过 `state_bytes` 在固定 arena 内获得内存（总预算 4096 B）。页面不使用 `malloc/calloc/realloc/free`，不启动 ticker/线程。
- OVL24-fix2 mod 审计记录（[fix2-mod-audit.json](../evidence/fix2-mod-audit.json)）：`code=104224`、`BSS=491520`、`code+BSS=595744 < 614400`；SMOD 含 `RLC1 nlib=2,nrel=88`；目标文件与最终 ELF 的禁用重定位（`ABS32/RELATIVE/GOT/...`）为 0，最终 ELF 无重定位节（既有构建门）。
- 页面描述符、ops、声明式 items 和字符串都在运行时由 BSS 中的结构指向静态只读字符串/数组；**链接镜像不放需要绝对重定位的指针初值**。新增页要沿用 `ovl22_pages_build()`/setup 函数的运行时构建方式，不能用静态指针初始化破坏无重定位约束。
- 新增页的 `PAGE_ABI_MAX_PAGES=32` 是 ABI 上限；当前 OVL22 桥的物理槽 `OVL22_PAGE_SLOTS=8`（已用 7）是更紧的集成预算。加页前检查 `ovl22_state.h` 与链接 BSS 余量，不默默扩容。

## 4. MyMenu 入口与自动发现

1. `ovl15_fullmenu_mod.c` 中的 OVL21 菜单在 category 0（「我的菜单」）显示模块化页入口；该入口是 OVL24 目标域唯一修改入口。
2. `page_mymenu_setup()` 创建 root page `id="mymenu"`，标题「模块化页面」，`PAGE_DESCRIPTOR_FLAG_NONE`；它要求资源；`ovl22_pages_build()` 再扫描已注册页面，把 `flags & FEATURE_PAGE` 且 `parent_id == "mymenu"` 的直接子页，按 `(sort_order,page_id)` 填入 hub 的声明式列表项。
3. 因此新增**直接子页** = 新建 `page_<name>.c` 的 setup 模块 + 在 `ovl22_pages_build()` 注册数组加一行；不需要改 hub 列表生成逻辑或 Menu Core。
4. 当前 demo 槽：`mymenu` 根、`page_demo_list`、`page_demo_grid`、`page_demo_custom_list`、`page_demo_dialog`、`page_demo_adjust`、`page_demo_progress`。QEMU 精简演示主要查看 hub 中的「只读项目 A」单行列表；其他 demo 只保留接口/历史样例，**不等同于视觉验收**。

## 5. 页面显示与父菜单层叠

OVL24 的关键层次决定：

- OVL21 原生画面不销毁。标准页只从 ABI panel 槽 **36** 起追加面板；文本使用物理槽 **0,1,16..64**，保留 OVL21 的 panel 槽 0..35、label 槽 2..15，以保留真实二级父菜单和 rail。
- `STANDARD_LIST_GRID` 主面板 `x=136..639` 区外，`x=48..135` 的原厂父菜单片继续可见（`#111` + 2px `#333` 分隔 + 徽记/首字），不是全屏清黑，也不是把完整父菜单永久展开。
- `MODAL_DIALOG`、`ADJUST_FULLSCREEN`、`PROGRESS_RESULT` 用各自冻结/扩展模板画 shell 与 scrim，覆盖父片；返回标准页时隐藏这些层并按宿主规则恢复父片。详见 [VISUAL_SPEC.md](../VISUAL_SPEC.md)。

## 6. 输入、生命周期和启动/退出

### 6.1 输入

- **fix2 的 canonical 输入链**：固件 2.03 的 `KEY_TACT_RIGHT=0x1af`（硬件 remap base `0x15010070`）给出物理 **RIGHT 按下 = `0x15010072`**，`KEY_TACT_LEFT=0x15`（base `0x15010080`）给出物理 **LEFT 按下 = `0x15010082`**。`ovl15_fullmenu.h` 的 `OVL15_KEY_*_PRESS` 常量按此定义，`ovl15_fullmenu_mod.c` 的继承 mapper 输出 `ACT_RIGHT`/`ACT_LEFT`；`menu_apply()` 与 bridge 因此消费同一套 canonical 语义。
- `ovl22_bridge.c` 的 `map_action()`：`ACT_LEFT→PAGE_INPUT_LEFT`、`ACT_RIGHT→PAGE_INPUT_RIGHT`（fix2 已撤销 fix1 的桥接层交换）；gateway 行只接受 `ACT_RIGHT`（以及 ENTER）进入 ABI 页，LEFT 由 ABI core 弹栈回原生。页面拿到的 `handle_action` 相当于 `PAGE_INPUT_*`。fix2 不改其他栏目的行为，只是让共享映射恢复正确的物理语义。
- **fix1 历史对照**：fix1 曾在 `map_action()` 把继承 `ACT_LEFT` 换成 `PAGE_INPUT_RIGHT`、`ACT_RIGHT` 换成 `PAGE_INPUT_LEFT`，并让 gateway 接受 `ACT_LEFT`；由于源头常量未改，07:40 机主实测 RIGHT 仍返回上一级、LEFT 仍进入下一级。fix2 修正源头宏后，若仍保留该补偿就会双重交换，因此补偿必须同时撤销。
- **当前实机状态**：机主于 2026-12-21 17:54 +08:00 明确反馈 fix2“现在测试通过了”。根因与 5 行语义改动见 [evidence/fix2-truth-table.md](../evidence/fix2-truth-table.md) 与 [evidence/fix2-source.diff](../evidence/fix2-source.diff)。
- 页面动作只被投递给当前栈顶页；不自动注入输入、不改变全局菜单处理。

### 6.2 状态机

```text
STOCK --(Mods ON / 手动)--> CUSTOM_VISIBLE
   ^                            |-- MENU/PLAY/S1/UP 等宿主帧事件 --> CUSTOM_SUSPENDED
   |                            |-- 显式 返回原生 / Mods OFF / fail-closed --> STOCK
   +---- next MENU (仅允许路径) --+
```

细节以 OVL21 `ovl15_fullmenu_mod.c` 源码为准。页面自身回调顺序是 `init → enter → (handle_action / on_host_event / render)* → suspend → resume → ... → exit → deinit`；声明式页不提供 ops，由 Menu Core 管理。

### 6.3 安装/加载

mlv2 链在冷会话将四段 staged 到 `/tmp_bt`，F5 通过 stock/zero、pack 回读与看门狗/I0 后，唯一一次 install 让 guard/core 接管；失败或 OFF 必须回原生。`/tmp_bt` 是 RAM，冷启清空；pack 是 flash 持久。**本包不包含这些链的执行脚本或二进制**，只保留重构后的 mod 源码与说明。

## 7. SD 资源与 fail-closed

- 运行期 pack 路径固定 `/tmp/images/a7c2_ui.pack`；正式 pin 是 `84032 B / 55b4ccba…938fc`（旧/新字节相同）。`a7c2_pack.c` 校验 magic/version/长度/sha/记录边界；`ovl21_native.c` 打开已验签 pack，缺失/失败就关闭已创建对象并保留已验证的旧 rail 画面。
- 旧/新 pack 记录包含 rail 瓦片、行图标所需资源与数字字体相关数据（研究用途）。**这些是从官方资源衍生的受限内容，不随本包发布**；源码中的几何表/哈希不足以代替 pack。不要从非官方来源下载他人提取物；合法生成步骤见 [BUILD_AND_TEST.md](BUILD_AND_TEST.md) §5。
- ABI 页面资源通过 `page_resource_req_t` 清单声明（id/size/sha256）；resource 服务失败时页面应返回错误，不发布半帧；registry 在加载前验证全局资源预算。

## 8. 兼容性与修改范围

- 稳定 ABI 只有 `page_abi/abi/page_abi*.h`；`host/` 实现、`ovl22_*` 桥、widget 池和 Sony 地址不是页面 ABI。
- fix1（历史）相对旧 OVL24 的改动集中在 `ovl22_bridge.c`（映射/gateway）、`overlay_widget_fullmenu.c/.h`（只读字体探测、数字 fallback、新 panel 槽）及构建输出目录/observer 物理 ID；其中 UI/1–5 已由机主 07:40 实机目验通过，左右键桥接交换未在实机达成预期。**fix2（当前）**在此基础上只改 5 行语义：`ovl15_fullmenu.h` 两个物理键常量、`ovl22_bridge.c` 两条 `map_action()` 分支与 gateway 条件；`menu_model.c`、UI/字体/数字实现、ABI 核心、页面、`ovl22_backend.c`、`ovl21_native.c`、`ovl15_fullmenu_mod.c` 未改，pack 字节不变。数字 fallback 用的 `ovl24_badge_digit_rects.h` 与侧栏用的 `ovl15_icon_masks.h` 仍须用户从合法本地输入生成，不随公开包。
- 新增功能页只能使用 ABI v1.1 并挂在 `mymenu` 域；不得为页面需求改全局映射、原厂栏目或稳定结构的前缀。ABI 规则见 [PAGE_ABI_V1.1.md](PAGE_ABI_V1.1.md)，步骤见 [EXTENDING.md](EXTENDING.md)。
