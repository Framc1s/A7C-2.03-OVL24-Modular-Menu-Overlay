# page_abi — 自定义功能页模块化 ABI（隔离参考实现）

本目录是 A7C II 式菜单「我的菜单 / 自定义页」的主机侧隔离参考实现。
它不修改 `src/ovl19/` 或 `src/ovl18/`，不代表 OVL19 已集成，也不包含相机、
UI 重绘、动态模块加载或实机验证。

## 目录与稳定边界

- `abi/`：页面模块唯一允许包含的稳定 ABI 头（PAGE_ABI_VERSION 1.1，0x00010001）。
  含 `page_abi_layout.h`（仅模板几何常量；预算/pitch 等 host policy 不进 ABI）。
- `host/`：主机侧实现，包括 Menu Core、固定 arena、注册表验证器、资源校验、
  `page_legacy_v1_0.c`（冻结 v1.0 校验/呈现）与 `page_host_policy.h`（host 初值）。
- `tests/page_abi/fixtures/`：旧 3 个 v1.0 fixture（用冻结头编译，走 legacy）+
  4 个 v1.1 strict fixture（`option_dialog` / `rows_strict` / `adjust` / `progress`）。
- `tests/page_abi/frozen_v1_0/`：冻结 v1.0 头、预编译旧对象、对象元数据与旧 trace 基线。
- `tests/page_abi/strict_rejects/`：`strict_rejects_legacy_style` 反例用的编译兼容头。
- `tests/page_abi/mocks/`：mock 渲染后端 A（文本/widget）与 B（SD 复合图像风格）；
  两套均输出可归一化的 `SEM|...` 语义行，旧 `A|`/`B|` 行冻结。
- `tests/page_abi/test_page_abi_host.c`、`test_old_binary_objects.c`、
  `test_strict_rejects_legacy_style.c` + `run_host_tests.sh`：主机单测与构建脚本。

稳定 ABI 只有 `abi/page_abi*.h`。Menu Core 结构、注册表布局、渲染后端 vtable、
widget/font/SD 资源格式与 Sony 私有地址均不在此层。页面模块编译时只开放
`abi/` 与自身 fixture 头路径，不能意外 include 主机内部头。

主机内部 `host/` 下的 `page_core_t`、`page_registry_t`、`page_arena_t`、
`page_backend_t`、渲染适配和诊断码实现可随框架升级，不属于页面稳定 ABI。

## 职责划分

1. **Menu Core**：导航栈、焦点/隐藏状态、PLAY/S1 暂隐与 MENU 恢复、OFF/原生
   菜单回退、声明式 list/grid 光标与边界折叠、生命周期调用顺序。
2. **Page Descriptor**：稳定字符串 `page_id`、标题、类型、`parent_id`、
   `sort_order`、ABI 版本、`state_bytes`、资源清单、声明式 payload 或 custom 标记。
3. **Page Ops**：仅自定义页使用，按需填写 `init/deinit`（固定内存 create/destroy）、
   `enter/exit`、`suspend/resume`、`handle_action`、`render`。声明式页 `ops == NULL`。
4. **Services**：有界 `gfx`（语义 panel/selection/text，不含字体/图像句柄）、
   `text`、只读 `input` 快照、页作用域 `storage`、页作用域 `resources`、`log`。
   没有 allocator、ticker、核心导航或设备地址。
5. **Host Builder/Validator**：`page_registry_build()` 检查 ABI/结构体大小、重复
   `page_id`、悬空父级/自环/循环、子页链接、非法动作、缺失回调、state 配额与
   祖先链、资源数量/预算/缺失/大小/SHA-256。严格模式拒绝整张 registry；隔离
   模式剔除坏页并保留有效页。

## v1.1 增量（只追加，不改旧字段/枚举/回调顺序）

- `PAGE_ABI_VERSION = (major << 16) | minor = 0x00010001`。
- 版本一致：descriptor 与 ops 的 `abi_version` 必须完全一致；共同 minor=0 走冻结
  `page_legacy_v1_0`（legacy）路径，共同 minor=1 走严格（strict）路径。
- 结构体尺寸：descriptor/ops 接受 `*_SIZE_V1_0` 前缀或 `>= *_SIZE_V1_1` 的
  covering 结构（仅 covering 才读尾字段 `archetype` / `on_host_event`）；
  `page_host_event_t`、`page_ui_row_t`、`page_ui_service_t` 要求精确 `*_V1_1`。
- 尾插字段：`page_services_t.ui`、`page_ops_t.on_host_event`、
  `page_descriptor_t.archetype`；新增 `PAGE_UI_ROW_STYLE_*`（LIST/OPTION）与
  `page_ui_submit_row()` 语义行提交（同帧同槽唯一、LIST/OPTION 单焦点、联合像素
  预算、越界/越槽/超长/重复均拒绝+日志+`frame.failed`）。
- 严格路径：`PAGE_ARCHETYPE_*` 域/模板槽/吸附容差/状态范围/chevron 保留带/
  `TOGGLE_TRACK` 仅 legacy/原始行带 text 拒绝/文本像素预算；`page_core_render`
  每次重置隐式帧上下文，`template_focus` 每帧消费一次，重入被丢弃并计数。
- 事件通道：`HOST_EVENTS` 须 custom + covering ops + `on_host_event != NULL`；
  事件头校验、有界单槽合并（PROGRESS 覆盖最新、终态锁存优先）、resume 快照、
  exit 前解绑丢弃、`seq` 从 1 递增、回调 `REDRAW` 立即重绘一次。
- `FEATURE_PAGE` 要求祖先链先注册且走到 `mymenu`（深度上限 4）；
  `page_registry_unregister()` 从叶到根注销，有子页返回 `PAGE_RC_ERR_BUSY`。
- host policy 初值在 `host/page_host_policy.h`（吸附容差 2px、选项 pitch 50/最多 6 行、
  选项行可用文本宽 421px、文本预算 LABEL 300 / VALUE 150 / TITLE 400 / DIALOG 300 /
  ADJUST 220 / HINT 560、行内可用宽 480px、行最小间隙 10px 等），由后端字体度量
  标定，不写入 ABI；改动初值不升 minor。

## 兼容策略（ABI v1）

- `PAGE_ABI_VERSION = (major << 16) | minor = 0x00010001`（v1.1 末尾追加）。
- 主版本必须完全一致；页面次版本不得高于主机次版本。
- 次版本只允许在版本化结构体尾部追加字段并增大 `struct_size`；字段顺序、
  枚举数值、回调签名/顺序永不改变。无法追加进旧回调表的变化必须升 major。
- 同一目标编译器/ISA/指针宽度/字节序/调用约定；不是跨架构序列化 ABI。
- 持久身份只用 `page_id` 字符串；数组下标仅用于本次会话显示/诊断。

## 新增页面时改哪些文件

- **普通声明式页**：新增一个 `page_<id>.c`（静态 `page_decl_t` +
  `page_descriptor_t`，ops 为 NULL），在静态注册数组加一行 `{ &desc, NULL }`。
  不需要改 Menu Core、状态机或渲染器。
- **复杂命令式页**：新增一个 `page_<id>.c`（descriptor + ops + 固定 state 结构 +
  services 调用），在注册数组加一行 `{ &desc, &ops }`。不需要改 Menu Core。
  只有需要新的服务/绘制原语时才动稳定 ABI（次版本/主版本流程）。
- **官方渲染后端替换**：只换主机侧 `page_render_backend_t` 实现和绑定；
  页面源码及稳定 ABI 不变。

## 主机测试

在 `a7c-menu-overlay/` 下运行（任选可用 C99 编译器；本环境用 `zig cc`）：

    bash tests/page_abi/run_host_tests.sh
    ZIG=/path/to/zig PAGE_ABI_OUT=/path/outside/low-integrity bash tests/page_abi/run_host_tests.sh
    PAGE_ABI_SANITIZE=1 bash tests/page_abi/run_host_tests.sh

- 脚本用 `-std=c99 -Wall -Wextra -Werror -pedantic`；新 fixture 仅含 v1.1 `abi/` 头，
  旧 3 fixture 用冻结 v1.0 头编译（minor=0 -> legacy）。公共 host/test/fixture
  目标文件只编译一次，仅替换 `mock_render_a.o` / `mock_render_b.o` 链接两个可执行
  文件；归一化 A/B 输出一致、A 重跑逐字节一致、无堆分配符号。
- 兼容四类分开跑：`old_binary_objects`（冻结预编译对象直链 v1.1 host 走 legacy）、
  `old_source_recompiled`（旧源码用冻结头重编）、`strict_rejects_legacy_style`
  （同一旧源码以 minor=1 重编，旧式绘制被 strict 拒绝）、`new_strict_pass`
  （新 v1.1 fixture）。旧对象 trace 另与 `frozen_v1_0/legacy_trace_baseline_a.txt`
  （v1.0 快照树生成）逐字节比对。
- 历史 ABI 验收报告保存在上游资料中（未随本部署仓库分发，旧报告保持原样）。

以上均为 host 证据，不是 OVL19/SD 集成或实机/QEMU 证据。
