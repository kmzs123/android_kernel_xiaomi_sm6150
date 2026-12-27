# arm64 BPF trampoline / ftrace-direct 调研摘要（2026-12-25）

来源：只读调研 subagent `arm64-trampoline-a`。仓库 `/home/kmzs/DSH/android_kernel_xiaomi_sm6150`，分支 `stage3-bpf`。分析起点 HEAD `1ed96a193a99`；期间推进到 `62f539faa4d0` 的提交只涉及 tracing/media/kallsyms/poll 编译适配，未触及 arm64/ftrace/trampoline 关键文件。调研未修改文件、未运行编译、未改 `/home/kmzs/crDroid`。

## 1. 关键结论

- 本地全部 refs 中**没有** arm64 BPF trampoline、arm64 ftrace direct call、arm64 `bpf_arch_text_poke()` 或 `arch_prepare_bpf_trampoline()` 的任何实现；过滤 `kmzs123` 前后一致。只有通用 trampoline/ftrace-direct 提交。
- 当前树是“**5.10 风格通用层 + 4.14 arm64 底座**”：通用 BPF trampoline 仍用旧 half-page image、legacy `register_ftrace_direct()`；arm64 还是旧 `bl _mcount` ftrace，没有 `DYNAMIC_FTRACE_WITH_REGS`/`ftrace_regs_caller`。
- BPF_LSM 在 arm64 上至少需要：**BTF/vmlinux BTF + arm64 BPF trampoline + arm64 ftrace direct call**。只补 `bpf_arch_text_poke()` 不够：上游 arm64 实现只 patch BPF 程序文本，内核函数入口由 ftrace 管理。
- 必须借助间接跳转/长跳：`BPF_JIT_REGION` 与内核 text 相距 ≥128MB，超过 `BL ±128MB`；纯 `text_poke` 直跳 trampoline 不可行，需要 `ftrace_caller` 或 literal 长跳。
- **选定路线：OpenEuler OLK-5.10 的 5.10 兼容回移**（legacy direct API + `pt_regs->orig_x0` + `-fpatchable-function-entry=7,5` literal 长跳）。mainline 6.4 的 CALL_OPS 路线需要回移 ftrace_regs/WITH_ARGS/CALL_OPS/direct API 重构，成本远高于本任务需要。路线来自社区 5.10 回移（OLK PR [#6065](https://gitee.com/openeuler/kernel/pulls/6065)，合并提交 `f13ace22`；邮件讨论 [link](https://mailweb.openeuler.org/hyperkitty/list/kernel@openeuler.org/thread/ZL3RNMG75JWA6B4J4O7KT4KQNXCTT75U/)），该配置组合已验证可同时启用 `BPF_LSM`/`DEBUG_INFO_BTF`/`FUNCTION_TRACER`/`DYNAMIC_FTRACE_WITH_REGS`/`DYNAMIC_FTRACE_WITH_DIRECT_CALLS`。

## 2. 版本事实

- 5.10/5.12/5.14 上游均没有 arm64 BPF trampoline 和 arm64 ftrace direct call；arm64 BPF trampoline 在 v6.0，arm64 ftrace direct call 在 v6.4。Android 5.10 分支同样没有。
- arm64 BPF trampoline 主线提交：`b2ad54e1533e`（`bpf, arm64: Implement bpf_arch_text_poke() for arm64`，只 patch BPF 文本）与 `efc9909fdce0`（`bpf, arm64: Add bpf trampoline for arm64`）；两者依赖 6.x 通用 `bpf_tramp_image`/run_ctx 等新接口，直接套到本树需大改。
- 5.10 的 arm64 ftrace-with-regs 基础位于 v5.2–v5.10：`3b23e4991fb6` 及后续修正（`5a3ae7b314a2`、`4e69ecf4da1e`、`b6143d10d23e`、`dd8a1f134884`、`f1a54ae9af0d`、`7f08ae53a7e3`、`70927d02d409`、`91970bef48d6`、`69d113b5c402`）；通用前置包括 `fbf6c73c5b26`、`a1326b17ac03`、`2809b392a62a`、`a0572f687fb3`、`e4c07bf9867a`、`49a962c075df`、`aebfd12521d9` 等。
- OLK-5.10 系列的关键本地哈希（需在导入时用对应源码/上游哈希复核）：`d70b0d37`（=`aebfd12521d9`）、`9f9e9bb2`（`30c90f6757a7`）、`62b93c29`（`7db6c0f1d8ee`）、`4112a12e`（`5b3d19b9bd40`）、`2e8db84f`（`f1e8a24ed2ca`）、`28e046ad`（bpf_arch_text_poke）、`2a5ab77a`（Add bpf trampoline）、`c22822ca`、`5f63a133`（long jump）、`d7a6aa35`（ftrace direct call）、`a5cd1177`、`2840dcf3` 等。

## 3. 依赖栈与实施顺序

1. **BTF 闭环（独立前置）**：缺 `CONFIG_DEBUG_INFO_BTF` Kconfig 与 `tools/bpf/resolve_btfids`；已有 `kernel/bpf/sysfs_btf.c`/`btf.c` 与 `link-vmlinux.sh` 引用。详见 `btf-toolchain-research.md`。
2. **通用 ftrace/构建前置**：
   - `ftrace_init_nop`、`FTRACE_MAY_SLEEP`、`FTRACE_CALLSITE_SECTION`/`__patchable_function_entries`；
   - `MCOUNT_REC()` 增加 `__patchable_function_entries`，module linker/mcount 处理（`a1326b17ac03`）；
   - `ftrace_location()` sym+0、`ftrace_match_addr` 规范化、移除 `is_ftrace_location()` 等值限制；
   - `DYNAMIC_FTRACE_WITH_DIRECT_CALLS` 依赖 `DYNAMIC_FTRACE_WITH_REGS`；
   - function_graph 对 direct-call 站点的保护（`fgraph.c`/`function_graph_enter`）。
3. **arm64 ftrace-with-regs**：
   - `arch/arm64/Kconfig` select `HAVE_DYNAMIC_FTRACE_WITH_REGS`（及之后的 direct calls 条件）；
   - `arch/arm64/Makefile` 的 `CC_FLAGS_FTRACE`（`-fpatchable-function-entry=2`，direct 时为 7,5）；
   - `entry-ftrace.S` 的 `ftrace_regs_caller`/`ftrace_caller`/`ftrace_common`，`ftrace.c` 的 `ftrace_init_nop`/`ftrace_modify_call`/`ftrace_call_adjust`/literal 长跳；
   - 双 ftrace PLT 及模块加载初始化；`arch_ftrace_set_direct_caller`；`asm-offsets.c` 的 `S_ORIG_X0`（本树已有）。
4. **arm64 BPF JIT / trampoline**：
   - `bpf_jit.h` 补 LDR/STR immediate/LDR literal 等编码宏（本树无 BTI，需条件化）；
   - `bpf_jit_comp.c` 的 `bpf_arch_text_poke`（只 patch BPF 文本）、`arch_prepare_bpf_trampoline`、PLT/dummy trampoline/long jump；
   - 通用 trampoline 的 `register_fentry` 改用 `ftrace_location`（移除旧 `is_ftrace_location` 等值 WARN）；
   - 注意本地 `33320669a0cd` 以 KABI 为由 revert 了 `e21aa341785c`（`bpf: Fix fexit trampoline`）；若复用 OLK 的 `bpf_tramp_image` arm64 代码，需要恢复或适配到旧 half-page 2KB API；确认 `BPF_MAX_TRAMP_PROGS=40` 与 PAGE_SIZE/2 大小；
   - 通用层需与 `bpf_lsm.c`、`security/bpf/hooks.c`、`verifier.c` 的 attach 路径配合。
5. **arm64 ftrace direct call**：
   - `ftrace_direct_func_count`/`ftrace_find_rec_direct`、`ftrace_directable`/`ftrace_rec_arch_init`、`ftrace_dummy_tramp`；
   - `pt_regs->orig_x0` 保存 trampoline 地址；`entry-ftrace.S` 退出路径；literal/PLT 长跳；模块无 literal 兼容；
   - 与普通 ftrace/function_graph、kprobes/livepatch、模块 PLT 共存测试。
6. **启用/验证 BPF_LSM**：`BPF_LSM=y`、`DEBUG_INFO_BTF=y`、`FUNCTION_TRACER=y`、arm64 ftrace-with-regs/direct-call selects、`BPF_JIT_ALWAYS_ON=y`、`CONFIG_LSM` 含 `selinux,bpf`。最终镜像验证 attach 与实际 hook 生效。

## 4. 风险

- BTF 工具链/Kconfig 仍需实施；Clang 22 + LTO/thin LTO 与 `-fpatchable-function-entry` 的兼容需实测。
- 7,5 布局使每个函数增加 5 个 NOP（20B）+ literal/PLT，影响 Image 体积/内存；需确认 boot 分区余量。
- 本地 `e21aa341785c` 被 KABI revert；arm64 trampoline 若用 `bpf_tramp_image` 需处理兼容；否则需适配 half-page API。
- arm64 trampoline 大小可能超过 2KB half-page；BPF_MAX_TRAMP_PROGS 需要验证/调整。
- direct call 与 function_graph/kprobes/livepatch/模块 PLT 共存需回归；`CONFIG_CFI_CLANG` 未启用可避开 CALL_OPS 与 CFI 的冲突，但要删除 OLK 代码中的 BTI 分支。
- 方案来自 OLK-5.10（非 mainline），需在提交信息和文档注明来源；作者不是 kmzs123。
- 该路线工作量远大于普通 cherry-pick（约 10 个 ftrace 基础 + 17 个 OLK-5.10 补丁，其中 arm64 JIT/trampoline 约 875 行），必须分步提交/验证；缺 direct call 或 BTF 时不能声称 BPF_LSM 已受支持。

## 5. 验收门槛（摘要）

- BTF：vmlinux 含 `.BTF`，`/sys/kernel/btf/vmlinux` 可读，`bpftool btf dump file vmlinux` 正常，BTF FUNC 含 `bpf_lsm_*`。
- ftrace-with-regs：function tracer/function_graph 自测、`available_filter_functions` 含 `bpf_lsm_file_open`，模块加载/卸载和 KASLR 正常。
- trampoline：BPF-to-BPF fentry/fexit/struct_ops 测试通过，XDP/dispatcher attach 无 `ENOTSUPP`。
- direct call：普通内核函数（如 `vfs_open`）fentry/fexit attach 成功，attach/detach 压测，与普通 ftrace 共存，无 WARN/panic。
- BPF_LSM：`/sys/kernel/security/lsm` 含 `bpf` 且保留 `selinux`；最小 GPL `BPF_PROG_TYPE_LSM` 程序 load+attach 成功且 hook 生效；SELinux enforcing、启动、网络/存储回归正常。
- 最后使用 crDroid Clang/LLVM 做干净构建（Image/Image.gz/DTB/DTBO/modules/modules_install/headers_install）；最终镜像由用户构建/刷入验证。
