# 页面 ABI v1.1：接口、生命周期与冻结规则

> 稳定值：`PAGE_ABI_VERSION = 0x00010001`（major=1, minor=1）。头文件位于 [source/a7c-menu-overlay/src/page_abi/abi/](../source/a7c-menu-overlay/src/page_abi/abi/)，这是页面唯一可包含的稳定边界；`host/` 是主机实现，不是页面 ABI。  
> 验证范围：主机/模拟后端证据（历史报告 968 checks × mock-a/b；本发布包复跑通过）。不是 OVL21 集成、QEMU 或实机 GO。

## 1. 版本、结构与兼容

- 版本打包为 `(major << 16) | minor`。页面可被主机接受的前提：major 完全相同且页面 minor ≤ 主机 minor；v1.1 主机支持 minor 0/1。
- **描述符与 ops 二者**的 `abi_version` major/minor 必须**完全一致**：共同 minor=0 → 冻结 legacy 路径（旧校验、旧呈现）；共同 minor=1 → strict 路径；不一致 → `ERR_ABI_VERSION`。
- minor 只做**尾部追加**：字段顺序、枚举值、回调顺序/签名不改。`page_descriptor_t`、`page_ops_t` 接受 v1.0 前缀或 `>=` v1.1 covering 结构，只有 covering 才读取新增尾字段；`page_host_event_t`、`page_ui_row_t`、`page_ui_service_t` 要求 `struct_size` **精确等于** v1.1 对应宏。
- 这不是跨架构序列化格式：编译器/目标 ISA/字节序/指针宽度/调用约定固定；破坏性变化必须升 `PAGE_ABI_MAJOR` 并新增校验分支。
- `reserved`/未定义 flag 位必须为 0；未知 archetype (>3) 拒绝。v1.1 结构体最大上限 `PAGE_ABI_MAX_STRUCT_SIZE=4096`。

## 2. 描述符、声明式页面与 custom 页面

`page_descriptor_t` 的稳定字段（按头文件顺序）：

```c
uint32_t abi_version;
uint32_t struct_size;
const char *page_id;        /* 稳定 ASCII id，[a-z0-9._-]，≤48 字符，会话身份只用它 */
const char *title;          /* 非空显示标题（简体中文） */
const char *parent_id;      /* NULL/"" 为 root；新功能页须属于 mymenu 后代 */
int32_t sort_order;
uint16_t page_type;         /* PAGE_TYPE_DECLARATIVE / PAGE_TYPE_CUSTOM */
uint16_t flags;             /* 仅 HOST_EVENTS(1<<0), FEATURE_PAGE(1<<1) */
uint32_t state_bytes;       /* custom 固定状态字节；声明式 0 */
uint32_t allowed_actions;   /* PAGE_ACTION_BIT_*；声明式 0 */
const page_resource_req_t *resources;
uint32_t resource_count;
uint32_t reserved0;
const page_decl_t *decl;    /* 声明式页非空 */
uint32_t reserved1;
uint32_t archetype;         /* v1.1 尾字段；见下 */
```

- `PAGE_TYPE_DECLARATIVE`：`decl != NULL, ops == NULL`；`page_decl_t` 含 `layout`（`PAGE_LAYOUT_LIST=1`/`PAGE_LAYOUT_GRID=2`）、`item_count`、`items`、`grid_rows/cols`、`visible_rows`、`default_cursor`。item 的 `kind` 为 `VALUE=1` 或 `ARROW=2`（ARROW 必填 `target_page_id`）；`flags` 可置 `DISABLED=1<<0`。最多 32 项；Grid 最多 16×8，实际模板为 4×5。
- `PAGE_TYPE_CUSTOM`：`decl == NULL, ops != NULL`，`ops->render` 必须存在；`state_bytes` 为固定 arena 状态请求，`allowed_actions` 声明它处理的动作。生命周期中由 host 清零状态、初始化并在 deinit 后 invalid。
- `PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE`：非空 parent 且注册祖先链必须**先注册**并走到 `"mymenu"`，深度上限 4；不满足 `ERR_BAD_PARENT` / `PARENT_DANGLING`。注册顺序父先于子；注销从叶到根，有子页返回 `BUSY`。
- `PAGE_DESCRIPTOR_FLAG_HOST_EVENTS`：仅 custom 页，ops 必须覆盖 v1.1 且 `on_host_event != NULL`；反向（有回调却无 flag）也拒绝。
- `description.archetype`：`0 STANDARD_LIST_GRID`、`1 MODAL_DIALOG`、`2 ADJUST_FULLSCREEN`、`3 PROGRESS_RESULT`；缺省（v1.0 前缀）按 0。

**声明式示例**（仓库中实际可参考的页面）见 [page_demo_list.c](../source/a7c-menu-overlay/src/ovl24-keys-fix2/page_demo_list.c) 与 [page_mymenu.c](../source/a7c-menu-overlay/src/ovl24-keys-fix2/page_mymenu.c)。所有 items/结构均在 setup 函数中写入 BSS，链接镜像不放带绝对地址的指针初值。

## 3. 回调、服务与动作

`page_ops_t` 签名顺序（不可重排/插入；v1.1 只在末尾追加 `on_host_event`）：

```c
uint32_t abi_version;
uint32_t struct_size;
page_init_fn init;                 /* 固定内存创建；可返回错误码 */
page_deinit_fn deinit;
page_enter_fn enter;
page_exit_fn exit;                 /* reason: PAGE_EXIT_POP/PUSH/NATIVE_FALLBACK/CORE_SHUTDOWN */
page_suspend_fn suspend;           /* reason: PAGE_SUSPEND_USER_HIDE / PAGE_SUSPEND_HOST */
page_resume_fn resume;
page_action_fn handle_action;      /* 仅叶页局部动作 */
page_render_fn render;             /* custom 页必需 */
page_host_event_fn on_host_event;  /* v1.1 尾字段；须配 HOST_EVENTS */
```

`page_init_fn` 实际返回 `int32_t`，`init` 可按头文件返回错误；`deinit`/`exit` 无返回。回调只允许返回 `PAGE_RC_OK(0)`、`PAGE_RC_REDRAW(1)`、`PAGE_RC_NOT_HANDLED(2)`；负数用已定义错误码，不能发明未知正值。`page_core` 对非法返回映射 `ERR_INVALID_RESULT`。

**services**（`page_services_t`）：

- `gfx`：语义 `panel` / `selection` / `text`（v1.1 追加 `ui.submit_row`）；没有字体/图像/颜色/设备地址句柄。
- `text`：测量/文本辅助；实际严格预算由 host 后端字体度量。
- `input`：只读输入快照；`storage`：页作用域键值（键 ≤32 字符）；`resources`：页面声明的资源清单读取；`log`：日志。
- 无 allocator、无 ticker、无直接导航栈、无线程；不能从 callback 重入 `dispatch/render`，重入被丢弃且计数。

**动作**：`PAGE_ACTION_BIT_UP(1<<0)`、`DOWN(1<<1)`、`LEFT(1<<2)`、`RIGHT(1<<3)`、`CONFIRM(1<<4)`；对应 `PAGE_ACTION_CODE_*` 为 1..5。`PAGE_INPUT_*`：NONE=0、UP=1、DOWN=2、LEFT=3、RIGHT=4、CONFIRM=5、BACK=6、SUSPEND=7、RESUME=8、OFF=9。禁用项的 CONFIRM/RIGHT 不改状态；LEFT/框架键按 core 层级。

## 4. 资源、内存与绘制预算

- 固定 arena：`PAGE_ABI_STATE_ARENA_BYTES=4096`；state 对齐 8；注册校验单页和根到子最坏链的累计请求。
- 上限：最多 32 页、栈深 8（新功能页深度 ≤4）、page id 48、title 96、storage key 32、声明项 32、Grid 16×8、每页资源 8 个、单资源 16384 B、单页资源预算 32768 B、全 registry 65536 B。
- 每帧严格绘制：最多 **48 ops**、文本总量 **768 B**；超限拒绝并锁存 `frame.failed`，不截断/clamp。
- 所有原始绘制命令由 host service 入口做 archetype 域检查、模板槽检查、2px 容差吸附（超差拒绝）、状态范围、坏 UTF-8/保留位/预算检查；backend 保留最终裁剪/拒绝权。
- `TOGGLE_TRACK` 和其他 legacy-only 样式只能在 minor=0 legacy 路径；v1.1 strict 拒绝。`ROW`/`OPTION_ROW`/`RADIO` 原始图元和落在列表行带的 raw text 也由 strict 拒绝，必须改用 `submit_row`。
- `page_core_render` 每帧自动开启隐式帧：重置槽占用、`frame.failed` 与 template focus 消耗。页面不需要也不能自报 frame id。

## 5. `submit_row`（v1.1 的推荐行接口）

```c
typedef struct page_ui_row {
    uint32_t struct_size;       /* exact *_V1_1 */
    uint32_t style;             /* LIST=1 / OPTION=2 */
    uint32_t flags;             /* FOCUSED(1<<0), DISABLED(1<<1), ARROW(1<<2 LIST only), CHECKED(1<<3 OPTION only) */
    uint32_t slot_index;        /* LIST 0..6; OPTION 0..5 */
    const char *label;
    const char *value;
    uint32_t reserved;          /* must be 0 */
} page_ui_row_t;
```

（字段顺序以实际头文件为准；调用 `page_ui_submit_row(self, &row)`。）

- **仅 render 内**合法；在其他回调/帧外调用返回 `ERR_OUT_OF_FRAME`；`ui` 服务或 `row.struct_size` 不精确为 v1.1 返回 `ERR_ABI_SIZE`。
- LIST 仅 `STANDARD_LIST_GRID`，OPTION 仅 `MODAL_DIALOG`；空/坏 UTF-8 label、非法 flags/槽号、重复槽、超像素预算等均拒绝；同帧第二个 `FOCUSED` 返回 `ERR_STATE`。
- 宿主的 LIST 槽展开：`ROW(136,43+53*slot,504,53)`、label/value 槽；OPTION 槽：`OPTION_ROW(82,95+50*slot,473,48)`、`RADIO(90,107+50*slot,24,24)`、label/value 槽。展开也会计入 48 ops/768 B 预算。
- 禁用的 `FOCUSED|DISABLED` 合法；值/标签颜色由后端按状态推导。radio 三态只由行 `FOCUSED` 与 `CHECKED` 推导，页面不能直接画盘/环。

## 6. 生命周期与事件通道（HOST_EVENTS）

### 6.1 顺序

1. `init`（固定状态清零后；可失败）→ `enter`（成为可见/聚焦栈顶）。
2. 正常动作 `handle_action`；返回 `PAGE_RC_REDRAW` 或等价需求时 core 可渲染。
3. 暂隐：`suspend(reason)`；恢复：`resume`；全部 overlay 暂隐（PLAY/S1）或宿主 suspend 语义由 Menu Core/OVL21 驱动；恢复仍停留原页/焦点/滚动状态（由页面状态保持）。
4. 返回/退出：`exit(reason)` → 弹栈或回原生/关闭；`deinit` 销毁固定状态。声明式页不调用这些 custom 回调，由 core 管理 cursor/导航。

页面不拥有 ticker/线程/自动帧；`render` 只可在宿主允许的帧内调用。LIFO 页面栈：ABI root LEFT 弹回 OVL21，不在页面里调用全局菜单返回。

### 6.2 `on_host_event` 合同摘要

- 事件类型：`NONE=0`、`PROGRESS=1`（value 0..1000‰）、`DONE=2`（value=0）、`FAILED=3`（value≠0）、`CANCELLED=4`（value=0）。
- 需要 strict + `HOST_EVENTS` flag + covering v1.1 ops + `on_host_event != NULL` 的已进入页；绑定在 enter 前，解绑/丢弃在 exit 前；退出后返回 `NOT_HANDLED`。
- 单槽合并队列：PROGRESS 只保留最新；DONE/FAILED/CANCELLED 终态锁存，此后事件丢弃但返回 OK 并记日志；终态优先于 progress。
- `seq` 从 1 递增，enter 重置；suspend 期间累积，resume 后投递快照；exit 丢弃；每轮最多投递 4 次；`in_event`/非活动/非 suspend/非 render 等条件仅入队。
- 回调返回 `REDRAW` 且条件满足时可立即 render 一次并返回 `PAGE_RC_REDRAW`；其它非 OK 返回会被拒绝记日志。回调内不得重入 dispatch/render。
- 事件 `struct_size` 必须精确 v1.1；major≠1 或 minor>1、坏 kind/value/reserved 等返回相应错误。`EVENT_MAX_HZ=10` 只是参考策略，未实现硬限频。

## 7. 可调整 host policy（不是稳定 ABI）

完整初值在 [page_host_policy.h](../source/a7c-menu-overlay/src/page_abi/host/page_host_policy.h)：吸附容差 2px；OPTION 步距 50px、最多 6 行、radio 槽 44px、右内边距 8px、文本宽 421px；LIST 行内宽 480px、最小间隙 10px；文本预算 label 300 / value 150 / title 400 / dialog 300 / adjust 220 / hint 560 / button 150；事件参考 10 Hz。**这些数值可由后端字体标定评审调整，不因改初值升 ABI minor；降低阈值仍需等同页面表变化的审查。**

`page_abi_layout.h` 的模板几何（640×480、坐标/槽位/chevron 保留带）属于 v1.1 稳定头；pitch/预算等不在其中。

## 8. 兼容与冻结要求

1. v1.1 只允许向后兼容追加；不得重排/缩小现有字段、改枚举数值、改回调签名或顺序、把 host 内部结构暴露为页面 ABI。
2. v1.0 旧页必须继续走冻结 legacy 路径；不能用放宽 strict 检查的方式让旧代码通过。旧二进制兼容结论只对应原报告记录的特定编译器/目标/对象哈希，不外推到其他编译器/ARM。
3. `FEATURE_PAGE` 挂载域、版本一致性、单焦点/预算/区域/事件 L1–L11 规则若要改，必须走新 ABI minor 与 reviewer 评审；不能“为了一个页面”偷偷改核心。
4. **Q11 开放**：上下滚动 chevron 是否可同时可见没有动态官方证据；不要把“至多一个/底部优先”写进 ABI 或验收硬断言。
5. **Q12 已接受**：v1.1 的 mock 初值（未选非焦点空心环）与官方证据不一致只涉及后端外观；主线 OVL24 后端已按 [VISUAL_SPEC.md](../VISUAL_SPEC.md) 修正为实心灰盘，ABI 语义不变。
6. 新增绘制原语/服务必须追加 minor 并更新验证器/测试；破坏性变化升 major；新功能页仍只能挂在 `mymenu` 域，除非另有评审。

## 9. 主机测试状态与未覆盖边界

- 历史实现报告（原环境）：mock-a、mock-b 各 968 checks PASS，ASan/UBSan PASS，ARMv7 仅编译通过，无 ARM 链接/运行结论；四类兼容（旧对象直链、旧源码重编、strict 拒绝旧风格、new strict）分别记录，不混写。
- 本发布包复跑（GCC 13.3.0 / WSL Ubuntu 24.04）：mock-a/b 各 968 checks PASS；A/B 归一化一致、A 重跑逐字节一致；旧源码用冻结头重编 legacy 通过并与 v1.0 baseline trace 逐字节一致；strict 反例 `failures=0`；无堆分配符号。**四个预编译旧对象因含构建机路径而不随包分发，该项明确跳过**，见 [BUILD_AND_TEST.md](BUILD_AND_TEST.md)。
- ABI host 测试不等于 OVL21/真实后端、QEMU 或实机视觉通过；Q11、progress/adjust 视觉、完整旧二进制兼容、动态热插拔/热加载不在保证范围。
- 头文件是最终权威；本文若与头文件/报告冲突，以头文件和对应版本测试为准，并在贡献中修正文档。
