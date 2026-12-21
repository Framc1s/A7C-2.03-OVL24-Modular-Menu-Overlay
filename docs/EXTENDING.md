# 添加新页面 / 新功能

> 唯一允许的挂载域：`我的菜单 → 模块化页面`（ABI root `"mymenu"`）及其后代。  
> 先读 [VISUAL_SPEC.md](../VISUAL_SPEC.md) 与 [PAGE_ABI_V1.1.md](PAGE_ABI_V1.1.md)。稳定 ABI 已冻结；视觉/交互改动不得修改 ABI 前缀字段、枚举值或旧回调。

## 1. 先填“页面处方单”

在写代码前把下列内容写进 PR/设计说明（可参考 `page_demo_list.c`）：

```yaml
page_id: framing.basic        # 稳定小写点分 id，≤48 字符
title: 构图辅助                # 顶栏显示“我的菜单 › 构图辅助”
parent_id: mymenu             # 或 mymenu 下已注册功能页；祖先链须到 mymenu
placement: 我的菜单 / 二级     # 新功能页从二级起步；总深度 ≤4
archetype: STANDARD_LIST_GRID # 也可 MODAL_DIALOG / ADJUST_FULLSCREEN / PROGRESS_RESULT
rows:
  - { label: 参考线, value: 三分法, kind: value }
  - { label: 自动构图, value: 关, kind: value }
interaction:
  UP_DOWN: 焦点逐行移动（含禁用行）
  RIGHT_ENTER: 进入子页/打开弹窗；本只读示例不开放
  LEFT: 由 Menu Core 返回/折叠，页面不拦截
  disabled: 可聚焦、灰字、CONFIRM/RIGHT 无响应
text_budget_note: 文案先写短；注册期/运行时由后端字体测宽拒绝超限
persistence: 只读页面不写任何相机参数、SD 或 Backup
states_to_capture: [普通, 选中, 父菜单遮挡, OFF/ON, 非目标回归]
```

1. **普通声明式 list/grid 优先**：零绘制；cursor、焦点、行、滚动由宿主画。`PAGE_TYPE_DECLARATIVE`，`ops == NULL`，`allowed_actions == 0`，`state_bytes == 0`。
2. **需要交互/复杂绘制才写 custom**：`PAGE_TYPE_CUSTOM`，`ops->render` 必需；每帧在 48 ops / 768 B / 固定 arena 规则内发语义原语。不得使用字体/图像句柄、Sony 绝对地址、堆分配、ticker 或线程。
3. **archetype 选择**：普通设置/只读信息 → `STANDARD_LIST_GRID`；布尔或少量枚举的模态选择 → `MODAL_DIALOG`；数值档位 → `ADJUST_FULLSCREEN`（视觉未验收）；异步进度/结果 → `PROGRESS_RESULT` + `HOST_EVENTS`（【扩展】、视觉未验收）。不要自创滑块、Toast、卡片、新 rail 格。

## 2. 示例：只读「构图辅助」声明式列表（未编入本包）

下面是最小示例，展示 v1.1 字段和当前工程的注册 helper；不是现成已验收功能，文案/功能应替换成你的页面。

```c
/* page_framing_basic.c — 未编入本包的概念示例 */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

#define ROWS 2u
static const char k_label[ROWS][24] = { "参考线", "自动构图" };
static const char k_value[ROWS][24] = { "三分法", "关" };

void page_framing_basic_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "framing.basic";
    static const char k_title[] = "构图辅助";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_decl_t *decl = &s->decl;
    uint32_t i;

    ovl22_set_desc(d, k_id, k_title, k_parent, 20,
                   PAGE_TYPE_DECLARATIVE, PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE,
                   0u, 0u, PAGE_ARCHETYPE_STANDARD_LIST_GRID);

    decl->abi_version = PAGE_ABI_VERSION;
    decl->struct_size = PAGE_ABI_DECL_SIZE_V1;
    decl->layout = (uint16_t)PAGE_LAYOUT_LIST;
    decl->item_count = (uint16_t)ROWS;
    decl->items = s->items;
    decl->grid_rows = 0u;
    decl->grid_cols = 0u;
    decl->visible_rows = 0u;
    decl->default_cursor = 0u;
    decl->reserved[0] = 0u;
    decl->reserved[1] = 0u;
    for (i = 0u; i < ROWS; ++i) {
        s->items[i].label = k_label[i];
        s->items[i].value = k_value[i][0] ? k_value[i] : (const char *)0;
        s->items[i].target_page_id = (const char *)0;
        s->items[i].kind = (uint16_t)PAGE_DECL_ITEM_VALUE;
        s->items[i].row = 0u;
        s->items[i].col = 0u;
        s->items[i].colspan = 1u;
        s->items[i].flags = 0u;
    }
    d->decl = decl;
    ovl22_set_ops_header(&s->ops, 0u);
}
```

> 示例代码是概念页，**没有**加入 `ovl22_pages.c` 或构建脚本，不应被当作已实现的“构图辅助”。仓库中可直接运行的示例是 [page_demo_list.c](../source/a7c-menu-overlay/src/ovl24-keys-fix2/page_demo_list.c)（单行「只读项目 A / 值01」）等演示页。

## 3. 注册与构建接入

1. 把 `page_framing_basic.c` 放进 `source/a7c-menu-overlay/src/ovl24-keys-fix2/`（或在你的 fork 的同层页面目录），函数先声明以免 `-Wmissing-prototypes`：可在私有页头声明，或按现有 demo 的包含约定接 setup。
2. 在 [ovl22_pages.c](../source/a7c-menu-overlay/src/ovl24-keys-fix2/ovl22_pages.c) 的 `ovl22_pages_build()` 注册数组里加：

   ```c
   page_framing_basic_setup(&rt->pages[n]); n++;
   ```

   它若 `parent_id == "mymenu"` 且 `FEATURE_PAGE`，hub 会自动生成列表项（按 `(sort_order,page_id)` 排序）；**不需要改 hub 代码/状态机**。
3. 当前 `OVL22_PAGE_SLOTS=8`，已用 7 个槽，只够 1 个新直接页。加更多页需在架构评审后调整槽数/BSS/内存审计；不能默默越界。`OVL22_PAGE_ITEMS` 也需要同步检查。`PAGE_ABI_MAX_PAGES=32` 只是 ABI 上限，不是本实现当前可用槽数。
4. 在 [build_ovl24_keys_fix2.sh](../source/a7c-menu-overlay/build_ovl24_keys_fix2.sh) 加编译对象并加入 link 命令（以及重定位硬门的对象列表）；否则链接缺少 symbol 或新对象没被审计。不能用修改链接脚本绕过 `R_ARM_ABS32/RELATIVE/GOT` 硬门。
5. 结构/指针初值放 BSS 运行时构建（如示例的 setup），只读字符串可以保持静态；不能把指向这些字符串的静态指针初值放进可写结构而引入 ARM 重定位。

### 3.1 Custom 页（仅当声明式不够）

- 新建 `page_<name>.c`，在 setup 中用 `ovl22_set_ops_header(&s->ops, has_events)`，将 `init/deinit/enter/exit/suspend/resume/handle_action/render`（及需要时的 `on_host_event`）填入 `ops`。声明的 `state_bytes` 必须小于固定 arena 预算，`allowed_actions` 只声明真正处理的 bit。
- `render` 内用 `page_ui_submit_row()` 提交 LIST/OPTION 行（推荐）；其他模板才用语义 `panel/selection/text`，且必须落在该 archetype 的域/template 槽。不要自绘 ROW/RADIO/行带文本或 TOGGLE_TRACK；strict 会拒绝。
- 需要异步状态时：给 custom descriptor 设 `PAGE_DESCRIPTOR_FLAG_HOST_EVENTS`，提供 `on_host_event`，按 PROGRESS/DONE/FAILED/CANCELLED 的 L1–L11 合同处理；不要自建 ticker/线程。宿主事件/帧状态规则见 [PAGE_ABI_V1.1.md](PAGE_ABI_V1.1.md) §6。
- 可参考源目录里的 `page_demo_dialog.c`（原 demo 的旧接口用法）和 ABI 测试 fixtures [source/a7c-menu-overlay/tests/page_abi/fixtures/](../source/a7c-menu-overlay/tests/page_abi/fixtures/)（v1.1 strict 的 `page_demo_rows_strict.c`、`page_demo_option_dialog.c`、`page_demo_adjust_page.c`、`page_demo_progress.c`）。演示/旧 fixture 的视觉不等于已验收视觉。

## 4. 兼容与测试门

1. **先编译 ABI**：页面固定用 C99、`-Werror` 头文件合同；v1.1 页只能 include `src/page_abi/abi/`（和自身 fixture 头），不能意外 include host 内部头。
2. **注册校验**：`page_id` 合法/唯一、parent 存在且先注册、祖先链到 `mymenu`、深度 ≤4、flags/archetype/type/size/callback 匹配、state 总预算、资源数量/大小/SHA 声明完整。任一失败整表 fail-closed（开发隔离模式可剔除坏页，但发布集成必须用严格注册）。
3. **Host tests**：按 [BUILD_AND_TEST.md](BUILD_AND_TEST.md) 建独立输出目录重跑 `968 checks` 两类 mock，并补充你页面的语义/错误路径测试。mock 通过不等于像素视觉通过。
4. **QEMU（有本地合法官方资源/环境时）**：用简体中文 fixture、独立 initramfs；保留全部过渡帧，1× 无缩放/无裁剪对照；跑父菜单部分遮挡审计、非目标栏目逐像素回归、必要 PLAY/S1/UP/OFF、10× ON/OFF、fail-closed。不要只截终态；不要用注入自定义字体替代原厂字体环境。QEMU 产物/大镜像不进本发布包。
5. **实机**：任何页面修改必须另获机主逐次明确授权、按 [INSTALL.md](INSTALL.md) 门禁；QEMU/主机通过不是实机 GO。首轮最小目验由机主做。
6. **文档/证据**：PR 附页面处方单、截图/证据、非目标回归、已知未验收项；不隐瞒模板/字体差异，不把 demo/扩展样式写成官方。

## 5. 常见错误对照

| 错误做法 | 正确做法 |
|---|---|
| 把新功能放成第 9 个 rail 分类或塞到拍摄/曝光 | 只挂 `mymenu` 后代（深度 2 起步，≤4） |
| 在页面里自绘顶栏、底栏、rail、chevron、弹窗外框 | 由宿主模板/原生层持有；页面只填允许域 |
| 为了页面的按键顺手改全局 `ovl15_fullmenu_mod.c` 映射 | 不碰全局键位范围；页面只收 `PAGE_INPUT_*`。按键问题按物理键码→ACT→gateway→bridge→`PAGE_INPUT`→页面的端到端真值表定位（fix2 修的是共享 `ovl15_fullmenu.h` 常量源头，不是扩大键位；fix1 的桥接层单次交换未修复实机左右键） |
| 用自定义字体/新 PUA 码位补数字 | 原厂字体走已接受的矢量几何 fallback；不改系统字体 |
| 文案超长靠截断/省略号/缩字号 | 写短；预算超限注册期/运行时拒绝 |
| 用动态禁用伪装加载 | 用独立进度/结果模板；但该模板目前视觉未验收 |
| 改稳定 ABI 前缀或回调顺序来容纳新页 | 只向后追加 minor；破坏性变化升 major 并评审 |
| 用旧版实机照片、QEMU 结果或 fix1 的“已安装/UI 通过”宣称后续版本实机 OK | 状态按版本分开写：fix1 为历史（已安装、UI 与 1–5 数字徽记由机主 07:40 目验通过，但左右键仍反，fix1 整体不是实机 GO）；fix2 当前依据机主 17:54 的“现在测试通过了”，不扩写成未提供的逐项细节；任何后续版本仍需对应机主反馈 |

## 6. 最小 PR 清单

- [ ] 页面只挂 `mymenu` 域，声明式优先；新增槽位/BSS/重定位已审计。
- [ ] 所有字符串为简体中文、像素预算通过、无截断/换行/省略；不硬编码 render 文案。
- [ ] 单焦点、禁用行、Q12 radio、无新动效；标准页不涂黑父菜单。
- [ ] 生命周期/事件/资源/失败回退正确；无 allocator/ticker/线程；strict 注册通过。
- [ ] 主机 tests 重跑；说明哪些旧对象/字体/QEMU 边界未覆盖；未覆盖不称通过。
- [ ] 视觉/证据文档、许可/来源说明已更新；未引入未授权资产。
