# 阶段 3 实施计划：5.10 BPF 核心与已选特性

> **已归档（2026-12-27）**：原阶段计划已终止；本文保留为阶段 3 范围与验收记录。当前状态见 [../status.md](../status.md)。

> 当前状态见 [status.md](../status.md)；详细导入和构建历史见 [compile-closure-notes.md](stage3-bpf/compile-closure-notes.md) 和 `stage3-bpf/archive/`。本文件是当前生效的范围与计划，不是日志。
> 更新：2026-12-27。

## 1. 目标和范围

- 基线保持 Pzqqt，保留 `ro.bpf.kver_override=5.10.239`；实现 5.10 BPF 核心运行时及 Android 17 所需特性。
- 当前纳入：BPF syscall/verifier/JIT/maps/helpers、ringbuf、sk_storage/local storage、trampoline、struct_ops、bpf_iter、cgroup BPF、kTLS/TLS + `BPF_STREAM_PARSER`、`XDP_SOCKETS`、`BPF_LIRC_MODE2`、BPF cgroup sysctl、arm64 ftrace/direct-call 与 BPF trampoline，以及必要的前置依赖。
- 已关闭/暂缓：
  - `BPF_PRELOAD`/`BPFILTER` 按 GKI 5.10 关闭（需要目标 userprogs 的 libc/libelf）。
  - vmlinux BTF/`BPF_LSM` 当前关闭，按主参考暂缓，以后重新启用的条件和已准备工具见 [deferred.md](../deferred.md)。
- 不导入：OpenELA 4.14.357（排在阶段 3 之后）、非 BPF 的 timespec64/userfaultfd/文件系统/techpack/display 等回移、纯 treewide/SPDX 自动转换、CFI 更新。
- 参考优先级（用户 2026-12-26 明确）：基线 Pzqqt；主要参考 `crdroidandroid/android_kernel_xiaomi_sm6150` 的 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考其他社区仓库。W1/W2 的具体补丁来自次要参考 LineageOS `qcom-sm8150-20` 的 `lineage-20`。

## 2. 来源与实施

- W1/W2 的 5.10 BPF 两波已按范围导入；参考分支 W1 基线已有 2024/2025 BPF name/info 和 arm64 JIT 预提交，因此补了 7 个 W1 前基线和 2 个 W1→W2 间隙 BPF 修正。完整清单和历史见 [compile-closure-notes.md](stage3-bpf/compile-closure-notes.md) 与 `stage3-bpf/optional-*-report.md`。
- 编译闭环所需前置（TCP ULP、xdp、page_pool、flow dissector 等）和已知编译/配置修复已处理；后续修改保持 Pzqqt 特性、阶段 0/0.5/1 修复和 LA.UM 更新不被覆盖。
- 提交遵循 [requirements.md](requirements.md)：优先 cherry-pick 上游/社区已有提交并保留原作者、Signed-off-by；自写提交说明原因；一个提交只解决一个问题；作者为 `kmzs123` 的提交不得作为来源。
- 构建验证在 DSH 的独立输出目录进行；最终 boot/recovery/dtbo 和整包由用户在 crDroid 中构建并刷入，Agent 不修改 crDroid。

## 3. 当前配置与验收

- `phoenix_defconfig` 当前与主参考一致：`CONFIG_DEBUG_INFO_BTF`、`CONFIG_BPF_LSM`、`BPF_PRELOAD`、`BPFILTER` 关闭；`CONFIG_BPF_SYSCALL`、`CONFIG_BPF_JIT`、`CONFIG_TLS`、`CONFIG_BPF_STREAM_PARSER`、`CONFIG_XDP_SOCKETS`、`CONFIG_BPF_LIRC_MODE2` 等保留。
- 当前验收以 BPF 核心和系统启动为准：
  - 内核镜像和模块构建通过。
  - 用户更新 crDroid 的内核 checkout 后重新构建、刷入，系统正常启动；`NetBpfLoad`/`bpfloader` 不再出现 BTF/map/verifier 致命错误，`bpf.progs_loaded=1`。
  - Wi-Fi、移动数据、热点（WPA2/WPA3）等网络功能基本正常；对已启用的 kTLS/TLS、XDP_SOCKETS、BPF_LIRC_MODE2、ftrace/BPF trampoline 做基本验证。
- vmlinux BTF 和 BPF_LSM 不属于当前验收；恢复条件见 [deferred.md](../deferred.md)。
- 编译和真机结果更新到 [status.md](../status.md)；历史细节写入 `stage3-bpf/compile-closure-notes.md`，不再堆进状态文档。

## 4. 后续

- 启动验证通过后，再按用户决定单独合入 OpenELA 4.14.357，并继续阶段 4 BakaSU / NoMount、阶段 5 完整 crDroid、阶段 6 VINTF 恢复。
- 当前暂缓的 BTF/BPF_LSM、pre-W1 BPF 稳定修复和未来 5.15+ BPF 不在本阶段继续展开。
