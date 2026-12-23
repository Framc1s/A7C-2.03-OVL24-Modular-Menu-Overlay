# fix2 源码与构建

这里是实际生成 fix2 所需的**完整基础源码快照**，不是只放 diff。`src/a7c-menu-overlay/` 保留构建脚本需要的相对目录结构；`src/README.md` 与 `docs/KEYS_FIX2.md` 说明版本和修复点。

## 内容

- `a7c-menu-overlay/src/ovl24-keys-fix2/`：fix2 overlay 全部源文件/头文件/汇编/页面实现；关键修复在 `ovl15_fullmenu.h`（两个物理键常量）与 `ovl22_bridge.c`（撤销 fix1 bridge 补偿、gateway 条件）。
- `a7c-menu-overlay/src/page_abi/`：页面 ABI v1.1 的 ABI 头和 host 核心基础源码。
- `a7c-menu-overlay/src/overlay5a_api.S`、`overlay_api.h`、`ovl5_trace.h`、`ovl5d_api.h`：构建脚本从 `src/` 包含的共用基础文件。
- `a7c-menu-overlay/build/include/gnu/stubs-soft.h`：softfp 编译桩。
- `a7c-menu-overlay/work/sony-a7c-lut-and-menu/fw202_src/mlv2/{pack_smod.py,mod_v2.ld,reference_layout_a7c203.txt}`：打包 mod 所需输入。
- `a7c-menu-overlay/tools/ovl24/{verify_ovl24_mod.py,ovl24_layout_from_elf.py,layout_budget.py}`：mod 生成后的布局/预算/审计工具。
- `a7c-menu-overlay/build_ovl24_keys_fix2.sh`：fix2 独立构建脚本（输出默认 `build/fix2-mod/`）。

core/req/guard 是既有链的逐字节复用二进制，不是 fix2 新编译产物；其精确 pin、来源与 bundle 拼装见 `assets/manifest.json`、`scripts/build_bundle.py` 和 `evidence/bundle-build.json`。完整 MLV2 源码与工具链不随此 fix2 覆盖包分发，构建 mod 不需要它们。

## 用外部 ARM 工具链重建 mod

工具链是环境输入，不在仓库中。脚本不再硬编码旧 Linux 主目录工具链路径；必须由环境变量指定：

```bash
export ARM_GCC=/path/to/toolchain/bin/arm-linux-gcc
# 可选：同名同目录的 ARM_LD / ARM_NM / ARM_OBJDUMP / ARM_READELF 可覆盖
# 可选：OVL24_BUILD_OUT 决定输出目录；OVL24_BSS 默认 491520

bash src/a7c-menu-overlay/build_ovl24_keys_fix2.sh mod
```

脚本核心逻辑继承既有 fixed builder：使用 `-mthumb -mcpu=cortex-a5 -mfpu=vfpv3-d16 -mfloat-abi=softfp -Os`、`-ffreestanding -nostdlib -fno-builtin -fPIE` 等；检查全部对象及最终 ELF 的 prohibited relocations（ABS32/RELATIVE/GOT 等）为 0，检查布局/BSS 预算，调用 `pack_smod.py` 生成 mod，再用 `verify_ovl24_mod.py` 审计。

成功条件（必须逐字节复现，否则不要交付/部署）：

```text
mod size   = 104760 bytes
mod sha256 = 2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6
FNV-1a-32  = 90e1e169
mod audit  = ok=true, errors=[]
```

本次实际重建命令（在已有工具链的 Linux/WSL 环境；本仓库不依赖它来运行部署）：

```bash
ARM_GCC=/opt/arm-toolchain/bin/arm-linux-gcc \
OVL24_BUILD_OUT=/tmp/ovl24_fix2_rebuild \
bash src/a7c-menu-overlay/build_ovl24_keys_fix2.sh mod
```

其中 `/opt/arm-toolchain/bin/arm-linux-gcc` 只是外部工具链示例路径，**不是脚本默认值或公司电脑必须复制的路径**；本次离线构建的实际外部工具链位置只记录在主机侧的验证日志里，不写进脚本。没有工具链时仍可运行离线 preflight/测试与 `scripts/build_bundle.py --check`；不要为了重建而安装未知来源工具链。

`scripts/build_bundle.py` 用已 pin 的 core/req/guard 与 fix2 mod 在内存中按 manifest 重拼，只有总 130396 B / `b0154d00…` 才允许写输出；`--check` 不写文件。它验证的是实际 fix2 产物，不会把 fix1 mod 打进 bundle。

构建结果及工具警告原文见 `evidence/rebuild-mod.log`、`evidence/rebuild-result.json`、`evidence/mod_audit.json`。
