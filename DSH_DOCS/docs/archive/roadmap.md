# 阶段计划与验收

> **已归档（2026-12-27）**：原阶段计划已终止；本文保留为历史路线和验收记录。当前状态见 [../status.md](../status.md)。

> 一次只验证一个主要变量。除非用户明确要求，不要把 OpenELA、LA.UM、BPF、root 和完整系统构建混在一起判断。
> 当前实际进度见 [status.md](../status.md)。
> Root 与完整 crDroid 构建都在 BPF 之后；两者先后可按用户安排调整，当前文档按 Root → 整包排列。
> VINTF 内核检查的恢复放在完整 crDroid 构建之后。

遇到问题优先查社区并 cherry-pick 上游/社区已有提交，确实没有再自己写。

查找上游/社区修复时，作者为 `kmzs123` 的提交一律忽略，不作为参考或 cherry-pick 来源。

不要只看本地 `git` 历史；当前环境提供联网搜索和网页获取时，应同时搜索 GitHub PR/issue、其他上游项目和社区。

## 阶段 0：原版 Pzqqt 基线编译

**目标**：使用原版 Pzqqt 4.14.336 源码和原版 `phoenix_defconfig`，参考 crDroid 的 Clang 22/23、LLVM-only 构建方式完成内核验证编译，并让用户能够构建最终镜像。

**工作内容**

- 保持内核为 Pzqqt 原版；不合 OpenELA，不合 LA.UM，不合 BPF，不接 BakaSU / NoMount。
- 使用原版配置；不通过关闭 `COMPAT_VDSO` 或其他关键功能来绕过编译器问题。
- Agent 参考 crDroid 的 Clang/LLVM 与 kbuild 方式在 DSH 或临时目录做内核验证编译，不使用最终刷机镜像构建作为验证入口。
- 不使用 Pzqqt 遗留的 `build.sh`；它只有历史参考价值。
- 编译错误优先从 crDroid 17.0 / 17.0-sweet2 / 16.0-phoenix 及其他上游/社区提交中寻找修复。
- 只做与构建兼容相关的最小修改；每个修复独立提交。

**完成标准**

- Agent 的内核验证编译通过；用户能构建 `bootimage`、`dtboimage`、`recoveryimage` 最终镜像。
- 五仓状态清楚，提交可追溯；没有把 crDroid 内核或配置作为基线。
- 记录仍存在的风险，进入下一阶段前由用户确认。

**注意**：原版 BPF 能力有限，具体需要补齐到哪一级要到阶段 2 再研究；编译成功不等于系统能完整启动。阶段 0 不以“能开机”作为验收条件。

## 阶段 0.5：清理旧 KernelSU hooks

**目标**：在阶段 0 编译通过后立即清理 Pzqqt 自带的旧 KernelSU hooks，避免它们后续与 BakaSU 冲突，也不把这个问题拖到 root 阶段。

**工作内容**

- 清理旧 KernelSU 在通用内核路径中的 hooks，以及不再需要的 Kconfig/Makefile 接入点。
- 不提前接入 BakaSU / NoMount；不运行 `~/add.sh`。
- 旧 KernelSU 目录是否保留只作为源码清理问题处理；无论是否保留，都不能继续参与编译或运行。
- 与清理相关的修改保持原子提交，并保留 Pzqqt 旧 KernelSU 的历史记录作为参考。

**完成标准**

- 旧 KernelSU hooks 不再参与构建。
- 清理后能继续单独编译，不引入新的编译问题。
- 尚未合入 LA.UM、OpenELA 或 BPF。

## 阶段 1：LA.UM.9.1.r1 更新

**目标**：跟进 LA.UM.9.1.r1，在任何 BPF 移植之前把 Pzqqt 曾关注的 CAF 基线更新接回来。

**工作内容**

- 先研究 Pzqqt 的基线以及 LA.UM.9.1.r1 的可获得更新，明确要跟进的范围。
- 重点覆盖 Pzqqt 曾跟进的 base、WLAN 驱动和音频驱动等部分。
- 尽量复用上游已有提交；合入时保留 Pzqqt 特性和阶段 0 的编译修复。
- 该阶段必须在任何 BPF/BTF 移植之前完成。

**完成标准**

- LA.UM.9.1.r1 的目标更新已经合入。
- 编译通过，没有丢失 Pzqqt 的关键特性。
- 记录本次跟进的基线、范围和遗留问题。
- 此时仍可以只有 BPF 缺口；不要以 Android 17 完整启动作为本阶段验收条件。

## 阶段 2：BPF 与 OpenELA 前置研究

**目标**：回答“`ro.bpf.kver_override=5.10.239` 是否必要、Android 17 实际需要什么 BPF 目标”，以及“OpenELA 4.14.357 是否值得合入、它与 BPF 谁先谁后”，再由用户决定。

**工作内容**

- 研究设备树中的 `ro.bpf.kver_override=5.10.239` 为什么存在、由哪些用户态组件使用，以及保留、修改或删除它分别会怎样。
- 研究 Android 17 实际加载的 BPF 程序、map/helper 和 loader 检查，判断本设备是否真的需要 5.10 级 BPF，还是可以用更低目标解决。
- 比较保留 override 并补齐 5.10、修改/删除 override、采用其他目标等方案的收益、风险和工作量，给出明确建议。
- 研究 OpenELA 4.14.357 对 phoenix 的实际价值，包括安全、稳定性和维护成本；不要只按补丁数量判断。
- 研究 OpenELA 与 Pzqqt 现有代码、LA.UM 更新、BPF 移植的冲突和依赖关系。
- 比较 OpenELA 与 BPF 的优先级、风险和工作量，给出明确建议。
- 把研究结论和推荐方案提交给用户；**在用户明确判断之前，不合入 OpenELA，也不开始大规模 BPF/BTF 移植**。

**用户决策**

- 用户决定 BPF 目标版本、实现范围，以及 `ro.bpf.kver_override` 是否保留、修改或删除。
- 如果用户确认无需改动 BPF，记录理由并跳过阶段 3。
- 用户判断 OpenELA 是否有价值，以及是否合入。
- 如果用户认为 OpenELA 有价值，由用户决定合入位置：可以在 BPF 之前，也可以在 BPF 之后。
- 如果用户认为 OpenELA 没有价值，跳过 OpenELA，记录决策并继续后续阶段。
- 只有用户确认有价值后才合入 OpenELA；研究本身不能代替用户决定。

**完成标准**

- 有书面 BPF 研究结论、OpenELA 研究结论和推荐方案，并记录用户的决定。
- 如果决定合入 OpenELA，完成合入、编译和相应验证；如果决定跳过，记录跳过原因。

## 阶段 3：BPF/BTF 实现

**目标**：在阶段 2 确定的 BPF 目标和 override 方案下实现 BPF/BTF 支持；当前目标为 5.10 BPF 核心与已选特性，vmlinux BTF/BPF_LSM 按主参考暂缓（见 [deferred.md](../deferred.md)）。

**工作内容**

- 严格按阶段 2 的目标实现，不擅自扩大或缩小范围。
- 如果目标是 5.10，从 crDroid/Lineage/社区已有的 4.14 BPF 回移中合入完整运行时，而不是只补个别 helper。
- 按 Android 17 实际加载的 BPF 程序与 map/helper 需要核对配置、UAPI、verifier、JIT、BTF 和 cgroup 钩子。
- 保持此前阶段的编译修复、LA.UM 更新和配置入口不被覆盖。
- 未经过用户确认，不把 5.15 作为本阶段目标。

**完成标准**

- 编译通过，生成内核镜像。
- 达到阶段 2 确认的 BPF 目标，系统能通过对应 BPF loader 阶段并继续启动；当前验收以 5.10 BPF 核心与启动为准，vmlinux BTF/BPF_LSM 暂缓。
- BPF loader 不再出现致命失败，`bpf.progs_loaded` 能为 1；如果阶段 2 的结论不需要该属性，以结论中的验收方式为准。
- 内核日志中没有与 BPF 相关的致命错误或新的 panic。
- Wi-Fi、移动数据、热点等依赖 BPF 的功能做基本验证。

## 阶段 4：BakaSU / NoMount

**目标**：在系统能启动的基础上，恢复用户需要的 root 功能。

**工作内容**

- 旧 KernelSU hooks 已在阶段 0.5 清理；本阶段只处理 BakaSU / NoMount 的适配。
- 让 BakaSU 的 hook 和配置适应当前内核；BakaSU / NoMount 的具体文件注入由用户的编译脚本处理，Agent 不直接在 crDroid 中操作。
- 按用户的 `~/add.sh` 流程验证接入结果。

**完成标准**

- root 相关代码能编译，不破坏正常启动。
- 用户侧 BakaSU / NoMount 接入后能正常使用。
- 没有回退阶段 3 的 BPF 或启动能力。

## 阶段 5：完整 crDroid 构建

**目标**：在单独内核镜像通过后，解决整包 crDroid 构建暴露的问题。

**工作内容**

- 由用户在 crDroid 中做整包构建，把失败日志交给 Agent。
- 只修改五个 DSH 项目；不修改 crDroid 其他模块。
- 优先查找上游/社区已有修复。

**完成标准**

- 完整 crDroid 构建通过。
- 刷机后能启动，主要功能没有回归。

## 阶段 6：VINTF 内核检查恢复

**目标**：移除 `PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false`，恢复 VINTF 内核检查默认开启。

**工作内容**

- 在设备树中移除关闭 VINTF 内核检查的覆盖，让默认行为生效。
- 验证完整构建、启动和 OTA；如果 4.14 内核因此不满足要求，记录具体失败点并研究解决方案，不要直接恢复关闭。
- 保持此前的内核改动不被影响。

**完成标准**

- 覆盖已移除，构建和启动验证通过。
- OTA 或 VINTF 检查相关失败有明确结论；如仍有问题，形成后续修复方案，而不是永久关闭检查。

## 阶段 7：后续版本评估（可选）

- 评估 5.15 或更新版本的 BPF 回移；前提是当前 BPF 方案已稳定，并且有可用的上游/社区基础。
- 这些事项不由当前阶段阻塞，开始前另行确认。

## 通用验收清单

- 构建产物：内核验证产物由 Agent 生成；`bootimage` / `dtboimage` / `recoveryimage` 最终镜像由用户生成。
- 启动：内核日志能到达预期阶段，无新的 panic、oops 或早期挂死。
- BPF：达到阶段 2 确认的目标；loader 无致命错误，网络功能正常。
- 配置：`phoenix_defconfig` 和必要的设备配置符合当前阶段目标。
- Root：BakaSU / NoMount 仅在阶段 4 验收；旧 KernelSU hooks 在阶段 0.5 已清理。
- 整包：完整 crDroid 构建和刷机验证只在阶段 5 验收。
- VINTF：内核检查默认开启并在阶段 6 验证。
