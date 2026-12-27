# 阶段 3 可选特性：BPF_LSM 与 security/SELinux/LSM 前置只读分析报告

> 分析时间：2026-12-24（UTC）。分析对象：`/home/kmzs/DSH/android_kernel_xiaomi_sm6150`，源 ref `refs/lineage/qcom-sm8150-20`（head `4a6b6ab5a1e4`）。
> 本报告为只读分析：未联网、未修改内核仓库源码、未执行 cherry-pick/checkout/apply_patch。只在 `/home/kmzs/DSH/.stage3-bpf/` 下写入本报告和两份 hash 清单。
> 当前 WIP 分支：`stage3-bpf`，HEAD `eb99854408e841353a9918fb41d9e1c3d8beed12`（基于 `f90ec5738ea6`）。

## 1. 结论摘要

1. **仅在原 `w1-candidates.txt`/`w2-candidates.txt` 上继续 cherry-pick，不能完整启用 BPF_LSM。** 现有 W2 候选中已经包含 10 个 BPF_LSM 核心/修正提交（`2b8b714`、`ec87c13`、`0dd1804`、`5656f161`、`0bf1962`、`1d95ad86`、`348ad5d`、`6b3caab`、`b23cc6e`、`b898fb2`），但缺少 BPF_LSM 所依赖的整套 LSM hook/有序初始化/LSM blob 基础设施，以及 W1 的 `security_capable` 参数化前置。本报告补充：
   - W1 候选 3 个；
   - W2 候选 71 个（其中 10 个与 `w2-candidates.txt` 重叠，61 个为新增）；
   - W1→W2 间隙/侧支补丁 3 个（`cdb04bf58f0b`、`59fa169e96a8`、`06906ab78832`），用于让源基线的 LSM hook 集合与 Pzqqt 4.14.336 对齐。
2. **BPF_LSM 代码可以编译不等于可用。** 源实现里 `bpf_lsm_verify_prog()` 使用 `BTF_SET_START(bpf_lsm_hooks)` 和 `btf_vmlinux` 做 attach 校验；`CONFIG_DEBUG_INFO_BTF=n` 时 `BTF_SET` 为空、`btf_vmlinux` 为空，`bpf_check_attach_target()` 直接返回 `-EINVAL`，所有 BPF_LSM 程序都无法 attach。**要真正启用 BPF_LSM，必须额外开启 `CONFIG_DEBUG_INFO_BTF=y`**（并确认 pahole、`resolve_btfids` 工具链可用）。这与 `docs/stage3-plan.md` 当前“保持 `CONFIG_DEBUG_INFO_BTF=n`”的结论冲突，需要由 lead/user 决策。
3. **BPF_LSM 的 attach 依赖 BPF trampoline/fmod_ret/fexit。** 当前 4.14 arm64 树中：
   - 没有 arm64 的 `bpf_arch_text_poke()` 实现（`kernel/bpf/core.c` 只有返回 `-ENOTSUPP` 的 weak 版本）；
   - 没有架构选择 `HAVE_DYNAMIC_FTRACE_WITH_DIRECT_CALLS`，因此 `register_ftrace_direct()` 是返回 `-ENODEV` 的 stub；
   - phoenix 当前配置 `CONFIG_FUNCTION_TRACER` 未开启。
   因此，**即使导入全部 BPF_LSM 提交，arm64 上 BPF_LSM 的 attach 仍会失败**；需要另行补齐 arm64 的 BPF trampoline 支持（ftrace direct 或 `bpf_arch_text_poke`），或暂不启用 `CONFIG_BPF_LSM`。这是本报告最重要的运行时风险。
4. **有序 LSM 初始化会改变安全模块选择方式和默认行为。** 引入 `CONFIG_LSM` 后，未列入 `CONFIG_LSM` 的 LSM 会被禁用；如果构建配置里 `CONFIG_LSM` 没有 `selinux`，SELinux 将不再初始化。必须在 `phoenix_defconfig` 显式设置 `CONFIG_LSM`（建议 `"integrity,selinux,smack,bpf"`），并显式设置 `CONFIG_DEFAULT_SECURITY_SELINUX=y`。`security=` 仍然有效，并新增 `lsm=` 引导参数；`CONFIG_DEFAULT_SECURITY` 字符串被 `CONFIG_LSM` 取代。
5. **源 W1/W2 的 BPF_LSM 不是自足块。** 除原始候选外，还需要：
   - LSM hook ABI 前置（`hlist`、capable opts、proc attr lsm 参数、IPC/`file_open`/`task_kill` hook 签名、缺失 hook 等）；
   - LSM 有序初始化（`DEFINE_LSM`、`.lsm_info` section、`CONFIG_LSM`、`lsm=`、准备/初始化拆分）；
   - LSM blob 基础设施（credential/file/inode blob、SELinux/Smack 抽象），否则 inode local storage 的 `bpf_inode()` 偏移错误；
   - BPF_LSM 后续修正（`sleepable` 修正、验证器白名单、`BPF_LSM=n` 构建修正）。
6. **不需要整段导入 SELinux 更新。** 大量 SELinux 清理、审计、随机化布局、kernfs、anonymous inode、runtime disable 调整与 BPF_LSM 无关，已在第 7 节排除；AppArmor/TOMOYO 在 `phoenix_defconfig` 中未启用，也不需要导入其内部重构链（但需处理 LSM blob 提交中属于它们的 hunk）。
7. 本报告新增的 3 个 W1、71 个 W2、3 个间隙/侧支提交的作者均不含 `kmzs123`；本报告没有使用作者为 `kmzs123` 的提交。

## 2. 范围、当前分支状态和计数

### 2.1 源范围

- W1：`66beaaa3..1adbb9f8`，first-parent 非 merge，共 1662 个提交。
- W2：`f86aafff..9be6616473e5`，first-parent 非 merge，共 1062 个提交；已排除 `9be6616473e5`（OpenELA 4.14.357 merge）及其 OpenELA 侧支。
- W1→W2 间隙：`1adbb9f8..f86aafff`，first-parent 非 merge 共 62 个提交；其中与本任务有关的是第 20 个 `59fa169e96a8` 和第 21 个 `06906ab78832`（另 2 个 BPF 间隙修正在 `docs/stage3-plan.md` 2.1 节已列出）。
- 还检查了 W1 之前/W1 侧支进入源基线的 LSM hook 提交；本任务需要的是 `cdb04bf58f0b`（`lsm: new security_file_ioctl_compat() hook`，在源基线中已存在，非 W1 first-parent 提交）。
- 源基线 `f86aafff` 与 Pzqqt `f90ec5738ea6` 的 LSM hook 名称差异（只读脚本比较）只有两个：`cred_getsecid`、`file_ioctl_compat`。加上这两个 hook 后，Pzqqt 基线的 218 个 hook 与源基线 `f86aafff` 完全一致，这也是 `security: convert security hooks to use hlist` 和 `security: Refactor declaration of LSM hooks` 能按源顺序干净应用的前提。
- 进一步只读 diff 核对：`security/security.c`、`include/linux/lsm_hooks.h`、`include/linux/security.h` 在 `f90ec5738ea6..f86aafff` 之间的变化，正好由 W1 `ecee91f7`（capable opts）和 3.6 节的 2 个 hook 提交（外加 `06906ab` 的 binder inline stub）覆盖；没有发现其他隐藏的 LSM 接口差异。源基线另删除了 `CONFIG_SECURITY_PERF_EVENTS_RESTRICT`，这与 BPF_LSM 无关，本报告不导入，保留 Pzqqt 当前 `phoenix_defconfig` 中的该配置。

### 2.2 当前分支状态（2026-12-24 核对）

| 项目 | 状态 |
| --- | --- |
| 内核分支 | `stage3-bpf`，HEAD `eb99854408e8` |
| 已应用 | 20 个通用依赖、7 个 W1 前基线、6 个编译闭环前置、W1 候选前 230/958（当前 W1 候选第 230 个源位置为 W1 first-parent 第 285 个提交） |
| W2 | 尚未开始 |
| 本报告 W1/W2/间隙候选 | 当前分支中均未找到 `cherry picked from commit <hash>` 记录；都尚未应用 |
| 内核工作树 | 分析前后 `git status --porcelain` 为空，HEAD 未变；未做 checkout/cherry-pick/apply_patch |
| 作者过滤 | 本报告列出的 3+70+3 个提交均无 `kmzs123` 作者 |

### 2.3 输出清单

- `optional-bpf-lsm-w1.txt`：3 行，按 W1 源 first-parent 顺序。
- `optional-bpf-lsm-w2.txt`：71 行，按 W2 源 first-parent 顺序（含 10 个已在 `w2-candidates.txt` 的提交和 1 个 CAP_PERFMON 通用编译依赖）。
- 间隙/侧支的 3 个提交不在 W1/W2 区间，列在本报告 4.4 节，不写入上述两个“W1/W2”文件。

## 3. 完整候选清单（按源顺序、分组）

分类说明：

- **ABI/补丁前提**：为让后续 LSM refactor/BPF_LSM 提交按源上下文应用、并让 hook 签名与 `lsm_hook_defs.h` 一致所必需的 hook/参数/调用点变更；其中部分是 4.18–2023 的 LSM/security 回移，单独看不属于“5.10 BPF_LSM”，但源 BPF_LSM 回移依赖它。
- **核心编译必需**：`CONFIG_BPF_LSM=y` 编译所必需的 BPF_LSM 核心/初始化/syscall 接口。
- **核心功能必需**：BPF_LSM 运行/安全语义正确所必需（attach、verifier、sleepable、local storage 等）。
- **LSM 基础设施**：`DEFINE_LSM`/`CONFIG_LSM`/生命周期/blob 管理；由上面的核心提交直接依赖。
- **配置/默认行为**：影响 LSM 选择、默认列表、Kconfig。
- **通用编译依赖**：不是 BPF_LSM 专属，但已出现在原 W2 候选中的 BPF 提交缺少它就无法编译。

### 3.1 W1 候选（3 个，源顺序）

| # | W1 源位置 | 提交 | 作者 | 分类 | 说明 |
| --- | --- | --- | --- | --- | --- |
| 1 | 881 | `26a8af8fcd9afca9d84d99a2462f240bfeca42c1` | Tim Zimmermann | ABI/补丁前提 | `security: Fully revert ANDROID_PARANOID_NETWORK changes`。去掉 Pzqqt 4.14 中 Android 的 `__cap_capable`/`cap_capable` 包装层，使 W1 的 `security_capable` 参数化提交可以按源上下文应用。`phoenix_defconfig` 当前未启用 `CONFIG_ANDROID_PARANOID_NETWORK`，因此运行时基本无行为变化；若以后启用该配置，本提交会移除其网络能力旁路。 |
| 2 | 882 | `65bb7b8765047f385a10818f50b003b7d2955f0d` | Casey Schaufler | LSM 基础设施 | `UPSTREAM: Smack: Privilege check on key operations`。Pzqqt 基线没有 `smack_privileged_cred()`；W2 的 Smack cred blob 抽象和 `aa4f9c8` 依赖它。Smack 在 `phoenix_defconfig` 中是 `CONFIG_SECURITY_SMACK=y`，所以必须补。 |
| 3 | 884 | `ecee91f7d3151528546f907e998fd5cc7f244d80` | Micah Morton | ABI/补丁前提 | `BACKPORT: LSM: generalize flag passing to security_capable`。`capable` hook 参数从 `int audit` 变为 `unsigned int opts`，与 5.10 `lsm_hook_defs.h` 一致；同时是所有后续 `security_capable` 调用者和 LSM refactor 的前提。 |

> 插入方式：W1 候选当前只应用到源位置 285；这 3 个提交在源位置 881–884，必须按 W1 源顺序插入 W1 余下候选流，不能追加到 W1 末尾，也不能跳过 W1 直接进 W2。`26a8af8` 必须在 `ecee91f7` 之前；`65bb7b8` 在 W2 的 Smack 提交之前即可。
>
> 排除的 W1 相关提交：`c446d53b0e81`（AppArmor prlimit 修复，AppArmor 未启用、与 BPF_LSM 无关）、`2db9d65c6b11`（ptrace PF_SUPERPRIV，非必需）、`26a8af8` 之外的 `ANDROID_PARANOID_NETWORK` 相关变更不在本任务范围。

### 3.2 W2 候选：LSM hook ABI 与 hlist 前置（16 个）

这些提交都在源 W2 first-parent 中，位于 `2b8b714`/`0b62026` 之前或紧邻其前，负责把 Pzqqt 4.14.336 的 LSM hook 声明、签名和 hook 列表改到源基线状态。

| # | W2 源位置 | 提交 | 作者 | 分类 | 原候选状态 | 说明 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 63 | `281e0d0c8b31a8babc2dc312101f90f8fc3a0567` | Sargun Dhillon | ABI/编译必需 | 新增 | `security: convert security hooks to use hlist`。把 `security_hook_heads`/`security_hook_list` 从 `list_head` 改为 `hlist_*`；`lsm_hook_defs.h` 生成的 heads 和 `0b62026` 的 `hlist_for_each_entry` 都依赖它。 |
| 2 | 64 | `c7f710e20f2a981e754942668ff5bfb2dfa9c264` | Matthew Garrett | ABI/补丁前提 | 新增 | `security: Add a "locked down" LSM hook`。向 hook 集合增加 `locked_down` 与 `enum lockdown_reason`；不导入 lockdown LSM 实现（`f535cd2`）也可以，hook 默认返回 0。 |
| 3 | 65 | `091171be06ee4a068b31fcb4e0dd7e6feed4e58a` | Kees Cook | LSM 基础设施 | 新增 | `vmlinux.lds.h: Avoid copy/paste of security_init section`。是后续 `.lsm_info` section 改名/移动的前提。 |
| 4 | 292 | `6796e337224c5f91cc20ccc543e4e7d74c001afe` | Alexey Dobriyan | ABI/补丁前提 | 新增 | `proc: save 2 atomic ops on write to "/proc/*/attr/*"`。`96b2311` 的 `proc_pid_attr_write` hunk 依赖其上下文（`int rv`、`security_setprocattr` 调用点）。 |
| 5 | 293 | `96b2311329198be73d9afc0de7013933f7b5674a` | Casey Schaufler | ABI/补丁前提 | 新增 | `procfs: add smack subdir to attrs`。把 `security_getprocattr()/security_setprocattr()` 增加 `lsm` 参数；`0b62026` 的 `security.c` hunk 依赖该签名。 |
| 6 | 294 | `a2dce546eecf91c0b7075169c25748fcd309871c` | Mimi Zohar | ABI/补丁前提 | 新增 | `security: define new LSM hook named security_kernel_load_data`。补齐 `kernel_load_data` hook，使 `lsm_hook_defs.h` 与源基线一致。 |
| 7 | 295 | `2716e2973cf2e6e8664605802c461f70ab1f0115` | David Herrmann | ABI/补丁前提 | 新增 | `security: add hook for socketpair()`。补齐 `socket_socketpair` hook。 |
| 8 | 296 | `beb60bae221af18e40208a07bb2d39358faf1595` | Richard Haines | ABI/补丁前提 | 新增 | `security: Add support for SCTP security hooks`。补齐 `sctp_assoc_request`/`sctp_bind_connect`/`sctp_sk_clone`。 |
| 9 | 297 | `88b4550bd37e7adbc1c52426135643037f9708c6` | Stephen Smalley | ABI/补丁前提 | 新增 | `usb, signal, security: only pass the cred, not the secid, to kill_pid_info_as_cred and security_task_kill`。把 `task_kill` hook 参数改为 `const struct cred *cred`，同时改 `kernel/signal.c`、`drivers/usb/core/devio.c`、SELinux/Smack/AppArmor。 |
| 10 | 298 | `5afc21a0a59824dfd1a97743966de253504b0a1e` | Lokesh Gidra | ABI/补丁前提 | 新增 | `security: add inode_init_security_anon() LSM hook`。补齐匿名 inode hook；不需要一并导入 SELinux anonymous inode 实现 `b171f79`（除非以后要完整匿名 inode 语义）。 |
| 11 | 299 | `a40075441353ddae23e06d6ee5d7b455f34ed802` | Eric W. Biederman | ABI/补丁前提 | 新增 | `sem/security: Pass kern_ipc_perm not sem_array into the sem security hooks`。IPC hook 参数改为 `kern_ipc_perm`（sem 部分）。 |
| 12 | 300 | `0b5b1cb6924134e565bf0b6df2c7852be899af7b` | Al Viro | ABI/补丁前提 | 新增 | `get rid of cred argument of vfs_open() and do_dentry_open()`。是 `file_open` hook 去掉 cred 参数的 VFS 侧前置。 |
| 13 | 301 | `7f6c862052b4e84cfd9bb69a18df481ea14f315c` | Al Viro | ABI/补丁前提 | 新增 | `security_file_open(): lose cred argument`。 |
| 14 | 302 | `3f632b3fd2f33a37a4ab3b0a248138b15de99683` | Al Viro | ABI/补丁前提 | 新增 | `->file_open(): lose cred argument`。修改 AppArmor/SELinux/Smack/TOMOYO 的 `file_open` hook 实现。 |
| 15 | 303 | `77fabb4deeb81cbc993fcf048c58ce25fc3289e8` | Eric W. Biederman | ABI/补丁前提 | 新增 | `msg/security: Pass kern_ipc_perm not msg_queue into the msg_queue security hooks`。IPC hook 参数改为 `kern_ipc_perm`（msg 部分）。 |
| 16 | 304 | `4b86aa2fe6234eff3054f81d8ac4f187c696a7b8` | Eric W. Biederman | ABI/补丁前提 | 新增 | `shm/security: Pass kern_ipc_perm not shmid_kernel into the shm security hooks`。IPC hook 参数改为 `kern_ipc_perm`（shm 部分）。 |

### 3.3 W2 候选：BPF_LSM 核心与后续修正（13 个）

| # | W2 源位置 | 提交 | 作者 | 分类 | 原候选状态 | 说明 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 291 | `2b8b7140255508810776eed6767535313ab8a7ec` | KP Singh | 核心编译必需 | `w2-candidates` 已有 | `bpf: Introduce BPF_PROG_TYPE_LSM`。增加 `BPF_PROG_TYPE_LSM`/`BPF_LSM_MAC`、`init/Kconfig` 的 `CONFIG_BPF_LSM`（depends on `BPF_SYSCALL`/`SECURITY`/`BPF_JIT`）、`kernel/bpf/Makefile`、`kernel/bpf/bpf_lsm.c`，并把 `tracing_func_proto` 导出为 `bpf_tracing_func_proto`。 |
| 2 | 305 | `0b62026c9508251e88650ea74fda78f02ce2a3b5` | KP Singh | 核心编译必需 | 新增 | `security: Refactor declaration of LSM hooks`。新增 `include/linux/lsm_hook_defs.h`，让 `security_hook_heads`/`union security_list_options`/`security/security.c` 的默认返回值由 `LSM_HOOK()` 生成；是 BPF_LSM nop hook 生成和 attach 的基础。 |
| 3 | 306 | `ec87c136cc995f4244e672c4ab9e363bee5def7b` | KP Singh | 核心编译必需 | `w2-candidates` 已有 | `bpf: lsm: Provide attachment points for BPF LSM programs`。新增 `include/linux/bpf_lsm.h`，为每个 LSM hook 生成 `bpf_lsm_<name>` nop 函数声明/定义。 |
| 4 | 307 | `0dd18046a17b8d91f8ba9ec3d390bd0526d1ae8c` | KP Singh | 核心编译/功能必需 | `w2-candidates` 已有 | `bpf: lsm: Implement attach, detach and execution`。实现 `bpf_lsm_verify_prog()`、GPL 许可检查、`BPF_LSM_MAC` 的 fmod_ret/fexit trampoline 选择、`bpf_raw_tracepoint_open()`/`bpf_tracing_prog_attach()`、`btf_ctx_access()`/`check_attach_btf_id()`/`check_return_code()` 的 LSM 分支。 |
| 5 | 309 | `5656f16149e9a6df41c21d678b667000abee50ff` | KP Singh | 核心功能必需 | `w2-candidates` 已有 | `bpf: btf: Fix arg verification in btf_ctx_access()`。修复 `BPF_LSM_MAC`/`BPF_MODIFY_RETURN` 参数边界校验；与 `0dd1804` 配套。 |
| 6 | 389 | `fef3111763df47d51dec5559e73e04ba9b4e4302` | Alexey Budankov | 通用编译依赖 | 新增 | `capabilities: Introduce CAP_PERFMON to kernel and user space`。**不是 BPF_LSM 专属**，但原 `w2-candidates` 已包含 `4970335`（CAP_BPF）和 `fa9fa82`（Implement CAP_BPF），它们使用 `perfmon_capable()`；缺少本提交会导致 W2 BPF 核心编译失败。 |
| 7 | 426 | `0bf1962c45d9531b025b311ba4923fb755acc967` | Jiri Olsa | 核心功能必需 | `w2-candidates` 已有 | `bpf: Use tracing helpers for lsm programs`。LSM 程序改用 `tracing_prog_func_proto()`，这样 `bpf_get_stack`/perf event output 等 tracing helper 对 LSM 可用。 |
| 8 | 655 | `8710b8631406780a20e9e0263be4cb0c4c6f829d` | KP Singh | 核心初始化必需 | 新增 | `bpf: lsm: Initialize the BPF LSM hooks`。新增 `security/bpf/hooks.c`、`security/bpf/Makefile`、`security/Makefile` 接入，用 `lsm_hook_defs.h` 注册全部 `bpf_lsm_*` hook；并把 `CONFIG_LSM` 默认加入 `bpf`。依赖 3.4 节的有序初始化设施。 |
| 9 | 656 | `1d95ad86b251e63aeb8196c8f7ca48106e0da1e1` | KP Singh | 核心功能必需 | `w2-candidates` 已有 | `bpf: Implement bpf_local_storage for inodes`。新增 `kernel/bpf/bpf_inode_storage.c`、inode local storage helper、`bpf_storage_blob`、`struct lsm_blob_sizes` 和 `.blobs` 支持；把 `bpf_inode_storage_free` 挂到 `inode_free_security` hook。**需要 3.5 节 blob 基础设施才能真正使用**。 |
| 10 | 657 | `348ad5dea32d9f2d5c177a203ab198229d1ed02e` | KP Singh | 核心功能必需 | `w2-candidates` 已有 | `bpf: Allow local storage to be used from LSM programs`。在 `bpf_lsm_func_proto()` 中开放 `sk_storage`/`inode_storage` helper，并更新 helper 的 BTF/参数类型。 |
| 11 | 683 | `6b3caab130645d614dd954a01f6b3350f3897d4f` | Alexei Starovoitov | 构建修正 | `w2-candidates` 已有 | `bpf: Fix build without BPF_LSM.`。在 `CONFIG_BPF_LSM=n` 时给 BTF_ID 集合补 unused ID，避免 `resolve_btfids` 处理空集合失败；启用 BPF_LSM 时也应保留。 |
| 12 | 684 | `b23cc6e093633d13a64a5fe00ba3883e5bb2cace` | Alexei Starovoitov | 核心功能/安全修正 | `w2-candidates` 已有 | `bpf: Remove bpf_lsm_file_mprotect from sleepable list.`。把 `bpf_lsm_file_mprotect` 从 sleepable 名单移除，并在 `__bpf_prog_enter_sleepable()` 增加 `might_fault()` 检查；与 sleepable BPF_LSM 程序正确性相关。 |
| 13 | 819 | `b898fb2ac0ba65154e85596c1625677165b99b6e` | KP Singh | 核心安全修正 | `w2-candidates` 已有 | `bpf: Update verification logic for LSM programs`。用 `BTF_SET` 校验 attach 目标必须是真正的 LSM hook，修复只检查 `bpf_lsm_` 前缀导致可 attach 到 `bpf_lsm_verify_prog` 等的漏洞；依赖 `caa86ab` 的 `BTF_SET_START/END`（已在 w2-candidates）。 |

### 3.4 W2 候选：有序 LSM 初始化、`DEFINE_LSM`、`CONFIG_LSM` 与默认行为（31 个）

这些提交把 Pzqqt 4.14 的 `security_initcall()` 习惯改造成 5.x 的 `DEFINE_LSM()` + `struct lsm_info` + `.lsm_info.init` section + `CONFIG_LSM` 有序初始化。`8710b86` 需要该基础设施；3.5 节的 blob 管理需要其中的 `prepare_lsm()` 和 exclusive 选择逻辑。

| # | W2 源位置 | 提交 | 作者 | 分类 | 说明 |
| --- | --- | --- | --- | --- | --- |
| 1 | 632 | `ff9d57c32fd7873a52cdc454f8d3eb384298a71a` | Steven Rostedt | 补丁前提 | `init, tracing: Add initcall trace events`；为 `24b4459`/`f5196ca` 的 trace 宏提供定义。 |
| 2 | 633 | `63a37d8e809c7ed39e2e1f5e8309360f5bd5b7e8` | Rishabh Bhatnagar | 补丁前提 | `tracing: initcall: Ordered comparison of function pointers`；initcall trace 的修正。 |
| 3 | 634 | `24b445944c1c22b3229754ca644ee2e0ce6d9914` | Abderrahmane Benbachir | 补丁前提 | `init, tracing: instrument security and console initcall trace events`；给 `security.c` 增加 trace 调用，是 `f5196ca`/`9e56c1b` 的上下文前提。 |
| 4 | 638 | `f5196ca49754d8b6d94495029b024c2a47155179` | Ard Biesheuvel | ABI/补丁前提 | `init: allow initcall tables to be emitted using relative references`；引入 `initcall_entry_t`/`initcall_from_entry()`，`9e56c1b` 的 `security.c` hunk 依赖。 |
| 5 | 639 | `9e56c1bf70b434426403e3698c93bd2b844969fe` | Kees Cook | LSM 基础设施 | `LSM: Rename .security_initcall section to .lsm_info`；把 initcall section 改为 `.lsm_info.init`。 |
| 6 | 640 | `c54e344bd2a74f8123b93667a83947dd8e4d5402` | Kees Cook | 补丁前提 | `LSM: Remove initcall tracing`；移除 LSM init 的 initcall trace，使 `48128b4`/`a26dfb7` 的上下文与源一致。 |
| 7 | 641 | `bfa6798ee46806c2deff362769289b2b1b06bb3c` | Kees Cook | LSM 基础设施 | `vmlinux.lds.h: Move LSM_TABLE into INIT_DATA`；调整链接脚本中的 LSM 表位置。 |
| 8 | 642 | `48128b4c64ca65abaee83c06c07c0f61dbaa5574` | Kees Cook | LSM 基础设施 | `LSM: Convert from initcall to struct lsm_info`；新增 `struct lsm_info` 与 `__start_lsm_info/__end_lsm_info`，把 `do_security_initcalls()` 改为 `major_lsm_init()`。 |
| 9 | 643 | `a26dfb7a04dac1fe3867e9962f957df960a65654` | Kees Cook | LSM 基础设施 | `LSM: Convert security_initcall() into DEFINE_LSM()`；把 AppArmor/Integrity/SELinux/Smack/TOMOYO 转成 `DEFINE_LSM()`。 |
| 10 | 644 | `4bebff614fa6bfbdf76f96fe442815a6a3445a58` | Kees Cook | LSM 基础设施 | `LSM: Record LSM name in struct lsm_info`；`8710b86` 中 `.name = "bpf"` 需要该字段。 |
| 11 | 645 | `1ab48c570bbc3b4008289c631478ecd204f88e42` | Kees Cook | LSM 基础设施 | `LSM: Provide init debugging infrastructure`；新增 `init_debug()`，后续 ordered/blob 代码使用。 |
| 12 | 646 | `cc46d2af06794109c8c37228e27151c4bc15b4da` | Kees Cook | 补丁前提/LSM 基础设施 | `LSM: Don't ignore initialization failures`；给 `major_lsm_init()` 增加失败 `WARN`；`14382c1` 的 `major_lsm_init()` hunk 以上述 `int ret`/`WARN` 为上下文，**不能省略**。 |
| 13 | 649 | `14382c1b9b07c26703947633feaac050ebfb6755` | Kees Cook | LSM 基础设施 | `LSM: Provide separate ordered initialization`；将 legacy major LSM 与 ordered LSM 分开。 |
| 14 | 650 | `b1a61074d368a0bb968b8bf246d86add735d19c8` | Kees Cook | LSM 基础设施 | `LSM: Introduce LSM_FLAG_LEGACY_MAJOR`；各 legacy major LSM 的 flags 基础。 |
| 15 | 651 | `3fe1a6c07496f094c5a5ea1f4ca12e98b2a56a9e` | Kees Cook | LSM 基础设施 | `LSM: Plumb visibility into optional "enabled" state`；给 `lsm_info` 增加 `enabled` 指针，AppArmor/SELinux 使用。 |
| 16 | 652 | `eaf224526986abef6c41bb76726607a16673dabe` | Kees Cook | LSM 基础设施 | `LSM: Lift LSM selection out of individual LSMs`；移除 `security_module_enable()`，改由 ordered list 决定是否初始化。 |
| 17 | 653 | `695a57c126ca699c0877b3adb97738cf0e3c9df7` | Kees Cook | LSM 基础设施 | `LSM: Build ordered list of LSMs to initialize`；引入 `ordered_lsms` 和 `ordered_lsm_parse()`。 |
| 18 | 654 | `3af5e17ef1d7ddc43767cc2dfe745e477849f84a` | Kees Cook | 配置/基础设施 | `LSM: Introduce CONFIG_LSM`；新增 `CONFIG_LSM` 字符串，源默认值为 `"integrity"`，随后 `8710b86` 改为 `"integrity,bpf"`。 |
| 19 | 964 | `dfa6313c5d96a6845a8a84df21d5c8c9fe2ce71e` | Kees Cook | LSM 基础设施 | `LSM: Introduce "lsm=" for boottime LSM selection`；新增 `lsm=` 引导参数。 |
| 20 | 965 | `9dea89879c97cfe71bcadab54fb784574aaa1410` | Kees Cook | LSM 基础设施 | `LSM: Prepare for reorganizing "security=" logic`。 |
| 21 | 966 | `6335c948c2b11f7cac55dbcb86783cf9ff4ac87a` | Kees Cook | LSM 基础设施 | `LSM: Refactor "security=" in terms of enable/disable`。 |
| 22 | 967 | `d62f9b30958cfe65244130b10efe6a952f0d63ed` | Kees Cook | LSM 基础设施 | `LSM: Tie enabling logic to presence in ordered list`。 |
| 23 | 968 | `bcba0294fd35fc8375961b9cdb800dd6d795485d` | Kees Cook | LSM 基础设施 | `LSM: Separate idea of "major" LSM from "exclusive" LSM`；`exclusive` 逻辑是 `prepare_lsm()`/blob 准备的前提。 |
| 24 | 969 | `cf2b87c2f65a59d1eba4e80f44c5f4e561cc750f` | Kees Cook | 配置/默认行为 | `apparmor: Remove SECURITY_APPARMOR_BOOTPARAM_VALUE`；删除已由 `CONFIG_LSM` 取代的旧配置符号。AppArmor 未启用，无运行时影响。 |
| 25 | 970 | `a388f9c8cbdf4e1013f9a500995b30a65ae86d5a` | Kees Cook | 配置/默认行为 | `selinux: Remove SECURITY_SELINUX_BOOTPARAM_VALUE`；`selinux_enabled` 默认 1，`selinux=0/1`/`security=selinux` 仍可用。 |
| 26 | 971 | `e4570f233e485f5130a1957bdc5cbc7f8c8e901c` | Casey Schaufler | LSM 基础设施 | `LSM: Add all exclusive LSMs to ordered initialization`；**关键行为变化**：取消 `major_lsm_init()`，不在 `CONFIG_LSM` 中的 exclusive LSM 会被禁用。 |
| 27 | 972 | `269698b564b5d185e4ffca5f6626e3a4c8bdd082` | Kees Cook | LSM 基础设施 | `LSM: Split LSM preparation from initialization`；新增 `prepare_lsm()`，3.5 节 blob 分配代码依赖它。 |
| 28 | 973 | `18f1f480060f4d2b40e8f167b83ec1ebdc3a3610` | Kees Cook | LSM 基础设施 | `LoadPin: Initialize as ordered LSM`；移除 `security_init()` 对 `loadpin_add_hooks()` 的直接调用，并把旧 `DEFAULT_SECURITY` choice 从 Kconfig 移除。 |
| 29 | 974 | `ccbdc171fa43ac7115878ac4b49d0b5af8e36f1e` | Kees Cook | LSM 基础设施 | `Yama: Initialize as ordered LSM`；同 `LoadPin`。`phoenix_defconfig` 当前未启用 Yama/LoadPin。 |
| 30 | 976 | `2997321fa00606e86c46af5d42683cba4e3499e6` | Kees Cook | LSM 基础设施 | `LSM: Introduce enum lsm_order`；新增 `LSM_ORDER_FIRST/MUTABLE`，是源基线 `ordered_lsm_parse()`/`lsm_info` 的字段前提。 |
| 31 | 978 | `f584c47da6cb8f45f0823ceb1ca48e27f59b782a` | Kees Cook | 配置/默认行为 | `LSM: Revive CONFIG_DEFAULT_SECURITY_* for "make oldconfig"`；恢复 `DEFAULT_SECURITY_{SELINUX,SMACK,TOMOYO,APPARMOR,DAC}` choice，并生成 `CONFIG_LSM` 默认值（含 `selinux`、`smack`、`bpf`）。**如果此提交的 Kconfig 默认值不生效，`CONFIG_LSM` 会停留在 `"integrity,bpf"`，从而禁掉 SELinux/Smack。** |

> 说明：本表有意排除了源序列中的 `9d74a78`（仅打印信息）、`661d151`（module.h 清理）、`447b99d`（SELinux superblock 初始化扩展）、`80cba75`（SafeSetID 新 LSM）、`6176d27`（Kconfig 帮助文本）、`f535cd2`（lockdown LSM）。它们不是 BPF_LSM 编译/功能必需；如果 lead 希望完全复现源序列，可另行评估，但会增加无关模块/行为变化。
> 注意：`f584c47` 在源顺序中位于 `18f1f48` 之后；本报告保留 `18f1f48`/`ccbdc17` 是为了让 Kconfig choice 的移除/恢复按源路径发生。若跳过 `18f1f48`，则 `f584c47` 需要手工去掉重复的 choice 块，只保留 `CONFIG_LSM` 的 default 行。

### 3.5 W2 候选：LSM blob 管理 + SELinux/Smack 抽象（11 个）

为让 `1d95ad86` 的 inode local storage 以及 `bpf_inode()` 的 `inode->i_security + bpf_lsm_blob_sizes.lbs_inode` 偏移正确，需要把 cred/file/inode blob 的分配和释放上移到 `security/security.c`，并让 `CONFIG_SECURITY_SELINUX=y`、`CONFIG_SECURITY_SMACK=y` 的代码通过 accessor 访问 blob。Smack 抽象提交还依赖 W1 的 `65bb7b8` 引入 `smack_privileged_cred()`。

| # | W2 源位置 | 提交 | 作者 | 分类 | 说明 |
| --- | --- | --- | --- | --- | --- |
| 1 | 1016 | `8475ff34eba596845704f836f61e3c65416033fe` | Casey Schaufler | LSM blob 前置 | `SELinux: Remove cred security blob poisoning`；删除 SELinux 对 `cred->security` 的投毒，以及 `creds_are_invalid()` 中的 SELinux 检查块，避免复合 cred blob 被误判。 |
| 2 | 1017 | `4ce78beed55fec3b5c637c2bbfeb1e26fc45769e` | Casey Schaufler | SELinux 抽象 | `SELinux: Abstract use of cred security blob`；新增 `selinux_cred()`，为后续 offset 做准备。 |
| 3 | 1018 | `aa4f9c8cc1b51205f439f2e450e257871e5a9310` | Casey Schaufler | Smack/补丁前提 | `Smack: ptrace capability use fixes`；使用 `smack_privileged_cred()`，也是 `b503c23` 的上下文前提。 |
| 4 | 1019 | `b503c23190541a9ec322463b684120d50dcc8ae0` | Casey Schaufler | Smack 抽象 | `Smack: Abstract use of cred security blob`；新增 `smack_blob_sizes`/`smack_cred()`。 |
| 5 | 1021 | `337c5fc650cdc7880d13ed699bffc5d78a9c75ba` | Casey Schaufler | LSM blob 基础设施 | `Infrastructure management of the cred security blob`；引入 `blob_sizes`/`lsm_set_blob_sizes()`/`lsm_cred_alloc()`/`lsm_early_cred()`，以及 SELinux/Smack 的 cred blob offset。**含 AppArmor/TOMOYO hunk；二者未启用，建议只保留 SELinux/Smack/security.c 部分，丢弃 AppArmor/TOMOYO hunk，否则会与 Pzqqt 的旧 AppArmor 结构冲突。** |
| 6 | 1022 | `80bf1a2a39f0f94ee77bdfe10b9f0817a66fcdf9` | Casey Schaufler | SELinux 抽象 | `SELinux: Abstract use of file security blob`；新增 `selinux_file()`。 |
| 7 | 1023 | `110076b2bdabd9371ff5bdb188eacab881826567` | Casey Schaufler | Smack 抽象 | `Smack: Abstract use of file security blob`；新增 `smack_file()`。 |
| 8 | 1024 | `53f4e74c27c97dfddaa66f085175b2a6189eb8a4` | Casey Schaufler | LSM blob 基础设施 | `LSM: Infrastructure management of the file security`；`lsm_file_cache`/`lsm_file_alloc()`，file blob 改为复合分配。 |
| 9 | 1025 | `93bc77ce5c13f84275595b39ce4e633f84c0a2e9` | Casey Schaufler | SELinux 抽象 | `SELinux: Abstract use of inode security blob`；新增 `selinux_inode()`。 |
| 10 | 1026 | `feabd2c504f49aacad1cd22bd019b424d5147850` | Casey Schaufler | Smack 抽象 | `Smack: Abstract use of inode security blob`；新增 `smack_inode()`。 |
| 11 | 1027 | `dcb50344dee0496214b5310c9b3b375110e44073` | Casey Schaufler | LSM blob 基础设施 | `LSM: Infrastructure management of the inode security`；`lsm_inode_cache`/`lsm_inode_alloc()` 与 `inode_free_by_rcu()` 的 RCU 释放，设置 SELinux/Smack `.lbs_inode`，`security_inode_free()` 最后通过 RCU 释放复合 blob。**这是 `bpf_inode()` 偏移正确和 inode local storage 不越界的关键。** |

> **不建议导入的相邻提交**：`40e3865`（AppArmor cred blob 抽象）及其 `eac6d2d/30bc1b3/e6868b3/75a9620/65b5d65/4898fa6` 等 AppArmor 内部重构；`ccfe97a`（TOMOYO cred 抽象）；`a34df382`（SELinux 冗余分配清理）；`55f9fb7`（SELinux IPC 抽象）；`1c7882b`（SELinux kernfs hook）；`c062819`（residual `current_security()`，在 SELinux 为唯一 cred blob 使用者时非必需）；`e8b1fa7`（task blob）；`a438e5f`/`baf9d25`（Smack IPC / IPC blob）；`a628166`（SELinux runtime disable 重排）；`9c`、`7e7` 等 SELinux 清理。**AppArmor/TOMOYO 在 `phoenix_defconfig` 中未启用，若完整 cherry-pick 3.5 节前几个提交，需要手工丢掉或适配它们在这两个目录中的 hunk。**
> 如果 lead 决定不导入 inode local storage（即只做 BPF_LSM 基本 attach），3.5 节 blob 基础设施可以推迟；但若启用 `CONFIG_BPF_LSM=y` 且保留 `1d95ad86`，**必须**导入 3.5 节，否则 `bpf_inode()` 会用 `sizeof(struct bpf_storage_blob)` 当作 offset，存在内存破坏风险。

### 3.6 W1→W2 间隙/W1 侧支补丁（3 个，不写入 w1/w2 清单文件）

| 源位置 | 提交 | 作者 | 原候选状态 | 说明 |
| --- | --- | --- | --- | --- |
| W1 侧支（源基线已有，非 W1 first-parent） | `cdb04bf58f0b42afc09c9a9ba1f22e19b432a345` | Alfred Piccioni | 新增 | `lsm: new security_file_ioctl_compat() hook`。增加 `file_ioctl_compat` hook、`security_file_ioctl_compat()` 及 SELinux/Smack/TOMOYO 实现，并修改 `fs/compat_ioctl.c`。该 hook 出现在 `0b62026` 的 `lsm_hook_defs.h` 中；不补它，`281e0d0`/`0b62026` 的 hook 列表 hunk 会与 Pzqqt 基线不一致。 |
| W1→W2 间隙第 20 个 | `59fa169e96a8a8688871ca75ddbdd05852ca8ab0` | Matthew Garrett | 新增 | `security: Add a cred_getsecid hook`。增加 `cred_getsecid` hook、wrapper 和 SELinux/Smack 实现；该 hook 同样出现在 `0b62026` 的 `lsm_hook_defs.h` 中。 |
| W1→W2 间隙第 21 个 | `06906ab788325cf3fbc157632729cbb34f95340c` | Todd Kjos | 新增 | `binder: use cred instead of task for getsecid`。让 binder 使用 `security_cred_getsecid(proc->cred)`，并补 `!CONFIG_SECURITY` 的 `security_cred_getsecid()` inline stub；与 `59fa169e` 配套。若不导入，binder 仍走 `security_task_getsecid`，`cred_getsecid` hook 将成为无调用者的“死 hook”。 |

> **推荐顺序**：在 W2 的 `281e0d0`（hlist 转换）之前先应用这 3 个提交（`cdb04` → `59fa` → `06906`）。它们使用的 hook 声明仍是 `list_head` 风格，必须在 `281e0d0` 把 `security_hook_heads` 改为 `hlist_head` 之前应用；之后 `281e0d0`、`0b62026` 才能与源基线 hook 集合一致。
> 如果不想导入这 3 个，替代方案是手工从 `281e0d0` 和 `0b62026` 的 `lsm_hook_defs.h` 中删去 `file_ioctl_compat`、`cred_getsecid` 两行，并在 `security/security.c`/`security.h` 中不生成对应 wrapper；这会使本次 BPF_LSM 少两个可 attach hook，但编译可行。**推荐导入这 3 个，保持与源基线一致。**

## 4. 依赖链说明（从底向上）

1. **capability flags（W1）**：`ecee91f7` 依赖 `26a8af8` 去掉 `__cap_capable` 包装；它提供 `security_capable(..., unsigned int opts)` 和 `CAP_OPT_*`，是 `lsm_hook_defs.h` 中 `capable` hook 签名及 W2 CAP_BPF/CAP_PERFMON 链的底层前提。
2. **Smack helper（W1）**：`65bb7b8` 提供 `smack_privileged_cred()`；W2 Smack 的 `aa4f9c8`/`b503c23` 依赖。
3. **源基线 hook 集合（间隙/侧支）**：`cdb04`/`59fa`/`06906` 补上 `file_ioctl_compat`/`cred_getsecid`，使 Pzqqt 的 218 个 hook 与源 `f86aafff` 完全一致。
4. **hlist + hook 声明（W2 63–65、292–304）**：`281e0d0` 把 hook heads 改为 `hlist_head`；`c7f710e`、`091171be` 以及 `6796e337`–`4b86aa2fe` 补齐 `locked_down`/`kernel_load_data`/`socket_socketpair`/SCTP/`task_kill`/`inode_init_security_anon`/IPC/`file_open` hook 签名。
5. **LSM refactor（W2 305）**：`0b62026` 生成 `lsm_hook_defs.h`，把 `union security_list_options`/`security_hook_heads`/`security.c` 的默认返回值统一到 `LSM_HOOK` 宏。
6. **BPF_LSM 类型/attachment（W2 291、306–307、309、426）**：`2b8b714` 引入 `BPF_PROG_TYPE_LSM`；`ec87c13` 声明 nop hook；`0dd1804` 实现 attach/detach/execution；`5656f161` 修复 BTF 参数校验；`0bf1962` 开放 tracing helpers。
7. **有序 LSM 初始化（W2 632–655、964–978）**：`DEFINE_LSM`/`lsm_info`/`CONFIG_LSM`/`lsm=`/`prepare_lsm()`；`8710b86` 注册 BPF LSM hook；`1d95ad86`/`348ad5d` 增加 inode local storage。
8. **LSM blob 管理（W2 1016–1027）**：cred/file/inode 复合 blob、SELinux/Smack accessor；`bpf_lsm_blob_sizes.lbs_inode` 在 `prepare_lsm()` 中被设成偏移，inode 生命周期由 `security_inode_alloc/free()` 管理，`bpf_inode_storage_free()` 作为 `inode_free_security` hook 运行。
9. **BPF_LSM 修正**：`b23cc6e`（sleepable）、`b898fb2`（BTF_SET 白名单）、`6b3caab`（disable 构建）与上述链共同工作。

## 5. 配置要求与默认 LSM/安全行为变化

### 5.1 必需/建议配置项

| 配置 | 当前 `phoenix_defconfig`/stage3 .config | 说明 |
| --- | --- | --- |
| `CONFIG_BPF_SYSCALL=y` | 已有 | `CONFIG_BPF_LSM` 依赖；现有。 |
| `CONFIG_BPF_JIT=y` | 已有 | `CONFIG_BPF_LSM` 依赖；现有。 |
| `CONFIG_BPF_JIT_ALWAYS_ON=y` | 已有 | BPF trampoline/always-JIT 路径需要；现有。 |
| `CONFIG_SECURITY=y` | 已有 | `CONFIG_BPF_LSM` 依赖；现有。 |
| `CONFIG_SECURITY_SELINUX=y` | 已有 | 必须保留；`CONFIG_LSM` 中要排第一 major。 |
| `CONFIG_SECURITY_SMACK=y` | 已有 | 保留；需 3.5 节 Smack 抽象；`CONFIG_LSM` 中排在 selinux 之后（因 exclusive 不会真正初始化）。 |
| `CONFIG_BPF_LSM=y` | **新增** | 在 `init/Kconfig` 新增；不设则 `kernel/bpf/bpf_lsm.o`、`security/bpf/` 不构建，功能不启用。 |
| `CONFIG_LSM="integrity,selinux,smack,bpf"` | **新增/显式设置** | `CONFIG_LSM` 必须包含 `bpf`，且建议 `selinux` 在 `smack` 之前（保持当前 SELinux 为主 LSM），`bpf` 放最后。其他未编译的 LSM 名称会被忽略，但显式列出最稳妥。 |
| `CONFIG_DEFAULT_SECURITY_SELINUX=y` | 建议显式 | 配合 `f584c47` 的 choice，确保 `CONFIG_LSM` 默认值选择 SELinux；否则 `make olddefconfig` 可能依赖 choice 默认值。 |
| `CONFIG_DEBUG_INFO=y` | 已有 | 生成 BTF 的前提。 |
| `CONFIG_DEBUG_INFO_BTF=y` | **新增；运行必需** | **BPF_LSM attach 的硬性要求**：`bpf_lsm_verify_prog()` 依赖解析后的 `bpf_lsm_hooks` BTF set；`bpf_check_attach_target()` 要求 `btf_vmlinux` 非空。仅编译 `CONFIG_BPF_LSM=y` 而不开 BTF 会出现在编译阶段通过、attach 阶段 `-EINVAL` 的结果。 |
| `CONFIG_FUNCTION_TRACER=y`（进而 `CONFIG_DYNAMIC_FTRACE=y`） | **新增；trampoline 运行依赖** | BPF trampoline 的 fentry/fexit/fmod_ret 需要 ftrace direct/text poke；当前 `FUNCTION_TRACER` 未设置。 |
| `CONFIG_TASKS_TRACE_RCU=y` | W2 的 `BPF_SYSCALL` 会 select；需核对最终 .config | sleepable BPF 程序（包括 LSM）需要；W2 候选 `057dfc4c` 在 `init/Kconfig` 中 select。 |
| `CONFIG_BPF_EVENTS=y` | 已有 | tracing/LSM helper 相关；现有。 |
| `CONFIG_KPROBES` | 当前未设置 | 不是 BPF_LSM 编译必需；只影响部分 tracing helper 可用性，可保持现状。 |
| `CONFIG_SECURITY_SELINUX_BOOTPARAM_VALUE` / `CONFIG_SECURITY_APPARMOR_BOOTPARAM_VALUE` | 当前未在 defconfig 中显式设置 | 导入 `a388f9c`/`cf2b87c` 后这两个符号被删除；`selinux=0`/`security=selinux` 仍工作，SELinux 默认 enabled=1。 |

**BTF 工具链核实（只读）**：`/usr/bin/pahole` 不存在，但 crDroid 预置的 `/home/kmzs/crDroid/prebuilts/kernel-build-tools/linux-x86/bin/pahole --version` 输出 `v1.25`（`linux_musl-x86` 下同样 `v1.25`）。W2 候选中包含 `913e9f96`（`bpf: Resolve BTF IDs in vmlinux image`）等 `resolve_btfids` 工具链提交；需要确保构建 PATH 包含上述 prebuilt 目录，且 `tools/bpf/resolve_btfids` 能构建。`CONFIG_DEBUG_INFO_BTF` 对 Clang 生成的 DWARF 版本、pahole 兼容性以及镜像体积/构建时间都有影响，需在配置/编译阶段实测。

### 5.2 LSM 选择行为变化

- **旧的 `CONFIG_DEFAULT_SECURITY` 字符串被移除/取代**（`e4570f2`/`f584c47`）：默认选择改由 `CONFIG_LSM` 字符串顺序决定。`DEFAULT_SECURITY_SELINUX` 仅作为 `CONFIG_LSM` 的默认值来源。
- **不在 `CONFIG_LSM` 中的 LSM 会被禁用**。如果生成的 `.config` 中 `CONFIG_LSM` 缺少 `selinux`，即使 `CONFIG_SECURITY_SELINUX=y`，SELinux 也不会初始化。这是本次导入最大的配置风险之一，必须检查 `make olddefconfig` 后的 `.config`。
- **`security=` 引导参数仍然有效**，语义保留（选择 legacy major LSM，并对非匹配 major 禁能）；新增 **`lsm=`** 可覆盖 `CONFIG_LSM`。`security=selinux` 仍可强制选择 SELinux。
- **`selinux=` 引导参数**仍可在 `CONFIG_SECURITY_SELINUX_BOOTPARAM` 下工作（`a388f9c` 后 `selinux_enabled` 默认 1，`selinux=` setup 仍存在）；`enforcing=` 未变。
- **`CONFIG_LSM` 推荐顺序**：`integrity,selinux,smack,bpf`。`integrity` 是 non-exclusive；`selinux` 是第一个 exclusive 和 legacy major，因此会被选中；`smack` 是第二个 exclusive，会在 `lsm_allowed()` 中被禁用（保持当前行为）；`bpf` 是 non-exclusive，初始化并注册 hook。若把 `bpf` 放在 `selinux` 之前，BPF LSM hook 的调用顺序会变化，可能影响 SELinux 返回值语义，**建议始终把 `bpf` 放在最后**。
- **Yama/LoadPin**：导入 `18f1f48`/`ccbdc17` 后变成 ordered LSM；当前 `phoenix_defconfig` 未启用它们，因此无运行时变化。若以后启用，必须把它们加入 `CONFIG_LSM`。
- **SELinux 仍是主 LSM**；Smack 仍编译但不会作为第二个 exclusive 初始化；`CONFIG_SECURITY_SELINUX_DISABLE` 当前未启用。
- **BPF LSM 初始化日志**：`8710b86` 的 `bpf_lsm_init()` 会打印 `"LSM support for eBPF active"`；`/sys/kernel/security/lsm` 应包含 `bpf`（若 `CONFIG_SECURITYFS`/securityfs 已挂载）。

### 5.3 BPF_LSM 自身的安全语义变化

- 启用 `CONFIG_BPF_LSM=y` 并加载 BPF_LSM 程序后，具有 `CAP_SYS_ADMIN`/相应 BPF 权限的进程可以通过 GPL BPF 程序挂到 LSM hook 上，对 int 返回值使用 `fmod_ret` 修改、对 void hook 使用 fexit 执行；这本来就是 BPF_LSM 的功能，但会扩大可影响安全策略的接口面。
- `bpf_lsm_verify_prog()` 要求程序 `gpl_compatible=true`，并通过 BTF set 限制 attach 目标是 `bpf_lsm_*` nop 函数；需确保 `CONFIG_DEBUG_INFO_BTF=y` 且 `resolve_btfids` 正确解析了全部 `bpf_lsm_*` 函数，否则 attach 会被拒绝。
- `bpf_lsm` 可 attach 的 hook 包含现有 `security_bpf`、`security_bpf_map`、`security_bpf_prog` 等（Pzqqt 4.14 基线 `kernel/bpf` 已调用它们；`0b62026` 的 `lsm_hook_defs.h` 在 `CONFIG_BPF_SYSCALL` 下包含这些 hook）。如未来在这些 hook 上附加 BPF_LSM 程序，注意 BPF 自身操作触发的 LSM 回调递归/重入边界（上游设计允许，但应纳入测试）。
- 若 `CONFIG_BPF_LSM=y` 但不加载任何 LSM 程序，hook 列表仍增加 nop 函数和 `bpf_lsm_hooks` 空集，开销为每个 hook 间接调用/少量代码/数据；不过 `bpf_lsm` 会出现在 LSM 列表中。

## 6. 与 Pzqqt 现有安全/LSM 代码的冲突和风险

1. **`security/commoncap.c` 的 Android `__cap_capable` 包装**：Pzqqt 4.14 基线保留 `__cap_capable()` + `cap_capable()` 包装及 `CONFIG_ANDROID_PARANOID_NETWORK` 代码；`ecee91f7` 的 hunk 假设 `cap_capable()` 已是直接函数。必须先导入 W1 `26a8af8`，或手工合并 commoncap hunk。`phoenix_defconfig` 当前未开 `CONFIG_ANDROID_PARANOID_NETWORK`，所以去掉该分支无运行时影响；若以后开启该配置，该提交会改变其能力旁路行为，需要用户确认。
2. **Pzqqt/Qualcomm SELinux 定制**：`security/selinux/hooks.c` 中有 `struct selinux_state selinux_state __rticdata;`（RTIC 4K 隔离）和 `binder: use cred instead of task for selinux checks` 等定制。`a388f9c`、`8475ff3`、`4ce78be`、`93bc77c`、`337c5fc`、`dcb5034` 等会修改同一文件；**必须保留 `__rticdata` 修饰、`selinux_enforcing_boot` 的 RTIC/DO_NOT… 语义以及 binder cred 改动**，不得为了套用上游 hunk 而改回 `current->security` 或旧 `task_getsecid` 路径。另外，源基线 `include/linux/init.h` 已通过一个 revert 删除了 `#define __rticdata __attribute__((section(".bss.rtic")))`，Pzqqt 仍在使用该宏；**不要导入这个删除，也不要移除 hooks.c 中的 `__rticdata`**。
3. **binder 的 `getsecid` 差异**：Pzqqt `drivers/android/binder.c` 当前使用 `security_task_getsecid(proc->tsk, &secid)`；源基线已导入 `59fa169e` + `06906ab` 改为 `security_cred_getsecid(proc->cred, ...)`。不导入这 2 个 gap 提交时，`0b62026` 的 hook 集合会缺 `cred_getsecid` 并产生 hunk 冲突，且 BPF_LSM 少一个可 attach hook；导入后 binder 的 `cred` 路径应与 Pzqqt 的 binder 版本适配（`proc->cred` 字段在 Pzqqt binder 中已存在，84b7952 已引入）。
4. **Smack 启用**：`CONFIG_SECURITY_SMACK=y`，Smack 会参与编译；3.5 节 Smack cred/file/inode 抽象必须导入，且 W1 `65bb7b8` + W2 `aa4f9c8` 不能漏，否则 Smack 编译/运行时 blob 偏移错误。
5. **AppArmor/TOMOYO 未启用但源补丁含其 hunk**：Pzqqt 4.14 AppArmor 仍使用 `context.h`/旧 `cred_label` 宏，没有 W2 AppArmor prep 链（`1007–1015`）的 `task.h`/`cred.h` 结构；`337c5fc`/`53f4e74` 等完整 cherry-pick 会在 `security/apparmor` 产生冲突。**建议只应用 SELinux/Smack 相关 hunk，或明确丢弃 AppArmor/TOMOYO hunk；不要为这些未编译模块导入整套 AppArmor 重构。**
6. **Pzqqt `security/pfe/pfk_ice_virt.c`**：该文件不在 `security/Makefile` 中（当前只作为源码保留，未参与构建），与 LSM 改动无直接冲突；不要误删或把它引入新的 LSM 构建。
7. **基线缺少 `hlist`/`DEFINE_LSM`/`CONFIG_LSM`**：`281e0d0`、`9e56c1b`、`48128b4`、`a26dfb7` 等会大范围改 `include/linux/lsm_hooks.h`、`security/security.c`、`include/asm-generic/vmlinux.lds.h`、`security/Kconfig`，Pzqqt 基线还有 Android 定制、device_cgroup 预处理、COUNT_ARGS 等。**必须严格按源顺序导入，冲突时以“保留 Pzqqt 定制 + 合入源 hook 集合”为原则逐 hunk 处理**。
8. **`security/security.c` 的 device_cgroup/BPF 相关现状**：W1 前 230 已应用 `device_cgroup` 预处理（`e67873f1`）等，`security/security.c` 与 `include/linux/lsm_hooks.h` 的上下文已与源基线有差异；建议在应用 LSM 序列前先记录当前 `security/` 基线差异，逐文件复核。
9. **BPF trampoline/arm64 问题**（见第 1 节）：不是 cherry-pick 冲突，而是功能阻塞。当前树缺少 arm64 `bpf_arch_text_poke()`，也没有 `HAVE_DYNAMIC_FTRACE_WITH_DIRECT_CALLS` select；`CONFIG_FUNCTION_TRACER` 也未开。即使导入干净，BPF_LSM attach 会失败。需要 lead 决定是否追加 arm64 trampoline/ftrace direct 回移（超出本报告范围），或先只导入代码、保持 `CONFIG_BPF_LSM=n`。
10. **BPF_LSM + BTF 构建风险**：`CONFIG_DEBUG_INFO_BTF` 需要 `CONFIG_DEBUG_INFO`、pahole（crDroid prebuilt v1.25 可用）和 `resolve_btfids`（W2 候选含工具链）；Clang 22 生成 DWARF 的兼容性、pahole 处理、构建时间/镜像大小均需实测。若 BTF 构建失败，BPF_LSM 无法运行；应保留 `CONFIG_BPF_LSM=n` 的回退方案，避免为了“编译通过”而关闭 BTF 后误以为 BPF_LSM 已启用。
11. **`security_bpf`/BPF LSM 递归与性能**：BPF LSM 可以挂到 `bpf`/`bpf_map`/`bpf_prog` LSM hook；如果加载器在加载 BPF_LSM 程序时触发这些 hook，需确认无递归/死锁（上游正常，但 4.14 回移需要实测）。每个 LSM hook 多一次 nop/间接调用，性能影响通常很小。
12. **默认 LSM 列表若意外不包含 `selinux`**：会导致 SELinux 被禁用，这是安全回退而非普通编译问题；必须用最终 `.config` 与启动日志 `/sys/kernel/security/lsm` 验证。`CONFIG_LSM` 显式列出 `selinux` 和 `bpf` 是最低要求。

## 7. 明确排除的提交/块（避免扩大范围）

以下提交在源 W1/W2 历史中存在，但本报告不推荐纳入 BPF_LSM 最小/完整启用范围：

### 7.1 W1 排除项

- `c446d53b0e81`：`apparmor: fix mediation of prlimit`（AppArmor 未启用、与 BPF_LSM 无关）。
- `2db9d65c6b11`：`ptrace: Set PF_SUPERPRIV when checking capability`（通用 ptrace 修复，非 BPF_LSM 依赖）。
- 其他 W1 非 LSM 块（timespec64/userfaultfd/filesystem/device/OpenELA/treewide/SPDX）按总范围排除。

### 7.2 W2 排除项

- Kbuild/工具链上下文：`dd33069437e7`、`edc3c0442922`、`13362f4f4dad`（f5196ca 不依赖它们；不需要 built-in.a 大迁移）。
- cleanup：`661d1518e8ec`（security module.h 清理）、`9d74a7802c57`（启动打印）、`447b99dd849f`（SELinux superblock_doinit 扩展，非 BPF_LSM 必需）。
- 新 LSM/安全策略：`80cba75dd300`（SafeSetID）、`f535cd2a61d4`（lockdown LSM；只保留 `c7f710e` 的 hook 定义即可，不需要 lockdown LSM 实现）。
- kernfs 系列：`c0e993603128`、`5847a19deff2`、`8648b44d032c`、`91b0a0cdeee4`、`17d61452fa1a`、`5c5fe07598a3`、`1c7882b90075`、`717bed905489`（与 BPF_LSM 无直接关系；对应 `kernfs_init_security` hook 也不出现在 `0b62026` 的 lsm_hook_defs 中）。
- AppArmor 内部重构：`1007–1015`（`eac6d2d0f25d`、`30bc1b34669b`、`e6868b31584f`、`75a962088244`、`65b5d658a031`、`4898fa65caf5`、`40e3865a5f99` 等）以及 AppArmor dfa/mount 相关提交；AppArmor 未启用。
- TOMOYO/IPC/task blob：`ccfe97a3f340`、`a438e5f04699`、`baf9d2539843`、`e8b1fa765664`（BPF_LSM 只使用 inode blob；`struct lsm_blob_sizes` 字段本身由 `1d95ad86` 定义，不需要分配 task/ipc blob）。
- SELinux 清理/现代化：`a34df3829f49`、`55f9fb79fd95`、`c0628194c101`、`9297d74bda23`、`7cacaccb8a82`、`5862cd852542`、`c3a538b86bdf`、`d4b4046852f5`、`3d9638bb15f3`、`4eec016d537f`、`70a785c3e54d`、`1b7705fedd97`、`443189f5662c`、`4fa6fa0b1ac2`、`3c3d915829cb`、`ba037738faaf`、`baff5b8983fe`、`6995889be1b6`、`5ce571688e5f`、`29377f66f7b1`、`958e4004c70d`、`b171f7926c9e`、`7e7fa82d4c06`、`d882c8451514`、`a6281662ea23`；它们不参与 BPF_LSM 编译/运行必需链路，整段导入只会增加与 Pzqqt SELinux/RTIC 定制冲突的风险。
- `b171f7926c9e`（SELinux anonymous inode）不导入；如果以后需要匿名 inode 安全语义，再单独处理 `5afc21a0a598` 的调用方和相关 SELinux/FS 补丁。
- `9c873...` 等纯 BPF 其他特性提交不属本报告范围；已在 `w2-candidates` 中由主线处理。

### 7.3 原候选清单已有但本报告复核的项

- `2b8b714`、`ec87c13`、`0dd1804`、`5656f161`、`0bf1962`、`1d95ad86`、`348ad5d`、`6b3caab`、`b23cc6e`、`b898fb2` 已在 `w2-candidates.txt`，本报告确认它们属于 BPF_LSM 核心/修正，列入 W2 清单以避免漏掉其前提。
- `fef3111` 不在 `w2-candidates.txt`，但 `4970335`/`fa9fa82` 已在其中；缺少 `fef3111` 会导致 CAP_BPF 实现使用 `perfmon_capable()` 时失败。虽然没有 `kmzs123` 作者，本报告仅将其作为“通用编译依赖”建议补入，不算 BPF_LSM 独占特性。
- `057dfc4c53db`（sleepable BPF）、`41dd7e817a55`（bpf_copy_from_user）、`fc4b1be3ae33`（BTF_ID_LIST_GLOBAL）、`caa86ab00491`（BTF_SET_START/END）、`913e9f9696f8`（resolve BTF IDs）等已在 W2 候选/通用依赖中，本报告不重复列为新增；BPF_LSM 的 sleepable/BTF/BTF_ID 功能依赖它们，应用时确认它们已先于 `b23cc6e`/`b898fb2`/`1d95ad86` 到位。

## 8. 建议插入顺序与验证步骤

### 8.1 插入顺序

1. **先完成 W1 余下候选**：把 W1 清单的 3 个 hash 插入 W1 源位置 881、882、884（`26a8af8` → `65bb7b8` → `ecee91f7`）。不要把它们附加在 W1 候选末尾；`26a8af8`/`ecee` 需要在 W2 的 hlist/LSM 块之前完成。W1 当前只到源位置 285，正常 W1 余下流会先经过大量 BPF/W1 候选；按源顺序自然插入即可。
2. **W2 开始前先应用间隙/侧支 3 个提交**（推荐）：
   - `cdb04bf58f0b`（file_ioctl_compat）
   - `59fa169e96a8`（cred_getsecid）
   - `06906ab78832`（binder cred getsecid）
   它们必须在 `281e0d0` 之前应用，因为其 `lsm_hooks.h` hunk 仍是 `list_head` 风格。若决定不导入，则改为在 `281e0d0`/`0b62026` 中删掉这两个 hook；不建议这样做，除非有明确理由。
3. **W2 按 `optional-bpf-lsm-w2.txt` 的 71 个 hash 与现有 `w2-candidates` 按源 first-parent 位置合并排序**：
   - 先 `281e0d0`（pos 63）、`c7f710e`（64）、`091171be`（65）；
   - 现有 W2 BPF 候选流到 `2b8b714`（291）；随后 `6796e337`–`4b86aa2fe`（292–304）、`0b62026`（305）、`ec87c13`（306）、`0dd1804`（307）、`5656f161`（309）；
   - `fef3111`（389）必须在现有 `4970335`（390）/`fa9fa82`（391）之前；然后 `0bf1962`（426）；
   - `ff9d57c`–`3af5e17`（632–654）、`8710b86`（655）、`1d95ad86`（656）、`348ad5d`（657）、`6b3caab`（683）、`b23cc6e`（684）、`b898fb2`（819）；
   - `dfa6313`–`f584c47`（964–978，跳过 975/977）；W2 原候选还在 pos 994（`d0523914b372`）和 pos 996（`0674265f7cd0`）有提交，按源顺序与本清单合并；
   - `8475ff34`–`dcb50344`（1016–1027，跳过 1020/1028/1029 等），随后继续 W2 原候选（例如 pos 1056 及之后）。
   - 不要把 3.4/3.5 的提交集中追加到 W2 末尾；`1d95ad86`/`348ad5d` 在原候选中位于 pos 656/657，其 blob 基础设施却到 1016–1027 才齐全，这是源序列本身的状态；编译中间态可能可用，但**不要在 1027 之前启用 `CONFIG_BPF_LSM=y` 做运行时验证**。
4. **AppArmor/TOMOYO hunk 处理**：应用 `337c5fc`、`53f4e74` 时，如果 `security/apparmor`/`security/tomoyo` 冲突，直接丢弃对应未启用模块的 hunk（保留 SELinux/Smack/security.c 部分），不要引入 AppArmor 内部重构链。
5. **配置阶段**：在完整 W2 之后，按 5.1 节在 `phoenix_defconfig` 增加 `CONFIG_BPF_LSM=y`、`CONFIG_DEBUG_INFO_BTF=y`、`CONFIG_LSM=...`、`CONFIG_DEFAULT_SECURITY_SELINUX=y`、`CONFIG_FUNCTION_TRACER=y`（以及确认 `CONFIG_TASKS_TRACE_RCU=y`）；执行 `make olddefconfig` 并**人工核对生成 `.config` 的 `CONFIG_LSM` 和 `CONFIG_BPF_LSM`/`CONFIG_DEBUG_INFO_BTF`**。
6. **运行时前置确认**：在决定启用 `CONFIG_BPF_LSM=y` 前，解决或明确接受第 1 节的 arm64 BPF trampoline/ftrace direct 缺口；否则只导入代码并保持 `CONFIG_BPF_LSM=n`。

### 8.2 建议验证点

- `git grep -n "lsm_hook_defs.h"`、`bpf_lsm_verify_prog`、`bpf_inode_storage_free`、`CONFIG_BPF_LSM` 检查文件齐全。
- 编译：`Image`、`Image.gz`、DTB/DTBO、模块、`modules_install`、`headers_install`；分别测试 `CONFIG_BPF_LSM=y` + `CONFIG_DEBUG_INFO_BTF=y`，以及回退 `CONFIG_BPF_LSM=n`。
- BTF 检查：`readelf -S vmlinux | grep -E '\.BTF|BTF_ids'`，确认 `resolve_btfids` 执行成功；`strings vmlinux | grep bpf_lsm_` 可辅助检查 nop 符号是否存在。
- 启动日志：`LSM support for eBPF active`；`cat /sys/kernel/security/lsm` 含 `bpf`（且 `selinux` 仍在）；`dmesg | grep -i 'LSM:'`。
- 功能：用 `bpftool`/Android bpfloader 加载一个最小 GPL `BPF_PROG_TYPE_LSM` 程序并 attach（例如 `file_open` 或 `bprm_check_security`），确认 verifier 不再因 `btf_vmlinux`/`attach_btf_id` 失败；如果 attach 报 `-EINVAL`/`-ENODEV`/`-ENOTSUPP`，按第 1 节分别排查 BTF、ftrace direct、arm64 `bpf_arch_text_poke`。
- 行为回归：`getenforce`/`dmesg` 中 SELinux policy 加载、SELinux 拒绝日志、`security=`/`lsm=` 引导参数测试；确认 Smack 仍不初始化（若保持现有默认）；确认普通网络/Wi-Fi/移动数据功能未受 LSM 顺序影响。
- 安全检查：确认 `CONFIG_LSM` 不含未预期的可绕过 SELinux 的顺序；确认没有把 `CONFIG_BPF_LSM` 之外的安全配置降级。

## 9. 文件与最终状态

- 输出文件：
  - `/home/kmzs/DSH/.stage3-bpf/optional-bpf-lsm-report.md`（本文件）
  - `/home/kmzs/DSH/.stage3-bpf/optional-bpf-lsm-w1.txt`（3 行）
  - `/home/kmzs/DSH/.stage3-bpf/optional-bpf-lsm-w2.txt`（71 行）
- 内核仓库最终检查：`HEAD=eb99854408e841353a9918fb41d9e1c3d8beed12`，`git status --porcelain` 为空；未修改内核源码，未执行 cherry-pick/checkout/apply_patch。

## 10. 需要 lead/user 决策的关键点

1. **是否启用 `CONFIG_DEBUG_INFO_BTF=y`**：不启用则 BPF_LSM 只能保证编译（`CONFIG_BPF_LSM=y` 时 attach 必然失败）；需要确认 crDroid 的 Clang/pahole/resolve_btfids 构建链能产出可用的 vmlinux BTF。pahole v1.25 已在 crDroid prebuilts 中，但 `tools/bpf/resolve_btfids` 与 Clang DWARF 仍需实测。
2. **是否接受/补齐 arm64 BPF trampoline 支持**：当前源 W1/W2 没有 arm64 `bpf_arch_text_poke()` 或 `HAVE_DYNAMIC_FTRACE_WITH_DIRECT_CALLS` select；不补齐则 BPF_LSM attach 在 arm64 上失败，启用 `CONFIG_FUNCTION_TRACER` 也只是改变失败路径。
3. **是否保持 `CONFIG_BPF_LSM=y`**：若上述 1/2 暂不可行，建议先完成代码导入与编译（`CONFIG_BPF_LSM=n`），把“BPF_LSM 运行时启用”留给后续阶段；不要把“编译通过”报告成 BPF_LSM 已启用。
4. **是否采纳间隙/侧支 3 个 hook 提交**：推荐采纳（保持 hook 集合与源基线一致）；不采纳则需手工裁剪 `lsm_hook_defs.h` 的 `cred_getsecid`/`file_ioctl_compat` 两行。
5. **`fef3111`（CAP_PERFMON）**：建议随 W2 补入，否则现有 W2 CAP_BPF 候选无法完整编译；它不属于 BPF_LSM 专属，但属于同一安全/能力链。
