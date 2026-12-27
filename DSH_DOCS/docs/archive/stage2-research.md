# 阶段 2 研究：BPF 目标与 OpenELA

> **已归档（2026-12-27）**：原阶段计划已终止；本文保留为阶段 2 研究记录。当前状态见 [../status.md](../status.md)。

> 本文件是阶段 2 的研究记录和决策材料，不是需求。记录时间：2026-12-24。
> 当前内核 HEAD：`f90ec5738ea6`（Pzqqt 4.14.336 + 阶段 0/0.5/1）。本阶段只做只读研究，未实现或合入 BPF，也未合入 OpenELA。
> **用户决定（2026-12-24）：** 保留 `ro.bpf.kver_override=5.10.239`，阶段 3 实现完整 5.10 BPF/BTF；OpenELA 排在阶段 3 之后单独合入验证。详细决定见第 4 节。
> **2026-12-26 范围更新：** 按主参考 crDroid 配置，当前阶段 3 关闭并暂缓 vmlinux BTF/BPF_LSM（见 [deferred.md](../deferred.md)）；BPF 核心、对象 BTF（`BPF_BTF_LOAD`）及其它已选特性保留。本文保留当时的研究和决定记录。
> 研究对象：Android 17 26Q2（API 37）、`ro.bpf.kver_override=5.10.239`、OpenELA `v4.14.357-openela`、官方 crDroid `17.0` sm6150 内核参考。

## 1. 结论摘要

- **BPF 目标：建议保留 `ro.bpf.kver_override=5.10.239`，按完整 5.10 BPF/BTF 栈实现阶段 3。** 当前 A17 26Q2 的 `NetBpfLoad` 在 4.14 上会先在 5.4 硬门失败；即使绕过运行时硬门，26Q2 的 netd BPF 程序矩阵最低也需要 5.10。当前内核没有 BTF 对象加载、ringbuf、sk_storage、cgroup sockaddr/sockopt 等 5.10 能力，只补 BTF 或单个 map/helper 无法完成启动。
- **不建议删除或降低 override 作为修复。** 4.14 会触发 5.4 硬门；5.4 也不具备 26Q2 netd 程序矩阵。系统侧 BPF-less 补丁会修改 crDroid 的 Connectivity/system/bpf/system/netd/system/core 等项目，超出当前“只改 DSH”的边界。
- **OpenELA 4.14.357 有真实价值，但不能替代 BPF。** 它的稳定内容截止到 4.19.323（2024-11），不是 2025/2026 年的完整覆盖；合并到当前 Pzqqt HEAD 会有约 26 个冲突文件/44 个冲突块。是否合入及先后由用户决定。
- **参考实现存在：** 官方 crDroid `17.0` 内核分支（4.14.357）已经包含一套完整的 5.10 BPF/BTF 源码回移，可作为阶段 3 的上游来源；该分支只能作为参考/补丁来源，不能当作本项目基线。
- **顺序建议：** 综合“当前唯一确定的启动阻塞是 BPF”和“一次验证一个主要变量”的项目规则，建议 **阶段 3 BPF 先行，OpenELA 作为后续独立变体验证**。如果用户更重视直接复用 crDroid 的 BPF 批次、减少基线漂移，也可以选择 **OpenELA 先行**；代价是启动修复推迟，并且要在 BPF 之前解决约 26 个冲突。

## 2. `ro.bpf.kver_override=5.10.239` 与 Android 17 BPF 目标

### 2.1 override 的来源和语义

- 设备树 `android_device_xiaomi_sm6150-common/product.prop` 当前设置 `ro.bpf.kver_override=5.10.239`。设备树历史由维护者 basamaryan 加入并升级：`2a5950e5`（2025-07，初始 5.4.186）→ `b4125327`（2025-10，5.4.299，“matches android12-5.4”）→ `e58e5ab7`（5.10.239，“matches android12-5.10”，测试项为 `atest netd_integration_test`）。
- 两处用户态消费者：平台 `system/bpf/loader/bpfloader.rs` 的 `kernel_version()` 和 Connectivity 的 `KernelUtils.h::uncachedKernelVersion()` / `NetBpfLoad`。它只改变用户态比较用的内核版本，**不会给内核增加 BPF/BTF 能力**。
- 该 override 不是 AOSP 上游机制：AOSP `android17-release` 的 `KernelUtils.h` 有 `minSupportedKernelVer`（API 37 为 5.10），但没有 `ro.bpf.kver_override`。override 由 LineageOS/crDroid 社区补丁加入（Connectivity `ab21b78a18`，Michael Bestas；“Allow overriding kernel version”的测试说明是 4.14 内核 + 5.4 BPF 回移以 5.4 启动；system/bpf `1787201e` 由 kyasu 添加）。
- 结论：`5.10.239` 不是随意数值，而是“4.14 内核通过回移提供 5.10 BPF 能力”的有意目标。它匹配 android12-5.10 的一个历史版本，但没有证据表明 A17 会检查 5.10.239 这个精确子版本；实际需要的是 5.10 级能力。

### 2.2 Android 17 26Q2 实际要求

- 当前日志为 A17 26Q2/API 37.0；`NetBpfLoad` 的版本门依次要求 4.9、4.14、4.19、5.4（25Q2 起硬失败），5.10 在 25Q4 起只是 warning，26Q4 起才硬要求 5.15。
- 但 **26Q2 的 netd 程序矩阵**（`packages/modules/Connectivity/bpf/progs/netd.c`）中，5.10/5.15/6.1/6.6/6.12/6.18 是唯一受支持的内核列；4.14 和 5.4 列为空。也就是说，删除 override 后即使 5.4 硬门能通过，26Q2 也缺少 4.14/5.4 的 netd 程序。平台侧 `KernelUtils.h` 对 API 37 的编译期最低内核为 5.10，系统 netd 测试也以 5.10 为目标。
- 当前日志中的 kver `50a00ef` 是 override 生效的结果；随后 `offload.o` 在 raw loader 的 `createMaps` 中因 5.10 版本触发 BTF 上传（`BPF_BTF_LOAD`），4.14 内核没有该命令，`btf__load_into_kernel` 返回 `-EINVAL`，导致 `bpfloader` exit 38 和 `reboot_on_failure`。
- 必须区分两种“缺”：当前内核有部分 UAPI helper 枚举（历史上有 `bpf_ktime_get_boot_ns` 等回移），但 `kernel/bpf` 没有对应实现；不能把枚举当成能力。A17 的 5.10 路径使用 ringbuf、sk_storage、cgroup sock_addr/sockopt 等，必须在阶段 3 补齐完整实现。

### 2.3 当前 4.14 基线缺口

- 已启用：`CONFIG_BPF`、`CONFIG_BPF_SYSCALL`、`CONFIG_BPF_JIT`、`CONFIG_BPF_JIT_ALWAYS_ON`、`CONFIG_CGROUP_BPF`、`CONFIG_BPF_EVENTS`、`CONFIG_NET_CLS_BPF` 等。
- 缺少：`kernel/bpf/btf.c`、`ringbuf.c`、`local_storage.c`/`bpf_local_storage.c`、`trampoline.c`、`bpf_lsm.c`、`bpf_iter.c`、`bpf_struct_ops.c` 等；UAPI 没有 `BPF_BTF_LOAD`、5.10 map/prog/attach 类型和完整 helper；`CONFIG_NET_ACT_BPF` 未启用（当前配置为 `# CONFIG_NET_ACT_BPF is not set`），而 netd 的 `schedact`/ingress 程序需要它。
- **A17 的对象 BTF 加载不需要 `CONFIG_DEBUG_INFO_BTF`：** BTF 对象通过 `BPF_BTF_LOAD` 上传，`btf.o` 由 `CONFIG_BPF_SYSCALL` 构建；`CONFIG_DEBUG_INFO_BTF` 是 vmlinux BTF/CO-RE 相关。当前 Android 17 BPF 加载路径没有实际 CO-RE 读取需求；若以后启用 vmlinux BTF，还需补齐 `resolve_btfids` 工具链。`CONFIG_BPF_LSM` 当前也不是启动必需。

### 2.4 可选方案

| 方案 | 结论 | 主要代价/风险 |
| --- | --- | --- |
| **5.10 完整 BPF/BTF 栈，保留 override 5.10.239** | 与 A17 26Q2 程序矩阵、平台假设和社区参考一致，推荐 | 工作量大，需基于完整 5.10 回移适配 Pzqqt/LA.UM；未来 A17 QPR 可能继续提高要求 |
| 删除/降到 4.14 | 不可行；会触发 5.4 硬门，且缺少 26Q2 netd 程序 | 无法提供 A17 网络 BPF 功能 |
| 降到 5.4 并回移 5.4 栈 | 能过 5.4 硬门，但 26Q2 没有 5.4 netd 程序，功能不完整 | 仍需大量回移；可能能启动但不能满足网络功能，需真机验证 |
| 系统侧 BPF-less 补丁 | 社区有 A17 QPR2 思路，但需要修改 crDroid 的多个系统组件 | 超出当前 DSH 修改边界；失去/降级 BPF 功能，需单独维护 |
| 直接 5.15 | 对应未来 A17 QPR2 的 5.15 方向 | 当前不需要；4.14 上缺少完整 5.15 回移参考，工作量更大 |

### 2.5 参考实现与规模

- 官方 crDroid `17.0` 内核分支（`refs/crdroid/17.0`，head `c7d92ebb`）为 4.14.357，含 `kernel/bpf/btf.c` 以及 `ringbuf`、`local_storage`、`trampoline`、`struct_ops`、`bpf_iter`、BPF LSM/SELinux 等回移；特性级别为 5.10，并带有后续稳定修复。
- BPF 批次基线为 `4.14.356-openela-rc1`；BPF 相关提交集中在 2025-09-26 至 2025-10-02，属于一次约 1835 个提交的回移波。核心 BPF 路径约 777 个提交；较宽的 BPF 相关文件共 48 个，+30,571/-5,219 行。参考批次中的提交作者为上游原作者，提交者为 crDroid 的 basamaryan；不需要引用任何 kmzs123 作者的提交。
- 其他参考：4.14.357-openela + 5.10 BPF 回移 + `ro.bpf.kver_override=5.10.239` 的社区设备（camellia）也报告 A16/A17 bpfloader/netd 通过；这是社区自述，未在 phoenix 上验证。Pzqqt marble PR #61 是“最小补丁 + 伪造 5.15 uname”的另一种未合并尝试，不作为本项目路径。

## 3. OpenELA 4.14.357

- tag：`v4.14.357-openela`，commit `1e6347375d08`，tagger 日期 2026-03-13；tag 内 `.elts/config.yaml` 为 `base: 4.14.336`、`upstream_base: 4.19.304`、`upstream_version: 4.19.323`。
- 内容与规模：从当前基线（Linux 4.14.336）到该 tag 共 2020 个线性提交、约 1597 个文件变更（+33,216/-12,357），主要对应 `4.19.304..4.19.323` 的回移；4.14.357 另手选了 5 个修复。**稳定内容截止到 4.19.323（2024-11），不含 4.19.324/4.19.325；tag 日期 2026-03 不代表 2026 年的完整安全覆盖。**
- OpenELA 的 4.14.356 在 2025 年有两个 hash 不同、版本映射相同的提交，说明历史被重切过；如果要合入，应固定到具体 tag/commit，不要追随分支头。
- OpenELA 本身不含 `kernel/bpf/btf.c`/5.10 BPF 回移，不是 BPF 的前置或替代品。它与 BPF 有少量重叠（`net/core/filter.c` 等）；crDroid 17.0 分支是“OpenELA 4.14.357 + 后续 BPF/BTF 回移”，BPF 批次基线为 4.14.356-openela-rc1。
- 对当前 HEAD 的只读 `git merge-tree` 测试：**26 个内容冲突文件、44 个冲突块**；热点为 binder、f2fs、TCP sysctl/netns、SELinux、qrtr、`mm/page_alloc.c`（QCOM LMK）、`net/core/filter.c`（BPF），另有少量 driver/fs 文件。`mm/vmscan.c` 没有文本冲突，但与 Pzqqt 的 MGLRU 是高风险语义重叠。阶段 0/0.5/1 的已知修改文件不在冲突列表中，但自动合并仍需审查。
- 价值：这是当前 Android 4.14 common 停更后成体系的 4.14 稳定更新来源，覆盖网络/netfilter、mm、f2fs、binder、SELinux、crypto 等实际子系统；很多补丁尚不在当前树中。代价是一次性的 26 个冲突解决和后续维护；版本字符串会从 `4.14.336-Paradox` 变为 `4.14.357-openela-Paradox`，对 VINTF 后续影响尚未验证。
- 建议：**不建议永久跳过**；如果合入，应作为独立变体验证。顺序上，BPF 是当前唯一确定的启动阻塞，而 OpenELA 的价值属于稳定性/安全增量；因此本记录主推荐“BPF 先行，OpenELA 后续单独合入”。若阶段 3 打算大量直接复用 crDroid 的 5.10 回移，先合 OpenELA 4.14.357 对齐参考基线也是一个合理的备选，但会推迟启动修复，并需接受在开机前先处理 26 个冲突。

## 4. 用户决定（2026-12-24）

1. **BPF 目标：** 保留 `ro.bpf.kver_override=5.10.239`，阶段 3 采用并实现**完整 5.10 BPF/BTF 栈**。
2. **OpenELA：** **阶段 3 BPF 先行**；之后单独合入 `v4.14.357-openela` 并验证，不永久跳过。
3. 因而后续顺序为：阶段 3 完整 5.10 BPF/BTF → OpenELA 4.14.357 单独合入和验证 → BakaSU / NoMount → 完整 crDroid 构建 → VINTF 恢复。具体实现仍按项目要求分阶段、保留 Pzqqt 特性，并以用户最终镜像验证为准。

截至本记录，用户决定已经作出，但阶段 3 和 OpenELA 合入尚未实施。

## 5. 阶段 3 的验证方向（用户已批准 5.10 目标）

- 先单独编译验证完整 BPF 回移（保留 Pzqqt 特性、阶段 0/0.5/1 修复和 LA.UM 更新）；再构建最终镜像由用户刷入。
- 观察 `NetBpfLoad` 是否通过，`bpf.progs_loaded=1`，无 BTF/map/verifier 致命错误；随后验证 netd/offload/clatd/dscpPolicy/test 等对象和 Wi-Fi、数据、热点、CLAT、流量统计、防火墙等网络功能。
- 真机验证必须分变量：先 BPF，后 OpenELA（如果选择后者），或在选择 OpenELA 先行时明确记录合入后编译验证、再到 BPF 后做启动验证。

## 6. 主要证据与来源

- 本地 crDroid 源码：`/home/kmzs/crDroid/packages/modules/Connectivity/bpf/loader/NetBpfLoad.cpp`、`.../bpf/progs/netd.c`、`.../bpf/progs/offload.c`、`.../bpf/headers/include/bpf/KernelUtils.h`、`.../bpf/headers/include/bpf/BpfUtils.h`、`/home/kmzs/crDroid/system/bpf/loader/bpfloader.rs`。
- 本地设备树：`product.prop` 与提交 `2a5950e5`、`b4125327`、`e58e5ab7`。
- 当前内核与日志：`/home/kmzs/DSH/logs/1df8da9-console-ramoops-0`、`.kernel-out-stage0/.config`、`arch/arm64/configs/phoenix_defconfig`。
- 参考内核：`refs/crdroid/17.0`（官方 crDroid sm6150），关键提交 `6b65f3d4b600`（BTF）、`24f79a5bf90e`（ringbuf）、`c4d691214243`（trampoline）、`6b86ad36f44f`（struct_ops）等。
- OpenELA：`refs/openela/4.14.357`（commit `1e6347375d08`）；OpenELA `linux-4.14.y` 历史与 tag 内 `.elts` 元数据；4.19.323/4.19.325 公告和 ChangeLog。
- 外部参考：AOSP `66d7b632b0`/android17-release `KernelUtils.h`；crDroid Connectivity `ab21b78a18`；system/bpf `1787201e`；sm6150-common `e58e5ab7`；camellia 4.14.357+5.10 BPF README；`techyminati/fuck-bpf`；`bpfless-luna`。
