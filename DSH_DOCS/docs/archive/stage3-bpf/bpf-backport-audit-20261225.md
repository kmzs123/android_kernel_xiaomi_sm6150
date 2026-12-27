# BTF/BPF 回移遗漏审计（2026-12-25）

- 审计对象：`stage3-bpf` HEAD `cbc6de30ff2a`；对照参考分支 `refs/lineage/qcom-sm8150-20`（`4a6b6ab5a1e4`）、Linux v5.10 及上游提交 `90ceddcb495008ac8ba7a3dce297841efcd7d584`。
- 审计期间未修改内核分支；用户正在用 `cbc6de30ff2a` 重新编译并准备重刷。

## 1. BTF / vmlinux BTF

- 已修复的启动阻塞：参考分支的 `e697ce4e8e95`/`0640dd45f237`（`BACKPORT: bpf: Support llvm-objcopy for vmlinux BTF`）只改了 `sysfs_btf.c`、链接脚本和 vmlinux.lds，漏掉了上游 `90ceddcb` 对 `kernel/bpf/btf.c` 的 hunk；参考分支当前 `btf.c` 仍使用 `_binary__btf_vmlinux_bin_start/end`。本树已通过 `cbc6de30ff2a` 补齐为 `__start_BTF`/`__stop_BTF`。
- 2026-12-25 审计时 `kernel/bpf/btf.c` 与参考分支的差异只剩：
  1. 上述 `__start_BTF`/`__stop_BTF`（本树正确，参考分支缺）；
  2. 参考分支已应用、本树有意跳过的 treewide `d4be0916bb14`（`kvzalloc()` → `kvcalloc()`）中 `btf.c` 的 3 处；非启动必需。
- 参考分支中 BTF 相关文件还有以下提交未在本树中以相同形式出现，均非运行必需：`9a2f08617099`/`ed59fc95f34b`（pahole 缺失/旧版本时的 kbuild 容错，仅构建期）、`13362f4f4dad`/`edc3c0442922`/`cb8e4ad02669`（kbuild 重构）、`fe5ed3f60973`（CFI 更新，当前未启用 CFI）、`d4be0916bb14`（treewide 内存分配加固，W1 候选阶段按范围跳过，`stage3-plan.md` 第 35 行已记录）。
- 最终 vmlinux 检查：
  - 全部符号表无 `UND WEAK` 符号（不只是 BPF/BTF）；
  - vmlinux BTF 实际 kind 只有 1–15，全部在本树 `BTF_KIND_MAX=15` 支持范围内；
  - `.BTF` 可解析，8 个同名多类型警告与之前一致。

## 2. BPF 核心运行时代码

- 将参考分支自 merge-base 起触及 BPF 核心文件（`kernel/bpf`、BPF UAPI/内核头、`kernel/trace/bpf_trace.c`、`net/core/filter.c`、`net/core/sock_map.c`、`net/core/skmsg.c`、`net/core/xdp.c`、`net/ipv4/tcp_bpf.c`、`net/tls`、`security/bpf`、`arch/arm64/net/bpf_jit_comp.c`）的 2633 个非 merge 提交按规范化 subject 与当前 HEAD 比对，只有 16 个未匹配；其中功能性缺失为：
  1. `26459b2b58fa`（上游 `9b75dbeb36fcd9fc7ed51d370310d0518a387769`，`bpf, lpm: Fix check prefixlen before walking trie`）——LPM trie 对 `prefixlen > max_prefixlen` 的查找修复；
  2. `5b157b57a27d`（上游 `6787d916c2cf9850c97a0a3f73e08c43e7d973b1`，`bpf: Fix hashtab overflow check on 32-bit arches`）；
  3. `c7eb664d0ae8`（上游 `7a4b21250bf79eef26543d35bd390448646c536b`，`bpf: Fix stackmap overflow check on 32-bit arches`）。
- 这三个提交都属于 W1 之前（pre-W1）的参考基线，不在 W1/W2 波次及 `w1-*` 候选中；本树未回移。它们不是当前 bpfloader/启动阻塞，建议在 `cbc6de30ff2a` 启动验证通过后单独评估回移（后两者是 32 位溢出加固，本内核为 arm64）。
- `7474abe2c012`（`bpf: Add map and need_defer parameters to .map_fd_put_ptr()`）与其 Android ABI revert `5f397569e05f` 本树都未回移，功能上净差异为 0；`5f397569e05f` 在 `w1-expanded-skipped.txt` 中已被有意跳过。
- 其余未匹配项：treewide SPDX/`kmalloc_array`/`kcalloc`/`kvcalloc`/`array_size`/atomic 重命名（`stage3-plan.md` 已说明按范围排除）、CFI 更新（当前 CFI 关闭）。
- 文件内容比对中参考分支没有而本树有的差异，主要是本树后续/本地适配：kTLS 的 `MSG_NO_SHARED_FRAGS`、`net/core/skmsg.c` 的 `prot` 局部变量修复、`net/core/filter.c` 的 GSO MSS 调整、arm64 BPF JIT/trampoline 增强、`bpf_send_signal` 的 4.14 PID API 适配等，不属于漏提交。
- `kernel/bpf/trampoline.c` 的差异来自本树额外回移的 `f42603eae18e`（`x86/ibt,ftrace: Search for __fentry__ location`），参考分支没有该提交；不是漏回移。

## 3. 结论（Round 31，后续由第 4 节更正）

- Round 31 当时判断当前启动阻塞（vmlinux BTF 解析）已由 `cbc6de30ff2a` 修复，且未发现其他会阻塞 bpfloader/系统启动的必补 BTF/BPF 提交；该判断在 Round 32 被用户的新日志更正。
- 审计发现的 3 个 pre-W1 BPF 稳定修复不阻塞本轮启动验证，先不混入当前构建；等用户验证 `cbc6de30ff2a` 后再决定是否单独回移。

## 4. Round 32 更正：遗漏了 BTF 上限提交

- 用户用 `cbc6de30ff2a` 构建并刷入后，内核仍启动失败进入 recovery。新 pstore 保存在 `logs/boot-failure-cbc6de30-20261225/console-ramoops-0`：kernel `#2 SMP PREEMPT Fri Dec 25 12:37:23 UTC 2026`；第 1281–1284 行 `NetBpfLoad` 检测到 5.10 目标后报 `BPF:Invalid string section`；第 1343 行 `bpfloader` exit 38；第 1346–1347 行 `reboot_on_failure`/`reboot,bpfloader-failed`。与 Round 30 的 `BPF:hdr_len not found` 相比，说明 `__start_BTF`/`__stop_BTF` 已生效，vmlinux BTF 头被解析，但在字符串段校验处失败。
- 根因：`include/uapi/linux/btf.h` 仍保留旧上限 `BTF_MAX_TYPE=0x0000ffff`、`BTF_MAX_NAME_OFFSET=0x0000ffff`。Linux v5.10 已通过上游 `a0791f0df7d212c245761538b17a9ea93607b667`（`bpf: fix BTF limits`）改为 `0x000fffff`/`0x00ffffff`；当前 vmlinux BTF 有 161378 个类型、串表 3849225 字节（总 `.BTF` 8536517 字节），`hdr->str_len - 1 > BTF_MAX_NAME_OFFSET` 必然触发 `Invalid string section`。
- 为什么 Round 31 没发现：该审计主要用参考分支 `lineage/qcom-sm8150-20` 做提交和文件比对；参考分支自身也没有 `a0791f0`（`include/uapi/linux/btf.h` 仍是旧值），所以漏掉了这个 pre-W1 BTF 提交。此前只检查了符号、BTF kind（1–15）和名称，未检查 UAPI 上限与 BTF 规模是否匹配。
- 修复：回移上游 `a0791f0` 为本地 `dadc662de462`（仅 `include/uapi/linux/btf.h` 2+/2-），保留原作者和 cherry-pick 信息，并加 `Signed-off-by`。随后对照 Linux v5.10 复核 `include/uapi/linux/btf.h`、`include/linux/btf.h`、`kernel/bpf/btf.c`、`kernel/bpf/sysfs_btf.c`：BTF 头剩余差异只有 `BTF_VAR_GLOBAL_EXTERN`（内核 BTF 校验仍只接受 static/global-allocated，工具侧头文件已有该枚举）和 `BTF_INT_OFFSET` 的等价括号；`btf.c` 其余差异为本树 4.14 适配或比 v5.10 更新的修复，不是缺失的 5.10 功能。
- 构建验证：build37 在 `.kernel-out-stage3-gki` 增量执行 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules`，rc=0（日志 `logs/stage3-build37-btf-limits.log`）；BTF/BTFIDS 成功（8 个同名警告），BTF 类型 161378、kind 最大 15、串表 3849225 字节边界校验通过，clang 静态断言新上限通过，vmlinux 无 `UND WEAK` 符号；本地提交已推送 `origin/stage3-bpf`。

## 5. Round 33 补充：宿主 pahole 1.25 生成重复 BTF 变量

- 用户用 `dadc662de462` 重刷后，pstore `logs/boot-failure-dadc662-20261226/console-ramoops-0` 第 1285–1288 行报 `BPF:Invalid offset`，bpfloader exit 38 后进入 recovery。
- 这不是缺失的内核回移提交：crDroid 预编译宿主 pahole v1.25 在 LTO 下把 `.data..percpu` 的 per-CPU 变量编码错，DATASEC 有 77 个重复/重叠条目（`mde_ref_count` 两次在 0x88，实际 `kde_ref_count` 在 0x8c）。内核 5.10 的 BTF 校验正确拒绝。
- 用 acmel/dwarves tag `v1.32`（libbpf 子模块 `dd92bef7`）构建 pahole v1.32，放在 `.stage3-bpf/tools/pahole-v1.32`；生成的 BTF 为 163375 个类型、233 个 `.data..percpu` 变量、无重复偏移。build38 强制重建 rc=0，BTF/BTFIDS 成功，vmlinux 无 `UND WEAK`；内核 HEAD 仍为 `dadc662de462`，未新增内核提交。
- 修复需要用户更新 crDroid 宿主 pahole 并强制重新生成 BTF；Agent 不修改 crDroid。参考分支没有启用 BTF/BPF_LSM，因此这条不构成参考分支上的缺失提交。
- 2026-12-26 参考范围复核（用户明确）：基线是 Pzqqt；主要参考是 `crdroidandroid/android_kernel_xiaomi_sm6150` 的 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考是其他社区仓库。本审计的 diff/提交对照使用次要参考 `refs/lineage/qcom-sm8150-20`。主参考配置复核：`17.0-sweet2` 的 `sweet_defconfig` 明确关闭 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`；`17.0` 和 `16.0-phoenix` 的 `vendor/sdmsteppe-perf_defconfig` + `vendor/phoenix.config` 也未启用（`DEBUG_INFO_BTF` Kconfig 默认 n），`BPF_SYSCALL`/`BPF_JIT` 启用；因此主参考不需要 vmlinux BTF/pahole，社区并不存在该问题的内核级修复。
- 2026-12-26 最终处理：用户决定按主参考关闭 vmlinux BTF/BPF_LSM（提交 `652ea03821b5`），`90ceddcb`、`a0791f0` 修复和 pahole v1.32 保留供以后重启；当前阶段不再把 vmlinux BTF/BPF_LSM 算入验收。详见 `docs/deferred.md` 和 `docs/status.md`。
