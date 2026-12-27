# 技术背景与经验记录

> 本文是背景材料，不是需求清单。阶段规范以 [requirements.md](requirements.md) 为准；具体技术结论在动手前应以当前代码、日志和上游为准。

## 1. Android 17 与 BPF 目标

- Pzqqt 的起点是 Linux 4.14.336，停更于 2024 年初；crDroid 13 / Android 17 的系统组件会按某个 BPF 内核版本选择程序。
- 设备树当前设置 `ro.bpf.kver_override=5.10.239`（`android_device_xiaomi_sm6150-common/product.prop`）。该机制不是 AOSP 上游功能，而是 LineageOS/crDroid 社区补丁（Connectivity `ab21b78a18`、system/bpf `1787201e`）；sm6150-common 维护者在 2025–2026 年依次设为 5.4.186 → 5.4.299 → 5.10.239，提交说明分别对应 android12-5.4/android12-5.10，并以 `netd_integration_test` 测试。这个属性**不提供**内核能力，只影响用户态按哪个内核版本选择程序。
- 阶段 2 研究确认：Android 17 26Q2 的 `NetBpfLoad` 在 4.14 上会先在 5.4 硬门失败；5.10 在 25Q4 起是 warning，26Q4 起才会硬要求 5.15。但 26Q2 的 netd BPF 程序矩阵中只有 5.10/5.15/6.1/6.6/6.12/6.18，4.14 和 5.4 一列为空；平台 API 37 的编译期最低内核也按 5.10 处理。因此在本项目“只改内核/设备树、不改 Android 系统组件”的边界内，**完整 5.10 BPF/BTF 是当前正确目标**，删除或降低 override 到 4.14 不是可行修复；降为 5.4 不足以提供 26Q2 netd 功能。系统侧 BPF-less 路线需要修改 crDroid 多个系统组件，超出当前边界。
- 当前 4.14 内核已启用 BPF_SYSCALL、BPF_JIT、CGROUP_BPF、NET_CLS_BPF 等，但缺少完整 5.10 运行时：没有 `kernel/bpf/btf.c`/`BPF_BTF_LOAD`、ringbuf、sk_storage、local storage、trampoline、struct_ops、bpf_iter 等，也没有 `CONFIG_NET_ACT_BPF`（netd 的 schedact 程序需要）。只补 BTF 或单个 map/helper 会在下一个对象/程序继续失败；必须按完整 5.10 栈处理。
- 阶段 0 最终镜像日志（`logs/1df8da9-console-ramoops-0`）显示：override 使 `netbpfload` 以 `kver:50a00ef` 选择 5.10 程序，随后 `offload.o` 触发 BTF 上传，`libbpf: BTF loading error -22`、map 创建失败、`bpfloader` exit 38 后触发 `reboot_on_failure`。这是“用户态按 5.10 选择、内核没有 5.10/BTF 能力”的直接结果。
- 官方 crDroid `17.0` sm6150 内核（4.14.357）已经包含一套完整 5.10 BPF/BTF 源码回移（`kernel/bpf/btf.c`、ringbuf、local storage、trampoline、struct_ops、bpf_iter 等），可作为阶段 3 的上游参考；该 BPF 批次基线为 `4.14.356-openela-rc1`，规模约 777 个核心 BPF 提交/48 个相关文件（+30,571/-5,219 行）。该分支不能作为项目基线，只能提取上游/社区补丁并保留 Pzqqt 特性。
- **BTF 配置的边界：** Android 17 加载 BPF 对象的 `.BTF` 需要内核支持 `BPF_BTF_LOAD`（`kernel/bpf/btf.c` 由 `CONFIG_BPF_SYSCALL` 构建），**不要求启用 `CONFIG_DEBUG_INFO_BTF`**；当前启动路径未发现实际 CO-RE 读取需求。若未来启用 vmlinux BTF，还需补齐 `resolve_btfids` 工具链。`CONFIG_BPF_LSM` 当前也不是启动必需。
- Android 17 后续 QPR 可能提高 BPF 要求（26Q4 起硬要求 5.15）；当前阶段不把 5.15 当作交付目标，等 5.10 稳定后再按当时 Android 版本和可用 4.14 回移评估。阶段 2 的详细证据、选项和 OpenELA 权衡见 [stage2-research.md](stage2-research.md)。

## 2. Clang/LLVM 与旧工具链

- crDroid 13 / Android 17 的构建环境已经转向 Clang/LLVM，不再依赖外部 GNU 工具链。Pzqqt 留下的 `build.sh` 带旧 GCC/Clang 18 假设和固定路径，只有历史参考价值，不能作为构建入口。
- Agent 可以在 DSH 或临时目录参考 crDroid 当前的 Clang/LLVM 与 kbuild 方式做内核验证编译；最终供刷机的 `boot.img`、`dtbo.img`、`recovery.img` 仍由用户在 crDroid 源码中构建。
- 构建问题要优先回移上游针对 Clang、LLVM、vDSO、主机工具和 BoringSSL 的修复，而不是关闭内核功能。
- 之前曾尝试关闭 `CONFIG_COMPAT_VDSO` 来绕过 `CROSS_COMPILE_ARM32`（现 `CROSS_COMPILE_COMPAT`）检查。这个方向被用户否定：正确做法是让 vDSO32 走 Clang 集成汇编和 `ld.lld` 的路径，或者补齐真实可用的 32 位工具链；不是删功能。
- 不能修改 ccache 配置。此前把编译失败归因于 ccache 临时目录的判断已经被推翻；先看真实编译命令和日志，不要用改全局环境的方式掩盖问题。
- 设备树的配置入口和内核的编译修复是不同问题；不要在配置入口上反复改变 base，以免引入新的变量。

## 2.1 阶段 0 验证结论

- crDroid 13 的内核构建入口是 `vendor/lineage/build/tasks/kernel.mk` 和 `BoardConfigKernel.mk`；当前实际使用 Clang `r596125`（22.0.2）、`CC=clang`、`LD=ld.lld`、`LLVM=1`、`LLVM_IAS=1`，并传入预编译的 host sysroot、`HOSTCFLAGS`、`HOSTLDFLAGS` 及 LLVM host tools。
- Pzqqt 4.14.336 原树在 Clang 22 下需要的最小构建兼容修复包括：kbuild 的 `LLVM=1` 与 `LLVM_IAS=1` 支持、单文件 host 程序的 `HOSTLDFLAGS`、vDSO32 使用 Clang 集成汇编和 `ld.lld`、BoringSSL 兼容的 `extract-cert`、arm64 `mem*.S` 弱符号写法、qcacld 枚举隐式转换告警、`-Wdefault-const-init-unsafe` 告警，以及关闭 `LLVM_POLLY` 避开 Polly/ISL 断言崩溃。
- sm6150 4.14 原 Makefile 只在 `CROSS_COMPILE` 非空时为 Clang 增加 `--target`；如果只传 `CLANG_TRIPLE`，会按主机 x86-64 目标编译并在 `asm-offsets` 等早期阶段失败。阶段 0 已改用 crdroidandroid `17.0` 的社区提交系列（Clang target 处理清理 + `Makefile: infer --target from ARCH for CC=clang`，对应 `dcf8a6327621`），由内核根据 `SRCARCH` 推断目标三元组；phoenix 设备树不再附加 `CROSS_COMPILE`，并已验证不传 `CROSS_COMPILE` 的干净构建通过。
- vDSO32 采用 crdroidandroid `15.0-mojito` 的社区 backport 系列（`1bf0016`、`db8387f`、`4ad40b1`、`f9e9f26`，作者均非 `kmzs123`）。阶段 0 验证时 `CROSS_COMPILE_COMPAT` 为空，vDSO32 用 `clang --target=arm-linux-gnueabi` 编译并由 `ld.lld` 链接。
- LLVM_POLLY 的崩溃根因在 LLVM/Polly：上游 LLVM PR #166551 修复了 ISL 错误处理，但 crDroid 当前 Clang `r596125` 尚未包含。没有在 crdroidandroid 的 17.0 / 15.0-mojito 分支或本地仓库引用中找到对应的内核社区修复，因此保留自写的关闭配置并引用该 LLVM PR。
- `hardware/qcom-caf/common` 现在定义了 `qti_kernel_headers`。Pzqqt 树原本把同名模块放在内核的 `Android.bp`；这会让 Soong 报 `module "qti_kernel_headers" already defined`。crdroidandroid 17.0 内核分支的对应文件名是 `Androidbp`（原始重命名提交 `962e4231253b`），因此恢复该布局，避免内核侧旧模块被 Soong 解析。
- 阶段 0 已能从头构建 `Image`、`Image.gz`、DTB/DTBO、模块，并完成 `modules_install` 和 `headers_install`；这不代表 Android 17 可启动，最终 `boot`/`dtbo`/`recovery` 镜像仍由用户在 crDroid 中构建并刷入验证。
- 阶段 0.5 清理旧 KernelSU 后已再次从头构建通过，配置中不再有 `CONFIG_KSU`，旧 `drivers/staging/kernelsu` 目录不再参与构建。

## 2.2 阶段 3 BTF 与 crDroid 构建注意事项

- `CONFIG_DEBUG_INFO_BTF=y` 会让 prepare 构建 host `tools/bpf/resolve_btfids`。Linux 4.14 的旧 `tools/build/Makefile` 默认 `HOSTLD ?= ld`，在 crDroid/siso 这种 PATH 未提供系统 `ld` 的环境下会报 `/bin/sh: 1: ld: not found`。已回移上游 `c8a950d0d3b9`（`tools: Factor HOSTCC, HOSTLD, HOSTAR definitions`，本地 `8fbb1faba235`），使 `LLVM=1` 时 `tools/scripts/Makefile.include` 定义 `HOSTLD=ld.lld`、`HOSTCC=clang`、`HOSTAR=llvm-ar`。
- 运行时 `btf_parse_vmlinux()` 必须通过链接脚本符号 `__start_BTF`/`__stop_BTF` 读取 vmlinux 的 `.BTF`。本树此前已采用新的 `scripts/link-vmlinux.sh` 和 `sysfs_btf.c`，但 `kernel/bpf/btf.c` 仍引用旧 `objcopy -I binary` 的 `_binary__btf_vmlinux_bin_start/end`；在 lld/新链接流程下这两个符号是 `UND WEAK`，导致 `btf->data_size=0`，首次使用 vmlinux BTF 时内核报 `BPF:hdr_len not found`。该缺陷在用户刷入 `5baeee706146` 后触发，使 `bpfloader` 退出并进入 recovery；已回移上游 `90ceddcb495008ac8ba7a3dce297841efcd7d584`（本地 `cbc6de30ff2a`）。为避免漏检，后续每次构建完成后检查 vmlinux 符号表：不应再有未解析的 `_binary__btf_vmlinux_bin_*`，且 `__start_BTF`/`__stop_BTF` 必须已定义。
- vmlinux BTF 的规模和串表偏移会超过旧 UAPI 上限：当前 BTF 有 161378 个类型、串表约 3.8MB。`include/uapi/linux/btf.h` 的 `BTF_MAX_TYPE`/`BTF_MAX_NAME_OFFSET` 必须采用上游 `a0791f0df7d212c245761538b17a9ea93607b667`（`bpf: fix BTF limits`）修改后的 `0x000fffff`/`0x00ffffff`；旧值 `0xffff` 会在 `btf_parse_str_sec()` 触发 `BPF:Invalid string section`，即使 `__start_BTF`/`__stop_BTF` 已修复也会使 bpfloader 失败。已回移该提交（本地 `dadc662de462`）；后续每次构建应检查这两个上限、BTF 类型数及串表长度，不能只检查符号和 kind。
- 2026-12-26 补充：crDroid 预编译的 host pahole v1.25 在 LTO 下会把 per-CPU BTF 变量编码错。当前 pahole 产物 `.data..percpu` DATASEC 有 77 个重复/重叠项，例如 `mde_ref_count` 两次落在 0x88，而实际 `kde_ref_count` 应在 0x8c；内核 5.10 的 `btf_datasec_check_meta()` 因此报 `BPF:Invalid offset`。这不是内核回移缺口，而是 host 工具版本问题。用 pahole v1.32（acmel/dwarves tag v1.32，libbpf 子模块 dd92bef7）重新生成后得到 163375 个类型、233 个 per-CPU 变量、无重复偏移（mde 0x88/kde 0x8c），build38 rc=0 且 BTFIDS 成功。pahole v1.32 已放在 `.stage3-bpf/tools/pahole-v1.32`；crDroid 的 `BoardConfigKernel.mk` 固定使用 `prebuilts/kernel-build-tools/linux-x86/bin/pahole`（当前 v1.25），需要用户替换该 host tool 并强制重新生成 BTF。Agent 不修改 crDroid。`--skip_encoding_btf_vars` 会删掉 vmlinux BTF 的 VAR/DATASEC（类型/函数和 BPF_LSM 仍保留），只能作为经用户同意的临时验证手段。参考优先级（用户 2026-12-26 明确）：基线是 Pzqqt；主要参考是 crdroidandroid/android_kernel_xiaomi_sm6150 的 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考是社区（全网）其他仓库（包括 W1/W2 补丁来源 LineageOS `qcom-sm8150-20`）。复核主参考：`17.0-sweet2` 的 `sweet_defconfig` 明确关闭 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`；`17.0` 和 `16.0-phoenix` 的 ARM64 配置（`vendor/sdmsteppe-perf_defconfig` + `vendor/phoenix.config`）也未启用这两项，且 `DEBUG_INFO_BTF` 的 Kconfig 默认 n；三者均启用 `CONFIG_BPF_SYSCALL`/`CONFIG_BPF_JIT`。Pzqqt 基线同样未启用这两项；本树是 stage 3 提交 `661c7ce6a3d1` 才加入的。因此社区主参考 4.14 内核不经过 vmlinux BTF/pahole 路径；真正启用 BTF 的构建应使用较新的 pahole（已知 per-CPU 重复问题在 pahole 1.28 系列修复过，本项目实测 v1.32 正常）。
- 2026-12-25 Round 29 按 GKI 5.10 收窄阶段 3 配置：`CONFIG_BPF_PRELOAD`/`CONFIG_BPF_PRELOAD_UMD` 与 `CONFIG_BPFILTER`/`CONFIG_BPFILTER_UMH` 不启用（提交 `5baeee706146`）。它们是目标 userprogs：`bpf_preload_umd` 需要 target libc 和 libelf，`bpfilter_umh` 需要 target libc；crDroid `kernel.mk` 不传 `USERCFLAGS`/`USERLDFLAGS`，这些 helper 与 Android 17 BPF 目标无关，GKI 5.10/ACK 也不启用。不要通过设备 BoardConfig 传入本机私有 libelf/sysroot 参数。若未来确需重新启用，应先为内核构建提供正式的目标用户态工具链；上游 5.18 light-skeleton UMD 仍需 target libc 且依赖本树缺失的 5.15 `BPF_PROG_TYPE_SYSCALL` 等 BPF 核心，更晚的 `cb80ddc` 才把 skeleton 搬进内核模块并移除 UMD。
- `net/Makefile` 在缺少目标链接能力时仍会打印 `CC cannot link executables. Skipping bpfilter.`；即使 `CONFIG_BPFILTER` 已关闭也会出现，是非致命提示，不表示构建了 bpfilter。
- `dtbo.img` 的生成已改用 Python 3（回移 crdroidandroid `235071fe99b3`，本地 `0afd230de2ef`），crDroid 构建不再需要系统 `python2`。

## 3. OpenELA

- Linux 4.14 已经 EOL；OpenELA 把 4.19.y 的稳定补丁回移到 4.14，`v4.14.357-openela` 是当前待评估的候选。
- `v4.14.357-openela`（tag `v4.14.357-openela`，commit `1e6347375d08`，tagger 日期 2026-03-13）建立在 Linux 4.14.336 之上。tag 内的 `.elts/config.yaml` 写明 `base: 4.14.336`、`upstream_base: 4.19.304`、`upstream_version: 4.19.323`；4.14.337–4.14.357 共 2020 个线性提交，主体是把 `4.19.304..4.19.323` 回移到 4.14，4.14.357 另手选了 5 个修复。因此其稳定内容实际截止到 4.19.323（2024-11-08），**不含 4.19.324/4.19.325**，不应把它当作 2025/2026 年的完整 CVE 修复；2026-03 只是发布/应用日期。
- OpenELA 的 4.14.356 曾在 2025 年出现过两个 hash 不同但版本映射相同的提交，说明历史被重切过。以后如需合入应固定到具体 tag/commit（如 `v4.14.357-openela`），不要追随 `linux-4.14.y` 分支头。
- OpenELA 本身不含 BTF/5.10 BPF 回移（没有 `kernel/bpf/btf.c`），不能解决 Android 17 的 BPF/BTF 缺口，也不能替代阶段 3；官方 crDroid 17.0 内核是在 OpenELA 4.14.357 之上另外合入 BPF/BTF 回移的。
- 对当前 Pzqqt HEAD 做只读 `git merge-tree` 试合并时，OpenELA 带来 2020 个提交、约 1597 个文件变更，并产生 26 个冲突文件/44 个冲突块。主要冲突在 binder、f2fs、TCP sysctl/netns、SELinux、qrtr、`mm/page_alloc.c`（QCOM LMK）、`net/core/filter.c`（BPF）以及其他少量 driver/fs 文件；`mm/vmscan.c` 虽无文本冲突，但与 Pzqqt 的 MGLRU 属于高风险语义重叠。解决冲突时必须保留 Pzqqt 的 f2fs 6.x/MGLRU/LMK 等本地特性，不能按 theirs 整文件覆盖。
- 是否合入 OpenELA、以及它与 BPF/BTF 的先后顺序由用户在阶段 2 决定；当前这只通过 merge-tree 测过冲突，未合入、未编译、未启动验证。

## 4. LA.UM.9.1.r1

- Pzqqt 曾跟进 LA.UM.9.1.r1 的 base、WLAN 驱动和音频驱动更新；其最终基线为 base/fw-api `15500`、audio `14900`、qcacld `13500`、host-cmn `13900`。CodeLinaro 还能取得这些组件最新的 `LA.UM.9.1.r1-16400-SMxxx0.QSSI14.0` tag，阶段 1 已完成跟进。
- 阶段 1 的目标：base、audio、fw-api、qcacld 合并到 `LA.UM.9.1.r1-16400-SMxxx0.QSSI14.0`；`qca-wifi-host-cmn` 使用同线分支 `wlan-cmn.driver.lnx.2.0.r31-rel` 的头提交 `5aaf9088`（2024-06-18）。2026-12-25 复核发现，参考分支 `qcom-sm8150-20` 的 `aa2b5922ac5e`（host-cmn 的 `LA.UM.9.1.r1-16400` merge）第二 parent 正是 `5aaf9088`，因此该 commit 实际就是参考树采用的 16400 host-cmn 内容；当前 CodeLinaro 的 host-cmn tag 对象仍异常地指向 qcacld tag commit。
- `qca-wifi-host-cmn` 的 tag 异常需要记住：当前 CodeLinaro 上该仓库从 `13500` 起的 LA.UM.9.1.r1 tag 实际指向 qcacld 提交，不含 `umac`、`hif`、`qdf` 等 host-cmn 路径，不能直接用于 `drivers/staging/qca-wifi-host-cmn`。旧 13900 提交 `16a4f3cd` 只在该分支历史中；阶段 1 经用户确认改用该分支头。以后继续跟进该组件时要重新检查 tag 指向。
- 合入方式与 Pzqqt 历史保持一致：base 在根目录做普通 merge；audio (`techpack/audio`)、fw-api (`drivers/staging/fw-api`)、qcacld (`drivers/staging/qcacld-3.0`)、host-cmn (`drivers/staging/qca-wifi-host-cmn`) 使用 `-Xsubtree=<path>`。阶段 1 的合并提交为 `f139c7f5d3d1`、`daaf1434cbc4`、`64edf82a6db5`、`79704c13e657`、`f90ec5738ea6`，均无冲突。
- 阶段 1 已排在 BPF/BTF 之前完成。合并后在 crDroid Clang/LLVM 环境干净重建通过（`Image`、`Image.gz`、DTB/DTBO、3 个模块、`modules_install`、`headers_install`）；阶段 0/0.5 的编译修复、旧 KernelSU 清理和 `Androidbp` 状态保留。
- 本次范围按用户确认包含 base、audio、fw-api、qcacld、qca-wifi-host-cmn 五个组件；没有重新合并 `data-kernel`（复核无源码缺口，见下条）。阶段 1 后仍只有 BPF/BTF 缺口，未合入 OpenELA、BakaSU/NoMount。
- 2026-12-25 复核 `data-kernel`：当前树 `techpack/data` 的 11700 合并（`f66af07c8c48`）第二 parent 是 `1869a32`（2021-08-23）；CodeLinaro data-kernel 的 12700–16400 tags 全部指向同一个 `1869a32`，参考分支从 12900 合入的 `6300d5da5169` 第二 parent 也是 `1869a32`。因此没有漏掉 16400 的 data-kernel 源码，当前与参考树的差异是各自后加的本地 CFI/编译补丁；`CONFIG_RMNET_PERF=m`、`CONFIG_RMNET_SHS=m`，`CONFIG_EMAC_DWC_EQOS` 未启用。IPA/rmnet_data 属于 base 内核仓库，不是 data-kernel。
- `qca-wifi-host-cmn` 是 WLAN 主机驱动的公共组件（WMI/HIF/HTC/QDF/UMAC 等），与 `qcacld-3.0` 一起编译进 `CONFIG_QCA_CLD_WLAN=y` 的同一个驱动，不是独立模块也不是 firmware。`qcacld-3.0` 的 16400 tag 顶层为 `Release 5.2.022.12B`（2024-01-18）；源码级配对已由参考分支的 16400 host-cmn merge 与两者 tag 确认，本树构建通过。Wi-Fi 运行时仍需真机验证；vendor firmware blobs 未随本次 source 更新，是另一个需要真机确认的变量。
- 后续合入类似更新时仍要先核对每个仓库的 tag 指向、基线和本地特性，不能只凭版本名盲目覆盖文件。

## 5. 设备树、DTB 与 DTBO

- 当前设备树使用 Pzqqt 的 `phoenix_defconfig`，这是 Pzqqt 的 Phoenix 配置入口；不要改用 crDroid 的 `vendor/sdmsteppe-perf_defconfig` 作为 base。
- Pzqqt 和 crDroid 的 DTB 基础命名/设备树结构可能不同。刷机时 `boot` 与 `dtbo` 必须来自同一套内核源码构建结果，不能混用旧 crDroid 的 `dtbo.img`。
- AOSP 构建会自动生成并签名 DTB/DTBO；最终镜像由用户的 crDroid 构建生成，不要把 Pzqqt `build.sh` 产出的已签名镜像或路径作为构建输入。
- 配置项只是用来表达功能开关；如果某个配置导致编译失败，先判断是工具链兼容问题、配置依赖问题还是代码问题，再决定是否改配置。

## 6. VINTF 内核检查

- 设备树当前通过 `PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false`（`android_device_xiaomi_sm6150-common/sm6150.mk`）关闭了 VINTF 内核检查。用户预期最终移除这个覆盖，恢复默认开启。
- 默认开启后可能要求满足特定的内核版本/接口要求；4.14 内核能否通过需要实际构建和启动验证，不能仅凭它可以编译就下结论。
- 该恢复放在阶段 6；如果启用后失败，记录具体检查项并研究解决，不能把 `false` 当作永久方案。

## 7. KernelSU / BakaSU / NoMount

- Pzqqt 树里带有较旧的 `drivers/staging/kernelsu`（历史调研为 v0.7.5 系列）和旧 hook；这些通用路径 hooks 和 staging Kconfig/Makefile 接入已在阶段 0.5 清理（`286d778`），旧目录保留但不再编译或运行。
- 阶段 4 接入 BakaSU / NoMount 时不要重新启用旧 KernelSU hooks；它的用户态协议与现在的 KernelSU 管理端不匹配。
- BakaSU / NoMount 放在阶段 4，root 不是启动 Android 17 的必要条件；不要为了 root 提前引入与 BPF/编译无关的改动。
- 用户已有 BakaSU 与 NoMount 的注入脚本；Agent 的职责是让内核侧能承接这些 hook，避免它们与旧 KernelSU 冲突。不要绕过用户的脚本直接改 crDroid。
- 旧 KernelSU 目录现在只作历史参考，已不参与构建；历史清理方式不作为参考，后续处理仍应优先查上游/社区有没有适配当前基线的现成实现。

## 8. 已踩过或必须避免的坑

- **不要把 crDroid 内核当基线**：以 crDroid 的 17.0 / 17.0-phoenix 为底再反向加 Pzqqt 特性，等于把项目目标换成另一个内核；过去的实验因此需要整体废弃。
- **不要把 BPF override 当成需求本身**：`ro.bpf.kver_override=5.10.239` 是当前设备树设置，不是已经确认的必要条件；先研究移除、修改和保留的后果，再由用户决定。
- **忽略 `kmzs123` 编写的外部提交**：查询上游/社区修复时，作者为 `kmzs123` 的提交一律排除，不作为参考或 cherry-pick 来源。
- **不要只在本地 `git` 里找**：本地分支和 remote 可能不是最新；联网搜索和网页获取能发现 GitHub PR/issue、其他上游项目、邮件列表和社区讨论中的线索，再回到具体 commit 核实。
- **不要混淆工作区和构建区**：`/home/kmzs/crDroid` 是用户的构建区；判断分支和提交必须查 DSH 仓库。Agent 曾因把 crDroid 的状态当成自己的工作分支而产生错误结论。
- **不要一次改多个变量**：原版编译、旧 KernelSU 清理、LA.UM、BPF/OpenELA 研究、BPF 实现、root、整包构建、VINTF 恢复要分阶段验证；否则无法判断失败来自哪里。
- **不要用“修正上一提交”代替撤销**：撤销要 revert 或改写历史。
- **遇到问题优先查社区并 cherry-pick 上游/社区已有提交，确实没有再自己写**：先查 `crdroidandroid` 的 17.0 / 17.0-sweet2 / 17.0-phoenix 和相关上游；如果有对应提交，用 cherry-pick 或 rebase 替换。
- **不要把“能编译”当成“能启动”**：阶段 0 只验证原版构建；未达到阶段 2 确认的 BPF 目标时启动失败是可能结果。必须在每个阶段看对应验收标准。
- **不要在长会话中依赖上下文记忆**：状态写进 `docs/status.md`，规则写进 `docs/`；每次开始先读状态，完成工作后更新。

## 9. 后续可评估事项

- 5.15+ BPF：当前不是交付目标；只有当前 BPF 目标稳定、Android 版本实际需要、且有可信的 4.14 回移基础时才评估。
- 当前主线是：原版编译 → 旧 KernelSU hooks 清理 → LA.UM.9.1.r1 → BPF 目标与 OpenELA 研究决策 → BPF/BTF 实现 → BakaSU / NoMount → 完整 crDroid → VINTF 内核检查恢复。OpenELA 是否合入、排在 BPF 之前还是之后，仍由用户决定。
