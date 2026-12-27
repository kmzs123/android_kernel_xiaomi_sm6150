# BPF_PRELOAD / bpfilter / kbuild userprogs 调研摘要（2026-12-25）

来源：只读调研 subagent `preload-umh-a`；仓库 `/home/kmzs/DSH/android_kernel_xiaomi_sm6150`，分支 `stage3-bpf`。调研快照 HEAD 为 `1ed96a193a99`；当前 HEAD 已前进到 `62f539faa4d0`（本周期编译闭环的 tracing/media/kallsyms/poll 适配未触及本报告路径，结论仍适用）。调研未修改文件、未运行编译、未改 `/home/kmzs/crDroid`。

## 1. 当前完成度与结论

- UMD/UMH、BPF_PRELOAD、bpfilter 的 W1/W2 源码与接入点**已在当前分支**（`kernel/usermode_driver.c`、`kernel/bpf/preload/*`、`net/bpfilter/*`、`kernel/bpf/inode.c` 的 `populate_bpffs` 等）；作者字段保留原作者，kmzs123 作者提交未作为来源。
- **kbuild `userprogs` 基础设施完全缺失**：全树只有 `kernel/bpf/preload/Makefile` 使用 `userprogs`，没有 `scripts/Makefile.userprogs`，`Makefile`/`scripts/Makefile.build`/`scripts/Makefile.clean` 也没有对应规则。本地所有 refs 同样没有。
- **当前 `tools/lib/bpf` 不完整且不可编译**：只有 7 个文件；`libbpf.c` 已包含不存在的 `btf.h`/`str_error.h`，引用未定义的 `section_defs`，缺 `libbpf.map`，缺 `bpf_link__fd`/`bpf_program__attach_iter`/`BPF_PROG_TYPE_TRACING`。W2 #366 `2487db13`（本地 `ac59ad6094e1`）只同步了 `libbpf.c/h`，不能支撑 BPF_PRELOAD。
- **BPF_PRELOAD 运行时需要 BTF**：v5.10 libbpf 的 attach BTF ID 查找依赖 `/sys/kernel/btf/vmlinux` 与 `tools/bpf/resolve_btfids`；`map_iter.c`/`prog_iter.c` 使用 `BTF_ID_LIST`。这纠正了旧报告“iter 不依赖内核 BTF”的表述。
- **用户态 UMD 是目标 aarch64 程序，不是 host 程序**：需要 aarch64 静态 musl libelf/libz（当前 crDroid prebuilts 只有 x86_64 host libelf；`out/` 中的 AArch64 静态 libelf 是 Android/bionic 构建，`__errno` 等符号与 musl 不兼容）。BPF_PRELOAD 目标 libelf 是主要环境缺口。
- **bpfilter 应改为 `userprogs`**：当前 `net/bpfilter/Makefile` 用 `hostprogs-y`、`HOSTCC := $(CC)`，命令行传入的 `HOSTCFLAGS/HOSTLDFLAGS` 会覆盖 Makefile 内 `+=`，且 `--target=aarch64-linux-gnu` 没进入 host flags；产物可能是 x86_64 host ELF 或非静态目标程序。
- **`include/linux/usermode_driver.h` 的 `exit_umh()` 只在 `CONFIG_BPFILTER` 下编译**；仅启用 `BPF_PRELOAD` 时不会清理 `umh_list`，应改为按 `CONFIG_USERMODE_DRIVER` 保护。
- 其余本地适配：`kernel/bpf/preload/iterators/iterators.c` 包含未使用的 `<argp.h>`（musl 无此头）；`net/bpfilter/main.c` 的 `#include "include/uapi/linux/bpf.h"` 在改为 userprogs 后需改成上游相对路径或在 `userccflags` 里加 `-I $(srctree)`。

## 2. 上游 kbuild userprogs 候选提交（5.10 附近为主）

| 提交 | 作用 |
| --- | --- |
| [`7f3a59db274c3e3d884c785e363a054110f1c266`](https://github.com/torvalds/linux/commit/7f3a59db274c3e3d884c785e363a054110f1c266) | 新增 userprogs 基础设施（`Makefile`、`scripts/Makefile.build`、`scripts/Makefile.clean`、新 `scripts/Makefile.userprogs`） |
| [`7f58b487e9ff3ff0f5f29a57172295a41f08a6b5`](https://github.com/torvalds/linux/commit/7f58b487e9ff3ff0f5f29a57172295a41f08a6b5) | Clang 下 userprogs 继承 `--target=` 目标架构 |
| [`8a2cc0505cc4313e6ce2bc8fc1ce3607b410e114`](https://github.com/torvalds/linux/commit/8a2cc0505cc4313e6ce2bc8fc1ce3607b410e114) | bpfilter 改用 userprogs |
| [`9371f86ecb60f6f1f120e3d93fe892bbb70d04c0`](https://github.com/torvalds/linux/commit/9371f86ecb60f6f1f120e3d93fe892bbb70d04c0) | bpfilter 位宽/CC_CAN_LINK 测试思路（4.14 需适配） |
| [`9326e0f85bfaf0578d40f5357f8143ec857469f5`](https://github.com/torvalds/linux/commit/9326e0f85bfaf0578d40f5357f8143ec857469f5) | 仅 `BPFILTER_UMH=y` 加 `-static` 及 Kconfig 依赖 |
| [`1d273fcc2c29343e59658276b77b02e5897a3123`](https://github.com/torvalds/linux/commit/1d273fcc2c29343e59658276b77b02e5897a3123) | userprogs 下 `asm/socket.h` 头路径修复（可选） |
| [`f67695c9962e5f444549b3437fb8d840ec6222c8`](https://github.com/torvalds/linux/commit/f67695c9962e5f444549b3437fb8d840ec6222c8) | `USERCFLAGS`/`USERLDFLAGS`（强烈建议，用于传目标 sysroot） |
| [`dfc1b168a8c4b376fa222b27b97c2c4ad4b786e1`](https://github.com/torvalds/linux/commit/dfc1b168a8c4b376fa222b27b97c2c4ad4b786e1)、[`936599ca514973d44a766b7376c6bbdc96b6a8cc`](https://github.com/torvalds/linux/commit/936599ca514973d44a766b7376c6bbdc96b6a8cc) | Clang 链接 userprogs 时使用正确 lld（建议参考） |

### 4.14 kbuild 适配点

1. 4.14 仍用 `hostprogs-y`，没有 `KBUILD_HOSTCFLAGS`；需新增并导出 `KBUILD_USERCFLAGS`/`KBUILD_USERLDFLAGS`，不改坏现有 `HOSTCFLAGS` 逻辑。
2. 5.10 `Makefile.userprogs` 依赖 `target-stem`，4.14 无此变量（只有 `basetarget`）；需补定义或改写。
3. `bpf_preload_umd-objs := iterators/iterators.o` 在 `O=` 构建下需创建 `$(obj)/iterators`；4.14 没有 5.10 的 targets 目录创建逻辑，需在 `Makefile.userprogs` 处理或回移。
4. `KBUILD_USERCFLAGS/LDFLAGS` 需从 `KBUILD_CFLAGS` 过滤 `-m32/-m64/--target=%`，否则 Clang 默认编成 x86_64。
5. 目标 userprog 链接需要 `-fuse-ld=lld`/`--ld-path=$(LD)`，不能依赖宿主 ld。
6. 4.14 的 `CC_CAN_LINK` 检测不含 `CLANG_FLAGS`/目标 sysroot，且没有 `CC_CAN_LINK_STATIC` 与 `scripts/Kconfig.include`；需要适配 Kconfig 或回到 Makefile guard。
7. 当前 `.kernel-stage3-build.sh` 命令行传入 `HOSTCFLAGS/HOSTLDFLAGS` 会覆盖 Makefile 内 `+=`；userprogs 应使用独立的目标 flags，不继承 x86 host sysroot。
8. 需要 `scripts/Makefile.clean` 清理 userprogs；`O=` 构建、`make clean` 与 target aarch64 检查均需验证。

## 3. BPF_PRELOAD / libbpf 条件

- 需完整可编译的 v5.10 `tools/lib/bpf` 与 `tools/include/uapi/linux` 相关头（当前分别只有 7/11 个文件，v5.10 约 33/37 个）；至少需 BPF_PROG_TYPE_TRACING、bpf_link__fd、BPF_LINK_CREATE、bpf_program__attach_iter 等相关提交（`12a8654b`、`13acb508`、`c016b68e`、`cc4f864b`、`c09add2f`、`cd31039a` 等）。建议整目录同步 v5.10，避免只补单个文件产生 section_defs 等不一致。
- `kernel/bpf/preload/Makefile` 需要让 libbpf 子构建收到目标 aarch64 `CC`/sysroot；当前只传 `O`/`OUTPUT` 不够。
- 目标 libelf/libz：musl sysroot 有 `libz.a`，但没有 libelf；需为 musl 准备 aarch64 `libelf.a`（必要时 libzstd）。`iterators.skel.h` 已提交，构建时不需要 bpftool。
- BPF_PRELOAD 运行时需 `CONFIG_DEBUG_INFO_BTF=y`、`tools/bpf/resolve_btfids` 与可用的 `/sys/kernel/btf/vmlinux`；否则 iter attach 会失败。
- 在 libbpf/libelf/userprogs 完成且 BTF 就绪前，不要启用 `CONFIG_BPF_PRELOAD`；建议先编译验证，再做运行时验证。

## 4. bpfilter 修复方向

- 按上游将 `net/bpfilter/Makefile` 改为 `userprogs := bpfilter_umh`，移除 `HOSTCC := $(CC)`，用 `userccflags`/`userldflags`；本环境（Android/musl）建议显式 `-static`，不依赖目标 rootfs 的动态链接器。
- 修 `main.c` include 路径；按需回移 `CC_CAN_LINK`/`CC_CAN_LINK_STATIC` 依赖；确认产物为 AArch64 静态 ELF，内嵌到 `bpfilter_umh_blob.o` 的是目标程序。
- `CONFIG_BPFILTER` 当前源码只是实验性框架（仅 cmd 0 健康检查），启用验收重点是目标静态 UMH 能构建、加载和健康检查，不等于替代 netfilter。

## 5. 实施顺序建议

1. 补齐 kbuild `userprogs` 并适配 4.14（独立提交）。
2. 将 bpfilter 切换到 userprogs（独立提交），在 `CONFIG_BPFILTER=y` 下先验证构建产物为 AArch64 静态 ELF。
3. 完整同步 v5.10 `tools/lib/bpf`/`tools/include` 相关头；准备 aarch64 musl libelf/libz；修 `include/linux/usermode_driver.h` 的 `exit_umh` guard、`iterators.c` 的 `<argp.h>`、preload Makefile 的 target flags。
4. BTF/`resolve_btfids` 就绪后启用 `CONFIG_BPF_PRELOAD`/`BPF_PRELOAD_UMD`，做模块/内建和目标产物检查，最后由用户验证 bpffs 迭代器文件生成。

## 6. 验收与风险

- 验收：userprogs 目标为 AArch64 ELF；bpfilter 产物为 AArch64 静态 ELF，无 INTERP/NEEDED；BPF_PRELOAD 的 `libbpf.a`/UMD 全部为 AArch64 静态；构建日志使用 userprogs；BPF_PRELOAD 运行时依赖 BTF 的逻辑在最终镜像验证。
- 风险：musl sysroot 布局与 Clang `--sysroot` 搜索路径需实测；缺少 aarch64 musl libelf；Clang 22 对 v5.10 libbpf 的 `-Werror` 可能新增编译失败；BPF_PRELOAD 与 bpfilter 均需目标静态链接；不要把多个独立变量混在同一次启动验证。
- 本地缺陷：`include/linux/usermode_driver.h` 的 `exit_umh` guard 需修正；`iterators.c` 未使用 `<argp.h>`；`net/bpfilter/main.c` 有路径依赖。
