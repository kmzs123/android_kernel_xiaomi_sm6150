# 暂缓事项

> **2026-12-27**：原阶段计划已终止；以下保留原阶段未完成/暂缓事项，供以后恢复工作时参考。当前状态见 [status.md](status.md)，详细历史见 [compile-closure-notes.md](archive/stage3-bpf/compile-closure-notes.md) 和 [archive/](archive/README.md)。

## vmlinux BTF 与 BPF_LSM

**状态**：原阶段 3 不启用。`phoenix_defconfig` 在提交 `652ea03821b5` 移除了 `CONFIG_DEBUG_INFO_BTF=y` 和 `CONFIG_BPF_LSM=y`，与主参考 crDroid `17.0`、`17.0-sweet2`、`16.0-phoenix` 的配置一致。`CONFIG_BPF_SYSCALL`、`CONFIG_BPF_JIT` 和 BPF 对象 BTF（`BPF_BTF_LOAD`）仍保留，Android 17 BPF 程序不需要 vmlinux BTF。

**原因**：

- 主参考分支都不启用 vmlinux BTF/BPF_LSM，因此不调用 pahole；社区没有该问题的内核级修复。
- crDroid 预编译的宿主 pahole v1.25 在本树 Clang/LTO 构建中生成错误 per-CPU BTF 变量：`.data..percpu` DATASEC 有 77 个重复/重叠条目（例如 `mde_ref_count` 两次落在 0x88，而 `kde_ref_count` 应在 0x8c），内核 `btf_datasec_check_meta()` 按 5.10 规则报 `BPF:Invalid offset`。
- 用 pahole v1.32（acmel/dwarves tag `v1.32`，libbpf 子模块 `dd92bef7`）生成的 BTF 正确：163375 个类型、233 个 `.data..percpu` 变量、无重复偏移；build38 已验证 rc=0、BTFIDS 成功。这是宿主工具版本问题，不是代码回移缺口。

**已保留的准备**：

- 原工具二进制随 2026-12-27 工作区清理移除；需要时从 acmel/dwarves tag `v1.32` 重新构建（当时记录的 SHA256：`8cb9a5f3d8997a190dcfea69837c42b671767c91ea10ff5d714f3628f805ff8e`）。
- BTF 运行时修复仍在树中：`90ceddcb`（`__start_BTF`/`__stop_BTF`）、`a0791f0`（`BTF_MAX_TYPE`/`BTF_MAX_NAME_OFFSET`）。
- 过程证据：原 `.stage3-bpf` 的 Markdown 已移入 [archive/stage3-bpf/](archive/stage3-bpf/README.md)（Round 30–33 见 `compile-closure-notes.md`、`bpf-backport-audit-20261225.md`）；原始日志已随工作区清理删除。

**以后重新启用的条件**：

1. 构建环境提供较新的 pahole（已验证 v1.32；不要用 v1.25）。crDroid 当前固定使用 `prebuilts/kernel-build-tools/linux-x86/bin/pahole`，需要更新宿主工具。
2. 在 `phoenix_defconfig` 恢复 `CONFIG_DEBUG_INFO_BTF=y` 和 `CONFIG_BPF_LSM=y`，保持 ftrace/arm64 BPF trampoline 等依赖配置。
3. 强制重新生成 vmlinux BTF（清理内核输出中的旧 `vmlinux`/`.btf.vmlinux.bin.o` 等），确认 BTF 类型、串表和 per-CPU 偏移校验通过，BTFIDS 成功。
4. 真机验证 `bpfloader`、BPF_LSM attach 和系统启动；原阶段 3 验收已随计划终止，不把这两项计入已完成验收。

## 其他后续

- 3 个 pre-W1 BPF 稳定修复未回移：LPM trie prefixlen 检查（`26459b2b58fa`）、hashtab 32 位溢出检查（`5b157b57a27d`）、stackmap 32 位溢出检查（`c7eb664d0ae8`）。它们不是启动阻塞，主参考 17.0/17.0-sweet2 均有；原阶段 3 收尾时未决定补入。后续如恢复 BTF/BPF 工作再评估（补入后需构建/刷入）。
- Android 17 兼容 syscall 的后续缺口：主参考 17.0 还包含 `clone3`（`929183edf055` 等）与 `epoll_pwait2`（`7f2cf27bd577`、`fbe7b1540e73` 等），本树尚未回移；当前未发现 Android 系统代码直接使用（主要经 bionic API 暴露），不阻塞热点 close_range 修复。另主参考的 `414a7215eb56`（`close_range()` descriptor table trimming 修复）依赖更晚的 fdtable refactor，本树暂未纳入；bionic 使用的 `CLOSE_RANGE_CLOEXEC` 路径不受影响。`b1c5d0c12244` 必须与 `d711d91fb460` 成对使用，本树已同时纳入（`1bd295534d22`）。
- Android 17 的 `BpfLoader-rs` 可选系统 BPF 程序：`/system/etc/bpf/kernelWakelockDuration.bpf` 需要较新的 BPF atomic 指令，本树与主参考 `17.0` 的旧 verifier 都会报 `BPF_STX uses reserved fields`；`dmabufIter.bpf` 需要 `/sys/kernel/btf/vmlinux`，当前 BTF 关闭时会跳过。它们被用户态按非关键项记录，不是本次 SError 的直接原因；若以后要求完整的系统 BPF 功能，需要再回移 BPF atomic 并重新评估 BTF/BPF_LSM。
- 5.15+ BPF 与后续 Android QPR 要求：等当前 5.10 目标稳定后再研究。
