# 阶段 3 实施计划：完整 5.10 BPF/XDP 特性回移（含可选特性）

> 依据：[requirements.md](requirements.md)、[roadmap.md](roadmap.md)、[status.md](status.md)、[stage2-research.md](stage2-research.md) 及阶段 2 用户决定整理。
> 记录时间：2026-12-24；2026-12-25 更新（用户确认四项追加范围全部选 A；随后按 GKI 5.10 关闭 A③ 的 BPF_PRELOAD/bpfilter，见第 1 节）。本文件是实施计划，不是需求；阶段目标以 requirements/roadmap 和用户确认为准。

## 1. 已确认的目标和范围

- 用户确认：保留 `ro.bpf.kver_override=5.10.239`，阶段 3 实现完整 5.10 BPF/BTF；阶段 3 之后单独合入 OpenELA 4.14.357。
- **2026-12-24 后续用户决定（覆盖此前范围）**：在 AF_XDP 范围问题中明确“纳入 AF_XDP/XSKMAP，并且连 BPF_LSM 等可选 5.10 特性一起导入”，并在可选边界追问中补充“希望尽量完整回移 5.10 的特性”。因此阶段 3 现在按完整 5.10 BPF/XDP 特性处理：包含此前列出的 BTF/ringbuf/trampoline/struct_ops/local storage/bpf_iter/verifier/JIT/XDP/sockmap/sk_msg/perf/tracing/cgroup、必要的 RCU/ftrace/UMH/security 等依赖，也纳入 AF_XDP/XSKMAP、BPF_LSM 及 security/SELinux/LSM 前置块、BPF_PRELOAD、bpfilter、media LIRC/BPF 驱动、XDP 驱动支持、x86/其它架构 JIT、selftests/samples/tools/Documentation。
- **2026-12-25 用户确认（全部选 A）**：① BPF_LSM 追加 arm64 BPF trampoline/ftrace-direct 回移并启用/验证 `CONFIG_DEBUG_INFO_BTF=y`；② 完整回移 kTLS/TLS 栈并启用 `CONFIG_TLS`、`CONFIG_BPF_STREAM_PARSER`；③ 补齐 BPF_PRELOAD 的 kbuild `userprogs` 与 bpfilter 的 host UMH 并启用；④ 回填 W2 #267 `sysctl: pass kernel pointers to ->proc_handler` 并适配本地 Pzqqt/CAF handler。四项均需在配置/编译/真机阶段验证。其中 ③ 的 BPF_PRELOAD/bpfilter 后于同日按 GKI 5.10 关闭，见下条。
- **2026-12-25 后续决定（覆盖 A 项③）**：用户选择参考 GKI 5.10，关闭 `BPF_PRELOAD`/`BPF_PRELOAD_UMD` 与 `BPFILTER`/`BPFILTER_UMH`（提交 `5baeee706146`）。它们是目标 userprogs，需要 target libc（BPF_PRELOAD 还需 libelf）；crDroid 的 Clang-only kernel build 不提供这些环境，GKI 5.10/ACK 也不启用；上游 5.18 light-skeleton UMD 仍需要 target libc 且依赖本树缺失的 5.15 `BPF_PROG_TYPE_SYSCALL` 等 BPF 核心。其余 A 项（BTF/BPF_LSM、kTLS/TLS、XDP_SOCKETS、BPF_LIRC_MODE2 与 ftrace direct-call）保持不变。
- 仍不导入：与 BPF/XDP 无关的非 BPF 回移块（timespec64、userfaultfd/mremap/hugetlb、文件系统、设备/techpack/display/charging/ln8000/dtbo 等）、OpenELA 4.14.357 及其侧支、纯 treewide 机械转换/纯 SPDX 提交。`CONFIG_BPF_LSM` 不再预设为关闭，具体启用项在配置阶段按完整性要求核对。 但为 BPF cgroup sysctl 交互所需的 `sysctl: pass kernel pointers to ->proc_handler` 及后续 sysctl iter 迁移已由用户确认纳入（第 ①-④ 项 A 决定）。
- 不以 crDroid/Lineage 内核为基线；Pzqqt 特性、阶段 0/0.5/1 的修复和 LA.UM 更新必须保留。作者为 kmzs123 的提交不得作为来源或 cherry-pick 候选。

## 2. 上游来源和两波回移

- 唯一找到的同时含完整 5.10 BPF 两波且与 crDroid 17.0 有直接历史关系的来源：`LineageOS/android_kernel_qcom_sm8150` 的 `lineage-20`（本地 `refs/lineage/qcom-sm8150-20`，head `4a6b6ab5a1e4`）。crDroid 17.0 是它的后代，不是独立来源。
- 参考优先级（用户 2026-12-26 明确）：基线是 Pzqqt；主要参考是 `crdroidandroid/android_kernel_xiaomi_sm6150` 的 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考是社区其他仓库。上面的 LineageOS `qcom-sm8150-20` 是本次 W1/W2 的直接补丁来源，属于次要参考；后续配置和行为核对优先主参考。
- **W1（第一波）**：2025-07-22 至 2025-10-02，位于 `66beaaa3..1adbb9f8`，共 1662 个 first-parent 提交（其前的 172 个 userfaultfd/mremap/hugetlb 提交不属于 BPF，不导入）；提供 BTF、`BPF_BTF_LOAD`、cgroup sock_addr/sockopt、sk_storage 基础等。
- **W2（第二波）**：2026-04-24，位于 `f86aafff..9be6616` 的 first-parent 非 merge 提交（约 1062 个），提供 ringbuf、trampoline、struct_ops、local storage/sk_storage 泛化、bpf_iter、5.10 verifier/ALU32、redirect_peer、SK_LOOKUP 等。它的 BPF 特性提交在末尾 OpenELA 4.14.357 合并 `9be6616473e5` 之前；该 merge 及其 OpenELA 侧支不属于本阶段，不导入。
- 两波都基于 4.14.356-openela-rc1 开发；OpenELA 4.14.357 合并位于 W2 末尾。阶段 2 的研究未发现 BPF 栈直接依赖只有 OpenELA 4.14.357 才存在的 API，但当前 Pzqqt 是 4.14.336；因此“在 4.14.336 上完成编译/启动”仍需实际编译验证。
- `xiaomi-sm6150/android_kernel_xiaomi_sm6150` 的 `lineage-23.0-bpf` 不是 BPF-only 分支；`LineageOS` sm6150 分支只有第一波。camellia 4.14.357 是更大的另一套回移，不作为本阶段导入源。

### 2.1 实施中的修正：W1/W2 不是自足范围

- 在 W1 第 7 个候选 `bf2db6b3c8f9`（`bpf: Fix compiler warning on info.map_ids for 32bit platform`）上出现 `kernel/bpf/syscall.c` 冲突：参考分支的 W1 基线已经有 `bpf_prog_info.name/map_ids/load_time/uid` 和 `bpf_map_info.name` 等实现，而 Pzqqt 4.14.336 没有。只导入 W1/W2 不能复现参考树。
- 原因：参考分支在 W1 之前已有 2024-03 的 BPF name/info 回移和 2025-03 的 arm64 BPF JIT 可执行内存预提交；它们不在 subagent 原先界定的 W1/W2 两段内。W1 与 W2 之间还有针对 W1 BPF 提交的修正。
- 用 `0bee762563a4..9be6616473e5` 完整 first-parent 范围重新筛选：35,531 个非 merge 提交中，路径/主题过滤后 union 为 1,722，比原 W1/W2 union 多 18 个提交。18 个中：
  - **W1 前基线 7 个**，需要导入：`5c69e70322f5`、`81c6b83d85bf`、`0838aa85b7df`、`6b3a3a549ab1`（BPF prog/map name/info 回移），`840cb70ed2f0`、`1290f6beaa35`、`9047d7714d2d`（arm64 BPF JIT 可执行内存基线）；
  - **W1→W2 间隙修正 2 个**，需要导入：`78411b6e43ea`（cgroup_bpf 生命周期 fixup，基础提交 `dda4eba1de9d` 在 W1 中）、`d46308861ebb`（`*_or_null` verifier 修复）；
  - 排除 7 个 2005-2017 的旧历史提交（由合并拓扑带入，内容已在 4.14 基线中）、1 个通用 CFI patchset 更新 `fe5ed3f60973`（与 BPF 核心运行时无关）和 1 个临时的 CFI 校验 fixup `4734eca2fc49`（其目标代码在 W2 开头 `9dc1c2dcdc1a` 被 revert）。
- 这 7 个 W1 前基线已按源顺序干净应用。W1 前 230/958 个筛选候选已在基线和前置补充之后应用（部分提交含下列手工适配）；W1 第 231 个起的候选、W1→W2 间隙修正和 W2 尚未完成。
- 通用依赖层单独编译在 `kernel/rcu/tasks.h:569` 失败：`CONFIG_TASKS_TRACE_RCU` 尚未启用。该配置由 W2 的 `057dfc4c53db` 在 `init/Kconfig` 中 select，待 W2 导入后统一启用并做阶段 3 编译。这不是独立代码缺陷；现已通过 olddefconfig 启用 `CONFIG_TASKS_TRACE_RCU`，该问题不再阻塞。
- W1 导入到第 231 个候选时进一步发现：BPF/XDP 候选还依赖不在原过滤范围内的非 BPF 前置。已按编译闭环补入 6 个提交：`34572012`（TCP ULP UID）、`5982012c`（xdp_rxq_info_is_reg）、`e39e494c`（xdp_frame）、`d24bb47c`（XDP allocator ID）、`62ad9d55`（page_pool）、`c77b9577`（page_pool 作为 xdp_return_frame allocator）。这些提交都在源 first-parent 历史中，作者不是 kmzs123。
- 为适配本地 4.14 代码，已进行必要的手工适配：更新 `net/ipv4/tcp_input.c`/`tcp_fastopen.c` 的 `tcp_call_bpf()` 调用点；在 `tcp_write_timeout()` 手工插入 RTO callback 块；为 `inet_dgram_connect()` 补 `err` 变量；在保留本地 bind 条件（不含 `force_bind_address_no_port`）的前提下加入 POST_BIND 钩子；IPv6 GRE 缺 collect_md 路径，保留本地旧实现，只应用 UAPI/filter/IPv4 部分。适配随原 cherry-pick 提交保留原作者和 `-x`。
- 候选列表中还混有 treewide 机械转换/纯 SPDX 提交（如 `d4be0916bb14`、`1cecdb565289` 等 8 个）；仍按范围排除。用户后续已确认 AF_XDP/XSKMAP 和 BPF_LSM 等可选 5.10 特性纳入。

### 2.2 后续范围决定与待办

- 用户已确认纳入 AF_XDP/XSKMAP，并进一步要求尽量完整回移 5.10 特性；本计划按 1 节列出的完整 BPF/XDP 范围执行，不再等待范围选择。
- 需同步检查并启用相应配置与构建入口：`CONFIG_BPF_LSM`、BPF LSM/security 钩子、`CONFIG_BPF_PRELOAD`、bpfilter、AF_XDP、XDP 驱动、架构 JIT 和测试/文档；具体配置在 `bpf-config` 阶段逐项验证。用户 2026-12-25 进一步确认 BPF_LSM arm64 运行时/BTF、完整 kTLS、BPF_PRELOAD/bpfilter 启用和 sysctl 迁移全部选 A。

### 2.3 三份候选分析报告结论

- 报告文件：`.stage3-bpf/optional-af-xdp-report.md`、`optional-bpf-lsm-report.md`、`optional-other-report.md`；对应 W1/W2 机器清单在 `.stage3-bpf/optional-*-w1.txt`/`-w2.txt`。
- **AF_XDP/XDP**：W1 需新增 79 个、W2 需新增 16 个。W1 第 231 个候选前必须严格按源序补 `eccf9408`、`1e725c77`、`02ff66ec`、`aa274b9f`、`9cf5f955` 五个 net/xdp 核心提交；`b011465d` 源序在已应用区间内，需乱序回填以满足后续 `60e85ad8`/`5175d8b7`。`CONFIG_XDP_SOCKETS` 在 W2 的 `3b28ce08` 之前必须保持关闭（W1 树缺 `ndo_xsk_wakeup`）；`229a9fab` 只应保留 XDP 部分，丢弃 `nla_policy`/`strict_start_type` hunk。另需 `9127d94e`、`0d323b38`、`cfffabe2` 等前置。源 W1/W2 未包含 AF_XDP 驱动零拷贝实现。
- **BPF_LSM/security**：W1 3 个、W2 71 个（61 个新增）、W1→W2 间隙/侧支 3 个候选；需完整 LSM hook ABI、有序初始化、LSM blob、SELinux/Smack 抽象和 BPF_LSM core。代码已按用户要求导入。BPF_LSM 的 attach 需要 `CONFIG_DEBUG_INFO_BTF=y`；所有本地 4.14 ref 均无 arm64 `bpf_arch_text_poke`/`arch_prepare_bpf_trampoline`/`HAVE_DYNAMIC_FTRACE_WITH_DIRECT_CALLS`，所以当前 4.14 arm64 不能在导入后直接运行 BPF_LSM attach。用户 2026-12-25 确认 A：追加 arm64 BPF trampoline/ftrace-direct 回移并启用/验证 BTF。调研已完成（摘要见 `.stage3-bpf/arm64-trampoline-research.md`），选定 OpenEuler OLK-5.10 legacy direct-call 路线（legacy direct API + `orig_x0` + `-fpatchable-function-entry=7,5` literal 长跳）；需按 BTF → 通用 ftrace 前置 → arm64 ftrace-with-regs → arm64 JIT/trampoline → direct call → 启用 BPF_LSM 顺序实施。
- **其他可选特性**：W1 68 个、W2 43 个新增候选。主清单与 media LIRC/BPF、BPF_PRELOAD/iterators、bpfilter/UMD 强耦合，必须补对应源码前置；Pzqqt Xiaomi `ir-spi.c` 需手工移除对将被删除的 `media/lirc_dev.h` 的 include。BPF_PRELOAD 缺 kbuild `userprogs` 基础设施，当前 `tools/lib/bpf` 不完整且不可编译，运行时依赖 BTF；目标 UMD 需要 aarch64 musl 静态 libelf（现有 prebuilts 只有 x86_64 host libelf），bpfilter 应从 hostprogs 改为 userprogs 并目标静态编译；源码已导入，用户 2026-12-25 确认 A：补齐基础设施并启用（详见 `.stage3-bpf/preload-umh-research.md`）。另有 21 个非 arm64 JIT 候选和 7 个纯 tools/docs 候选。
- 后续动作已完成：扩展清单已合并并按计划执行，W1 已处理完成；纯 treewide/SPDX 候选和无关非 BPF 块已排除。
- 实施进度（2026-12-24）：W1 扩展清单 867/867 已处理，当前 HEAD `8b0fd90cca6b`，工作树干净，累计 1138 个提交。W1 处理含 1 个 kTLS 转换跳过、1 个空提交跳过、3 个仅保留通用 BPF/skmsg 部分的提交。编译闭环前置 14 个：最初的 6 个、`fdc4efd`（IPv6 SR）、`19b468b`（GSO SCTP）以及 6 个 flow dissector 前序（`97a99fa9`、`5a0401a3`、`9f61e3cd`、`236e0955`、`4cf7b849`、`fef67e5e`）；另有 LSM 预基线 `cdb04bf5` 和自写适配 `4b69209974f8`。
- kTLS/sk_msg 集成（用户已确认 A）：c920 所需 kTLS 栈主体（源 `947b473a7071`..`c9200223^`，105 个缺失提交）及 c920 之后的 W2 TLS 前置（write-space、async decryption、recvmsg peek/lowat/control、bio/iov_iter 等）已回填；3 个旧部分提交 TLS hunks 已补全，W2 #606/#607 及后续 TLS 相关提交已通过；`CONFIG_TLS`、`CONFIG_BPF_STREAM_PARSER` 仍为 n，待配置与验证。
- 编译待办：参考栈 `page_pool_unmap_page` 仍只有声明/调用未见实现；`CONFIG_TASKS_TRACE_RCU` 已通过 olddefconfig 启用；BTF 工具链调研已完成（摘要见 `.stage3-bpf/btf-toolchain-research.md`）：需补 `CONFIG_DEBUG_INFO_BTF` Kconfig、`include/linux/btf_ids.h` 的 `STT_OBJECT`、v5.10 BTF-capable `tools/lib/bpf`/tools 头文件、`tools/bpf/resolve_btfids` 与 top Makefile `prepare-resolve_btfids`、pahole enum64 flags，并考虑启用 `CONFIG_DEBUG_INFO_DWARF4=y`。
- W2 导入进度（2026-12-25）：W2 扩展清单 808/808 已完成（1 个已存在空提交 `f2623742854a` 跳过）；历史前置与 gap 修正均已处理，完成 #799–#808。当前 HEAD `8b26c9a1ea9c`、累计 2312 个提交，工作树干净。核心临时配置编译闭环已通过：build12/build13 均 rc=0 并生成 `Image`（A 项配置仍关闭，bpfilter 被跳过）；期间已按上游前置与本地适配补齐编译缺口，详见 `.stage3-bpf/compile-closure-notes.md`。下一步进入 A 项配置与工具链实现。
- A 项调研（2026-12-25）：BTF/resolve_btfids 见 `.stage3-bpf/btf-toolchain-research.md`；BPF_PRELOAD/bpfilter 见 `.stage3-bpf/preload-umh-research.md`；arm64 BPF trampoline/ftrace-direct 见 `.stage3-bpf/arm64-trampoline-research.md`（选定 OLK-5.10 legacy direct-call 路线）。

## 3. 导入方法

1. 以当前 `f90ec5738ea6` 为起点创建本地阶段 3 分支（`stage3-bpf`），不推送、不改写已发布历史；校验通过后再快进 `pzqqt-17.0-phoenix` 并推送。
2. 先导入通用前置依赖（以 `git cherry-pick -x -s` 保留原作者和来源）：
   - `kvcalloc`/kvmalloc overflow helpers：`8d9fed47ce17`、`04247ea93695` 等；
   - `migrate_disable()`：`1412bc93b2c9`；
   - RCU Tasks Trace 及 `rcu_replace_pointer` 等系列（W2 的 RCU 提交）；
   - `hlist_unhashed_lockless`：`05ab243d5ecf`；
   - ftrace direct 系列（`f35956b7d7d6`、`ee927d6a4f82`、`37a67e1a87a8`、`f263c6cacce7` 等）；
   - 其它在编译闭环中发现的必要依赖（不因为路径筛选而漏掉 `vfs_mkobj`/nsfs/device_cgroup 等真正需要的接口）。
3. 生成候选列表：按源 first-parent 顺序，筛选 BPF/XDP 核心路径、主题提交以及 1 节新增的可选特性范围；逐步排除仍不导入的非 BPF 块。候选列表放在 `/home/kmzs/DSH/.stage3-bpf/`（不进入内核仓库）。除原 W1/W2 外，还需包含 2.1 节发现的 W1 前基线、W1→W2 间隙 BPF 修正，以及可选特性所需的非 BPF 前置。
4. 按源顺序分批 cherry-pick **W1 前基线 → W1 BPF/XDP 核心及可选特性周边 → W1→W2 间隙修正 → W2 BPF/XDP 核心及可选特性周边**。每批都保留原作者和 `-x -s`；对 `include/linux/bpf*.h`、`include/uapi/linux/bpf.h`、`kernel/bpf/syscall.c`、`net/core/filter.c`、cgroup/RCU/ftrace/LSM 共享文件的冲突逐 hunk 审查。
5. 配置核对：启用 `CONFIG_NET_ACT_BPF=y`，确认 `BPF_SYSCALL`、`CGROUP_BPF`、`BPF_JIT`、`BPF_JIT_ALWAYS_ON`、`BPF_EVENTS`、`NET_CLS_BPF`、`HAVE_EBPF_JIT`、`NET_SCH_INGRESS`、`NET_CLS_ACT` 等，以及 RCU Tasks Trace、function tracer/ftrace direct、BPF_LSM/security 所需配置。用户 2026-12-25 确认 A 后：启用/验证 `CONFIG_DEBUG_INFO_BTF=y` 并补 arm64 BPF trampoline/ftrace-direct；补齐 `BPF_PRELOAD` 的 kbuild `userprogs` 与 bpfilter 的 host UMH 并启用；完整回移 kTLS 栈并启用 `CONFIG_TLS`、`CONFIG_BPF_STREAM_PARSER`；回填 sysctl proc_handler 迁移。W2 `3b28ce08` 已应用，配置阶段可评估启用 `CONFIG_XDP_SOCKETS`；A 项配置在对应代码/工具完成后必须启用。
6. 编译闭环：每层完成后用 crDroid Clang/LLVM 环境编译 `Image`、`Image.gz`、DTB/DTBO、模块、`modules_install`、`headers_install`。编译产物使用独立输出目录，不覆盖阶段 0/1 的证据。
7. 审计 Pzqqt 特性：f2fs 6.x、MGLRU、LMK/perproc reclaim、KGSL 等路径不得被覆盖；出现共享 cgroup/mm 头文件冲突时保留本地语义。检查最终导入清单没有 kmzs123 作者。
8. 编译通过后由用户构建最终镜像并刷入，验证 `NetBpfLoad`、`bpf.progs_loaded`、网络功能；之后再进入 OpenELA 步骤。

## 4. 已识别的主要风险

- 两波合计待筛选的 BPF/依赖提交数量很大（千级），且不是连续区间；必须依赖路径筛选 + 编译闭环，可能还需补充波内通用提交或少量 base 提交。
- W1/W2 参考基线为 4.14.356-openela-rc1，当前 Pzqqt 为 4.14.336；存在上下文漂移，必须用编译和真机日志验证。
- 参考 W1 基线本身已有 W1 之前的 BPF 回移；合并侧支也可能带入额外 BPF 特性。已补已知的 7 个基线和 2 个间隙修正，但编译闭环仍可能发现更多依赖，不能假设 W1/W2 两段就是完整集合。
- 用户要求尽量完整回移 5.10 特性后，导入量显著扩大：AF_XDP/xsk、BPF_LSM/security-LSM、BPF_PRELOAD、bpfilter、media LIRC/BPF、XDP 驱动、x86/其它架构 JIT 以及测试/文档都会增加回移提交、冲突和维护成本；需要分层记录和验证。
- Pzqqt 已有部分 BPF UAPI/helper 回移，但实现不完整；不能把 UAPI helper 枚举误当作 BPF 能力，也不能只补 BTF 或单个 helper。
- 共享 cgroup/mm 文件与 MGLRU、LMK、f2fs 6.x 等 Pzqqt 特性重叠；`net/core/filter.c`、`include/linux/bpf.h` 等核心文件冲突可预期。
- BPF_LSM 相关代码与 `security/SELinux/LSM` 前置块现在要求纳入；它们可能改变内核安全钩子和配置行为，必须单独编译并记录与 Pzqqt/阶段 0/0.5/1 的交互。
- BPF_LSM 的 arm64 运行时缺口：本地所有 4.14 ref 均无所需实现；调研选定 OpenEuler OLK-5.10 legacy direct-call 路线，需回移 BTF/通用 ftrace 前置、arm64 ftrace-with-regs、arm64 JIT/trampoline 和 literal 长跳 direct call（约 10+17 个提交）；7,5 布局会增加 Image 体积；本地 `e21aa341785c` 被 KABI revert，若复用 `bpf_tramp_image` 需处理兼容。详见 `.stage3-bpf/arm64-trampoline-research.md`。
- BPF_PRELOAD 的真实缺口是 kbuild `userprogs`、完整 v5.10 `tools/lib/bpf`/tools 头文件、aarch64 musl 静态 libelf 与 BTF 运行时依赖；bpfilter 需从 hostprogs 改为 userprogs 并目标静态编译；`include/linux/usermode_driver.h` 的 `exit_umh()` guard 只按 `CONFIG_BPFILTER`，BPF_PRELOAD-only 需改为 `CONFIG_USERMODE_DRIVER`。详见 `.stage3-bpf/preload-umh-research.md`。
- kTLS/sk_msg 集成进行中：用户 2026-12-25 确认 A；kTLS 主体及 W2 TLS 前置已回填，W2 已完成 808/808；`CONFIG_TLS`、`CONFIG_BPF_STREAM_PARSER` 仍为 n，配置与验证待做。
- 核心临时配置（A 项关闭）的 Image 编译已通过（build12/13 rc=0），但 build12/13 为当前对象树上的构建，不是 A 项启用后的最终干净编译；A 项（BPF_LSM/BTF/TLS/BPF_PRELOAD/BPFILTER/XDP_SOCKETS/BPF_LIRC_MODE2 等）启用后可能继续暴露编译/链接问题；构建日志显示 bpfilter 因 `CC cannot link executables` 被跳过。`bpf_send_signal` 未采用上游 `PIDTYPE_TGID`（依赖本地缺失的新 PID 布局），使用本地 `group_send_sig_info`/`send_sig_info` 适配，需真机/helper 验证信号语义。详情见 `.stage3-bpf/compile-closure-notes.md`。
- `page_pool_unmap_page` 在参考 W1 栈中只有声明/调用未见实现；启用 `CONFIG_PAGE_POOL` 时需在编译/链接阶段补齐或确认其关闭。sysfs BTF/link-vmlinux 已导入，但 `CONFIG_DEBUG_INFO_BTF` 的构建前置（Kconfig、pahole、resolve_btfids、Clang DWARF）仍需验证；W2 #399 引用的 `tools/bpf/resolve_btfids` 工具在所有可达本地 ref 中不存在，启用 `CONFIG_DEBUG_INFO_BTF=y` 前必须补齐。
- 通用 CFI patchset 更新不属于 BPF 核心；当前 `phoenix_defconfig` 未启用 `CONFIG_CFI_CLANG`，因此不导入 `fe5ed3f6`。W2 候选中的 CFI 校验 revert `9dc1c2d` 仍留在清单中，应用 W2 时再核对是否与当前 CFI 配置一致。
- 用户 2026-12-25 确认的 84 文件 sysctl proc_handler 迁移、kTLS 栈、arm64 trampoline/ftrace-direct 与 BPF_PRELOAD/bpfilter 基础设施均会显著扩大工作量；需分别跟踪、提交和验证。其中 sysctl #267 已回填并完成本地/主要 handler 适配（staging/lustre 除外）；BPF_PRELOAD/bpfilter 后于同日按 GKI 5.10 关闭，见第 1 节。
- 后续 Android 17 QPR 可能要求 5.15；当前阶段只按 26Q2 的 5.10 目标评估。

## 5. 验收

- 编译通过并生成内核镜像，阶段 0/0.5/1 修复和 Pzqqt 特性保留。
- 用户构建/刷入后 `NetBpfLoad` 通过，无 BTF/map/verifier 致命错误，`bpf.progs_loaded=1`；Wi-Fi、移动数据、热点等网络功能基本正常。
- 用户确认的四项 A 验收（第③项 BPF_PRELOAD/bpfilter 已按后续 GKI 5.10 决定关闭，不计入当前验收）：`CONFIG_DEBUG_INFO_BTF` 构建通过且 BPF_LSM 可 attach；kTLS/BPF 集成与相关配置可用；BPF cgroup sysctl 新 proc_handler API 路径验证通过。
- 合并范围/来源、冲突处理、编译与真机结果更新到 `status.md`、`engineering-notes.md`；OpenELA 留待阶段 3 之后按用户决定单独合入。
