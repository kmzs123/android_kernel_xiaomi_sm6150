# 阶段 3 其他可选 5.10 BPF 特性候选分析报告

- 工作区：`/home/kmzs/DSH`；内核仓库：`/home/kmzs/DSH/android_kernel_xiaomi_sm6150`
- 源 ref：`refs/lineage/qcom-sm8150-20`（head `4a6b6ab5a1e4`）
- W1：`66beaaa3..1adbb9f8`，first-parent 非 merge 共 1662 个；W2：`f86aafff..9be6616473e5`，first-parent 非 merge 共 1062 个（`9be6616473e5` 是 OpenELA merge 端点，不在非 merge 列表；其 OpenELA 侧支不在本阶段）
- 当前 WIP：分支 `stage3-bpf`，HEAD `eb99854408e8`，基于 `f90ec5738ea6`；W1 候选前 230/958 已应用，7 个 W1 前基线、6 个编译闭环前置、20 个通用依赖已应用；工作树干净。W2 尚未开始。
- 作者检查：W1/W2 first-parent 非 merge 范围内 `git log --author=kmzs` 结果为空，0 个 kmzs123 作者提交；下表全部候选作者均非 kmzs123。
- 本报告只读分析；未执行 cherry-pick/checkout/apply_patch，未修改内核仓库源码。

## 0. 结论摘要

1. **这些“可选”特性并不独立于主清单，必须补齐，否则主清单会失败。**
   - media LIRC/BPF：W1 主清单有 `986d311d`(#663)、`8aa51c25`(#726)、`7cab608f`(#768)、`52b32e66`(#894)、`6eb195c6`(#1124) 直接修改 `drivers/media/rc/bpf-lirc.c` / `include/linux/bpf_lirc.h`；W2 主清单 `fa9fa820`(#391) 也改 `bpf-lirc.c`。若不做 LIRC 核心改造，这些提交会因文件不存在/上下文缺失而冲突（modify/delete）。
   - BPF_PRELOAD/iterators：W2 主清单已包含大部分 bpf_iter 提交（#350 起）；主清单 `a9435540`(#749) 修改 `kernel/bpf/preload/iterators/*`，而这些文件由不在主清单的 `4c720e21`(#572) 新增。因此至少 `4c720e21` + 迭代器前置必须补入。
   - bpfilter/UMD：W2 主清单 `fe3c9538`(#578)、`34b4217f`(#579) 修改 `include/linux/bpfilter.h`、`net/ipv4/bpfilter/sockopt.c`、`kernel/usermode_driver.c`；这些文件/API 由 W1 的 bpfilter 骨架和 UMD 系列建立。缺少 W1 bpfilter 或 UMD 链时，主清单在 #578/#579 会冲突。

2. **BPF_PRELOAD 模块本身当前不可构建（最关键的基础设施缺口）。**
   `kernel/bpf/preload/Makefile` 使用 `userprogs := bpf_preload_umd` / `userccflags`，但 W1/W2 树中不存在 kbuild `userprogs` 基础设施（全树只有该 Makefile 出现 `userprogs`，没有 `scripts/Makefile.userprogs` 或对应规则）。`CONFIG_BPF_PRELOAD_UMD=m` 时 `bpf_preload_umd` 无构建规则，`bpf_preload_umd_blob.o` 依赖会失败。**建议：导入源码，但先保持 `CONFIG_BPF_PRELOAD=n`（或至少 `CONFIG_BPF_PRELOAD_UMD=n`）；若要启用，需额外回移上游 kbuild userprogs 支持。** 迭代器核心（bpf_iter）不依赖 userprogs，仍可工作。

3. **bpfilter 源码可走现有 `hostprogs-y` 机制构建，但在 Clang/LLVM arm64 下需验证 UMH 目标。**
   W2 的 `0af62f85`(#586) 把 `HOSTCC := $(CC)`；当前 `.kernel-stage3-build.sh` 使用 `CC=clang` 且目标标志在 KBUILD 变量中，而 hostprogs 使用 HOSTCFLAGS/HOSTLDFLAGS，可能生成非 arm64 的 `bpfilter_umh`。`CONFIG_BPFILTER` 默认 n；建议先只导源码、不启用，单独验证后再决定。

4. **media LIRC/BPF 可用，但有 Pzqqt 驱动适配点。**
   基线 `lirc_dev.c`/`rc-core-priv.h`/`include/media/lirc_dev.h`/`include/media/rc-core.h` 与参考 W1 前一致；LIRC kAPI 改造可顺序套用。唯一明确的 Pzqqt 分叉是 `drivers/media/rc/ir-spi.c`：Pzqqt 的 Xiaomi/MI 11 版仍 `#include "media/lirc_dev.h"`（`CONFIG_IR_SPI=y`），而 `5054fc2c` 会删除该头。它只用 `LIRC_SET_SEND_MODE`（来自 `uapi/linux/lirc.h`），**手工删除该 include 即可**，不需要替换整个驱动。W1 中基于参考分支新式 rc-core ir-spi 的 `d7dfc9d9`/`915d6a0d`/`c101b5e6` 不能套用到 Pzqqt 版本。
   另外参考树在 W1 起点先做了 `4f3087cd`（回退 30+ 个 Android stable media/rc 修复），我们的基线没有；因此 LIRC 核心 commit 在 `rc-main.c`/`ir-lirc-codec.c` 有上下文差异，需按 hunk 解决。不建议导入 `4f3087cd`（会回退安全修复，且属于无关 media 大块）。

5. **架构 JIT 是低风险可选项。** 非 arm64 的 x86/powerpc/s390 提交在 phoenix（arm64）构建中不编译；建议全收以保“尽量完整 5.10”的源码完整性。注意 W2 主清单里的 x86 JIT 相关核心提交（如 BPF trampoline、dispatcher、MODIFY_RETURN、sleepable 等）在 x86 构建上依赖这些 arch-only 前置；arm64 构建不受影响。arm64 JIT 提交（`fbafccce`、`8b0c8171`、`21722db` 等）本来就在主清单/已应用。

6. **tools/docs 只有 7 个纯提交新增；其余是核心提交附带 tools/UAPI 同步。** 不要把“同时改内核核心代码”的提交当作纯 tools/docs 重复导入。`tools/lib/bpf` 同步（W2 #366 `2487db13`）和 tools bpf uapi 同步（W2 #175 `6ef2686a`）是 BPF_PRELOAD 构建（libbpf skeleton API）的前置。

7. **排除**：纯 treewide/SPDX/格式转换、W1 media/rc 无关驱动回移（约 153 个 rc/lirc 路径提交中的绝大多数）、`4f3087cd` 整块回退、OpenELA merge 及其侧支。作者 kmzs123：0 个。

8. **新增数量**：本报告的新候选（不在 `w1-candidates.txt`/`w2-candidates.txt`）共 **68 个 W1 + 43 个 W2**；已写入 `optional-other-w1.txt` / `optional-other-w2.txt`（每行一个完整 hash，按源 first-parent 顺序，可直接与主清单按 hash 去重合并）。另有 15 个 W1 / 77 个 W2 已在原候选清单或当前分支中，列在下表供核对，不重复写入 txt。

## 1. 方法、状态与文件说明

- 候选来源：W1/W2 first-parent 非 merge；用 `git log --first-parent --no-merges --reverse` 取源序；对每个候选查 `diff-tree --name-only`、`git show -s`、作者/主题。
- 状态定义：
  - **已应用（原候选）**：在 `w1/w2-candidates` 中，且当前 `stage3-bpf` 历史已有该原提交的 cherry-pick（通过 `(cherry picked from commit <hash>)` 识别）。
  - **原候选**：在 `w1-candidates.txt`/`w2-candidates.txt` 中，但当前分支尚未应用。
  - **新候选（原 union 已含）**：在 `w1-union.txt`/`w2-union.txt` 中但被原过滤排除（如可选路径、bpfilter_subject、bpf_preload），未进入候选清单。
  - **新候选（union 未含）**：原 union 过滤完全未覆盖（如部分 UMD/UMH 提交、完整 LIRC kAPI 改造链），由本报告补入。
- 分组：`shared_umd`（UMD/UMH 共享支撑）、`bpfilter`、`preload_iter`（BPF_PRELOAD + bpf_iter）、`lirc`（media LIRC/BPF）、`archjit`（x86/其它架构 JIT）、`tools`（纯 tools/docs）。
- `optional-other-w1.txt` / `optional-other-w2.txt`：**只含新候选**（不在原候选清单的提交），按源序；不重复列原候选/已应用条目。合并建议：把 txt 中的 hash 并入主 W1/W2 计划后，按源 first-parent 顺序排序（或用 `git log --first-parent --no-merges --reverse --format=%H` + 集合过滤自然得到源序）。
- 完整候选（含原候选/已应用）见表；报告中的“新候选”行在 txt 中有对应 hash。

## 2. 与主清单的强制耦合（CAND 提交触及可选特性文件）

下表来自 W1/W2 的 `w1-candidates.txt`/`w2-candidates.txt`（即原候选清单）中、文件路径触及这些可选特性路径的提交。它们当前大多尚未应用（W1 只到 #230），所以必须在主清单执行到对应位置之前补齐其可选文件/API 前置。

| 源序 | 完整 hash | 作者 | 触及特性 | 状态 | 主题 |
| --- | --- | --- | --- | --- | --- |
| W1#663 | `986d311d7f5dac693c1dc1dcd26bb276840aa772` | Sean Young | LIRC | 原候选 | BACKPORT: media: rc: introduce BPF_PROG_LIRC_MODE2 |
| W1#726 | `8aa51c25a79f5ea347db7852904b9cacec26065a` | Sean Young | LIRC | 原候选 | UPSTREAM: bpf: fix attach type BPF_LIRC_MODE2 dependency wrt CONFIG_CGROUP_BPF |
| W1#768 | `7cab608fd88c2988452fc42f638073b70de6efdd` | Roman Gushchin | LIRC | 原候选 | UPSTREAM: bpf: extend bpf_prog_array to store pointers to the cgroup storage |
| W1#894 | `52b32e66544fd807ec696bf4fc0044b7d0722adf` | Maciej Żenczykowski | LIRC | 原候选 | BACKPORT: bpf: add bpf_ktime_get_boot_ns() |
| W1#1124 | `6eb195c6353fd8e6e1fec40433a5bb414ac706ff` | Alban Crequy | LIRC | 原候选 | UPSTREAM: bpf: add map helper functions push, pop, peek in more BPF programs |
| W2#333 | `b40d96d949b33cf7ba082cc96ad86e3b21981acf` | Christoph Hellwig | UMH | 原候选 | BACKPORT: sysctl: pass kernel pointers to ->proc_handler |
| W2#350 | `eccb9fe5ebf09ac6709e10d3648a366bd468eba0` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement an interface to register bpf_iter targets |
| W2#351 | `7b56d73e00dcdd65c801638bd828b44f39d096ba` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Allow loading of a bpf_iter program |
| W2#352 | `00c559329e32aa5e15660f993b568c143e07adfe` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Support bpf tracing/iter programs for BPF_LINK_CREATE |
| W2#353 | `7e1b3d298dee727600061d6b3edc5fc56016401e` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Support bpf tracing/iter programs for BPF_LINK_UPDATE |
| W2#354 | `dad01b9112564137ff30bd6f8a43211c9f5319c2` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement bpf_seq_read() for bpf iterator |
| W2#355 | `1bcdea452ec450d66d45a172728fb4843f73b199` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Create anonymous bpf iterator |
| W2#356 | `a0e6f4665bcc1c801c55f44db5b5a97927d4e21e` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Create file bpf iterator |
| W2#357 | `82c8fc79d3f446f56e642ef0c99b4f0fa19db770` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement common macros/helpers for target iterators |
| W2#358 | `984fdb9362cce77ae0deac5cc81816eb0356f557` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Add bpf_map iterator |
| W2#360 | `d682f0df83f760c435ca2fd3c9cc4ced30967047` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Add task and task/file iterator targets |
| W2#370 | `60afc48f3341dc66a59c8ba82c79fed47e6178c4` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Add comments to interpret bpf_prog return values |
| W2#372 | `d757bd3baad3b06a26d385bf0ac992b95a4de409` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: net: Refactor bpf_iter target registration |
| W2#373 | `810fb960ee0ee4a3b1eca721ae6b5e80399cf7b6` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Change func bpf_iter_unreg_target() signature |
| W2#374 | `ba0a9d6543a17dfe6c2dcd184e464c87da659cd5` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Enable bpf_iter targets registering ctx argument types |
| W2#378 | `c6646403cb6a1c047f3b501f392806ab917d4347` | Andrii Nakryiko | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Fix bpf_iter's task iterator logic |
| W2#391 | `fa9fa8203617c77849bd30599b0af5bef6c0b45a` | Alexei Starovoitov | LIRC | 原候选 | BACKPORT: bpf: Implement CAP_BPF |
| W2#520 | `3bd7bc7bf060ed3b20b359cd4ef4e0347396db31` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: net: Use precomputed btf_id for bpf iterators |
| W2#521 | `27263f503c71f8aac8d5636dabcb8b29d1d781cf` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Fix pos computation for bpf_iter seq_ops->start() |
| W2#522 | `a771c1c652bf7b7a9346c700ba0b534cca99599f` | Alexei Starovoitov | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Add bpf_prog iterator |
| W2#523 | `0781f5ef4f3a3d2230ebea8792482dc04a0f271a` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Refactor bpf_iter_reg to have separate seq_info member |
| W2#524 | `abd13295d6f2635d9c0bba3e7c410a58562acbb3` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Refactor to provide aux info to bpf_iter_init_seq_priv_t |
| W2#526 | `fa3e3cf1ab9acf30e9990fa639293053a3fd8f1c` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement bpf iterator for map elements |
| W2#527 | `226f9768b7b9e61092ca0b36c2b394f596ff1aaa` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement bpf iterator for hash maps |
| W2#528 | `27bea31492118f20f295d331f12f72781ef580d3` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement bpf iterator for array maps |
| W2#564 | `e0d8836e34f26617560399b1d05e4902a957fde5` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Change uapi for bpf iterator map elements |
| W2#568 | `96fd804acebf89689caff182a5ca161ae85a22a2` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Use get_file_rcu() instead of get_file() for task_file iterator |
| W2#569 | `7f433b4455f8365695bc33bf37b5d0d2a288ad7a` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Fix a rcu_sched stall issue with bpf task/task_file iterator |
| W2#570 | `20dca7fd03ac7faca360fa691a3e56920fdde97c` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Avoid visit same object multiple times |
| W2#578 | `fe3c9538f2f3921b5f195fe5928f6b179cd7531d` | Eric W. Biederman | BPFILTER, UMD, UMH | 原候选 | BACKPORT: umh: Separate the user mode driver and the user mode helper support |
| W2#579 | `34b4217f56a9f97e03abe2a6c273085972634dc1` | Eric W. Biederman | BPFILTER, UMD | 原候选 | UPSTREAM: umd: For clarity rename umh_info umd_info |
| W2#590 | `e305855c6c0a9e408f7a6b96d2e561851ed1d13d` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement link_query for bpf iterators |
| W2#591 | `10bca7f9b873c3eecc89a72541b59bb885e26c5a` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Implement link_query callbacks in map element iterators |
| W2#686 | `eddb02ed84d1df1537b700dde2ca04c27e7061d7` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Avoid iterating duplicated files for task_file iterator |
| W2#746 | `f864ae942d02bb157e860ba57a4cc8b56b26b6b9` | Alan Maguire | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Bump iter seq size to support BTF representation of large data structures |
| W2#749 | `a943554028a5bbd6d0c0c2345aaf11178859b07b` | Toke Høiland-Jørgensen | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Move prog->aux->linked_prog and trampoline into bpf_link on attach |
| W2#825 | `fe91eea0004939fe25337acccfca72f9794e7a25` | Song Liu | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Simplify task_file_seq_get_next() |
| W2#826 | `733d0149d206ab33be04252fbb1d9ce372ff01ae` | Jonathan Lemon | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Save correct stopping point in file seq iteration |
| W2#837 | `ba0e51db691297ef043a398e5c44a7e6e9f1022b` | Yonghong Song | PRELOAD_ITER | 原候选 | UPSTREAM: bpf: Fix an unitialized value in bpf_iter |

> 说明：W1 的 `986d311d`(#663) 本身在 LIRC 前置 `5054fc2c` 之后，所以只要把 §3.4 的 LIRC 核心链按源序插入，主清单到 #663 时即可应用。W2 的 `fe3c9538`(#578)、`34b4217f`(#579) 在 UMD 链内，需补 §3.1 的 UMD 前置。`4c720e21`(#572) 是 `a9435540`(#749) 的前置，但自身不在主清单。
> `b40d96d9`(#333, W2) 是通用 sysctl 转换（触及 kernel/umh.c 一行），属于主清单的通用依赖，不是本组候选；不要因它把 sysctl 大块归入 BPF 可选特性。

## 3. 候选清单（按分组，含原候选与新候选）

### 3.1 UMD/UMH 共享支撑（BPF_PRELOAD 与 bpfilter 前置）

共 15 项。W1 提供 `fork_usermode_blob()` 和 UMH 基础；W2 把用户态驱动（UMD）从 UMH 拆出并改名为 `usermode_driver.c`、`fork_usermode_driver()`。`fe3c9538`/`34b4217f` 已在主清单；其余需补。`CONFIG_USERMODE_DRIVER` 由 `kernel/bpf/preload/Kconfig`（`b859dafb`）定义，`BPFILTER` 在其后 `select USERMODE_DRIVER`；如果只导入 bpfilter 而不导入 `b859dafb`，`USERMODE_DRIVER` 符号未定义。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W1#462 | `0723b03a2c91b1596dfe10d6a386af7ebe979315` | Alexei Starovoitov | UPSTREAM: umh: introduce fork_usermode_blob() helper | 新候选（union 未含） | 必需（UMD/UMH 共享）；fork_usermode_blob()；bpfilter 骨架 463 的前置；写入 optional-other-w1.txt |
| W1#1646 | `8d787883e7525d9c598aae6c0ea1505430ed8c9f` | Olivier Brunel | UPSTREAM: umh: Add command line to user mode helpers | 新候选（union 未含） | 必需（UMD/UMH 共享）；umh cmdline；W2 UMD 改名/转换依赖；写入 optional-other-w1.txt |
| W1#1647 | `0ec8331ea7728ab2d28f07d325952d948e7b17b3` | Alexei Starovoitov | UPSTREAM: umh: fix race condition | 新候选（union 未含） | 必需（UMD/UMH 共享）；UMH race 修复；写入 optional-other-w1.txt |
| W1#1648 | `a3babbf4c212d5fec81b7ca4ed5273fa2d91e824` | Taehee Yoo | BACKPORT: umh: add exit routine for UMH process | 新候选（union 未含） | 必需（UMD/UMH 共享）；umh exit 回调；bpfilter cleanup 依赖；写入 optional-other-w1.txt |
| W2#573 | `681fab1bb3f5ca57d8fb308bb4223976a3f2ebd1` | Vincent Minet | UPSTREAM: umh: fix memory leak on execve failure | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#574 | `42292e00148a96b70f86d63103d055801a2bcd07` | Eric W. Biederman | BACKPORT: umh: Capture the pid in umh_pipe_setup | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#575 | `4badb2cb0935dc5132b9bb1eb68368ca0199436c` | Eric W. Biederman | UPSTREAM: umh: Rename the user mode driver helpers for clarity | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#576 | `e506508b1b44cf146fd5e0dbbc949d6ff13dd3dd` | Eric W. Biederman | UPSTREAM: umh: Remove call_usermodehelper_setup_file. | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#577 | `64c7cbc58a2a708e4f88f2997c633853dd05d618` | Eric W. Biederman | UPSTREAM: umh: Move setting PF_UMH into umh_pipe_setup | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#578 | `fe3c9538f2f3921b5f195fe5928f6b179cd7531d` | Eric W. Biederman | BACKPORT: umh: Separate the user mode driver and the user mode helper support | 原候选 | 必需（UMD/UMH 共享）；主清单已有，不写入 optional-other txt |
| W2#579 | `34b4217f56a9f97e03abe2a6c273085972634dc1` | Eric W. Biederman | UPSTREAM: umd: For clarity rename umh_info umd_info | 原候选 | 必需（UMD/UMH 共享）；主清单已有，不写入 optional-other txt |
| W2#580 | `bbc43c29fb22831a56859729e8a26bbd30d48045` | Eric W. Biederman | UPSTREAM: umd: Rename umd_info.cmdline umd_info.driver_name | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#581 | `80e6986b3174b6ef9dafb8ef696839a163412485` | Eric W. Biederman | UPSTREAM: umd: Transform fork_usermode_blob into fork_usermode_driver | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#583 | `3805fa8d809d87ed55b35759ad63b89207f1a8da` | Eric W. Biederman | UPSTREAM: umd: Track user space drivers with struct pid | 新候选（union 未含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |
| W2#842 | `bf262efeca7a9264fc6ccdb221eaf8acfa58feb4` | Zqiang | UPSTREAM: bpf: Fix umd memory leak in copy_process() | 新候选（原 union 已含） | 必需（UMD/UMH 共享）；写入 optional-other-w2.txt |

### 3.2 BPF_PRELOAD 与 bpf_iter

共 59 项。bpf_iter 是 5.10 的 kernel/bpf 功能，主清单已含大多数（#350–#378、#520–#528、#563–#591、#686–#751 等），但前置/后续有缺口。BPF_PRELOAD 模块（`4c720e21`、`b859dafb`、`1d665482`、`3cabd735`、`ddd3744a`、`abd008cc`）不在原候选清单。**注意 `userprogs` kbuild 缺口（§0/§6）**：`CONFIG_BPF_PRELOAD_UMD` 不能直接启用。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W2#350 | `eccb9fe5ebf09ac6709e10d3648a366bd468eba0` | Yonghong Song | UPSTREAM: bpf: Implement an interface to register bpf_iter targets | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#351 | `7b56d73e00dcdd65c801638bd828b44f39d096ba` | Yonghong Song | UPSTREAM: bpf: Allow loading of a bpf_iter program | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#352 | `00c559329e32aa5e15660f993b568c143e07adfe` | Yonghong Song | UPSTREAM: bpf: Support bpf tracing/iter programs for BPF_LINK_CREATE | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#353 | `7e1b3d298dee727600061d6b3edc5fc56016401e` | Yonghong Song | UPSTREAM: bpf: Support bpf tracing/iter programs for BPF_LINK_UPDATE | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#354 | `dad01b9112564137ff30bd6f8a43211c9f5319c2` | Yonghong Song | UPSTREAM: bpf: Implement bpf_seq_read() for bpf iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#355 | `1bcdea452ec450d66d45a172728fb4843f73b199` | Yonghong Song | UPSTREAM: bpf: Create anonymous bpf iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#356 | `a0e6f4665bcc1c801c55f44db5b5a97927d4e21e` | Yonghong Song | UPSTREAM: bpf: Create file bpf iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#357 | `82c8fc79d3f446f56e642ef0c99b4f0fa19db770` | Yonghong Song | UPSTREAM: bpf: Implement common macros/helpers for target iterators | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#358 | `984fdb9362cce77ae0deac5cc81816eb0356f557` | Yonghong Song | UPSTREAM: bpf: Add bpf_map iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#360 | `d682f0df83f760c435ca2fd3c9cc4ced30967047` | Yonghong Song | UPSTREAM: bpf: Add task and task/file iterator targets | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#361 | `493b99136dcaa8b2d12275d4ddb81ecd6fd7def9` | Yonghong Song | UPSTREAM: bpf: Add PTR_TO_BTF_ID_OR_NULL support | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#363 | `a49689de192feb7b062eb732ae17be9a041b0d26` | Yonghong Song | UPSTREAM: bpf: Add bpf_seq_printf and bpf_seq_write helpers | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#369 | `fdd9912900a401700a32a3871581c88426a674f9` | Yonghong Song | UPSTREAM: bpf: Change btf_iter func proto prefix to "bpf_iter_" | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#370 | `60afc48f3341dc66a59c8ba82c79fed47e6178c4` | Yonghong Song | UPSTREAM: bpf: Add comments to interpret bpf_prog return values | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#371 | `503b2e2d40aafe531dd3ce0ee86bff4d27e16f12` | Yonghong Song | BACKPORT: net: bpf: Add netlink and ipv6_route bpf_iter targets | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#372 | `d757bd3baad3b06a26d385bf0ac992b95a4de409` | Yonghong Song | UPSTREAM: bpf: net: Refactor bpf_iter target registration | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#373 | `810fb960ee0ee4a3b1eca721ae6b5e80399cf7b6` | Yonghong Song | UPSTREAM: bpf: Change func bpf_iter_unreg_target() signature | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#374 | `ba0a9d6543a17dfe6c2dcd184e464c87da659cd5` | Yonghong Song | UPSTREAM: bpf: Enable bpf_iter targets registering ctx argument types | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#378 | `c6646403cb6a1c047f3b501f392806ab917d4347` | Andrii Nakryiko | UPSTREAM: bpf: Fix bpf_iter's task iterator logic | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#392 | `fe9b36963b8f527a0e4434db20ed38752b6049e7` | Daniel Borkmann | UPSTREAM: bpf: Fix check_return_code to only allow [0,1] in trace_iter progs | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#515 | `695069e9ef166e8522243d24f6826b3c0ca30d87` | Yonghong Song | UPSTREAM: bpf: Make btf_sock_ids global | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#516 | `238880290a3817b5bd142d30a639eb7016eaa362` | Yonghong Song | BACKPORT: net: bpf: Add bpf_seq_afinfo in tcp_iter_state | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#517 | `1d9c7a32bf4cb0eedd12ec17d735bad2f18eabef` | Yonghong Song | BACKPORT: net: bpf: Implement bpf iterator for tcp | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#518 | `47096c0ee54955e64c96ecbc530882f99158576d` | Yonghong Song | BACKPORT: net: bpf: Add bpf_seq_afinfo in udp_iter_state | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#519 | `08d7ef1f53cfdaf1ee16ca0de4f89a0e430aa573` | Yonghong Song | BACKPORT: net: bpf: Implement bpf iterator for udp | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#520 | `3bd7bc7bf060ed3b20b359cd4ef4e0347396db31` | Yonghong Song | UPSTREAM: bpf: net: Use precomputed btf_id for bpf iterators | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#521 | `27263f503c71f8aac8d5636dabcb8b29d1d781cf` | Yonghong Song | UPSTREAM: bpf: Fix pos computation for bpf_iter seq_ops->start() | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#522 | `a771c1c652bf7b7a9346c700ba0b534cca99599f` | Alexei Starovoitov | UPSTREAM: bpf: Add bpf_prog iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#523 | `0781f5ef4f3a3d2230ebea8792482dc04a0f271a` | Yonghong Song | UPSTREAM: bpf: Refactor bpf_iter_reg to have separate seq_info member | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#524 | `abd13295d6f2635d9c0bba3e7c410a58562acbb3` | Yonghong Song | UPSTREAM: bpf: Refactor to provide aux info to bpf_iter_init_seq_priv_t | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#525 | `7f44ed0d185c09cdbdcb084e705799e4e7e877b8` | Yonghong Song | UPSTREAM: bpf: Support readonly/readwrite buffers in verifier | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#526 | `fa3e3cf1ab9acf30e9990fa639293053a3fd8f1c` | Yonghong Song | UPSTREAM: bpf: Implement bpf iterator for map elements | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#527 | `226f9768b7b9e61092ca0b36c2b394f596ff1aaa` | Yonghong Song | UPSTREAM: bpf: Implement bpf iterator for hash maps | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#528 | `27bea31492118f20f295d331f12f72781ef580d3` | Yonghong Song | UPSTREAM: bpf: Implement bpf iterator for array maps | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#563 | `5add0e33d3a0449230e7a67da4b4e2fa9919b6da` | Yonghong Song | UPSTREAM: bpf: Implement bpf iterator for sock local storage map | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#564 | `e0d8836e34f26617560399b1d05e4902a957fde5` | Yonghong Song | UPSTREAM: bpf: Change uapi for bpf iterator map elements | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#568 | `96fd804acebf89689caff182a5ca161ae85a22a2` | Yonghong Song | UPSTREAM: bpf: Use get_file_rcu() instead of get_file() for task_file iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#569 | `7f433b4455f8365695bc33bf37b5d0d2a288ad7a` | Yonghong Song | UPSTREAM: bpf: Fix a rcu_sched stall issue with bpf task/task_file iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#570 | `20dca7fd03ac7faca360fa691a3e56920fdde97c` | Yonghong Song | UPSTREAM: bpf: Avoid visit same object multiple times | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#572 | `4c720e21bb8917ebdf3b104b5e20e0b8a036c797` | Alexei Starovoitov | UPSTREAM: bpf: Add BPF program and map iterators as built-in BPF programs. | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；iterators 内置程序/skel；a943554（W2#749）前置；写入 optional-other-w2.txt |
| W2#588 | `b859dafb209181f775f46b5caee2e379c157e6fe` | Alexei Starovoitov | BACKPORT: bpf: Add kernel module with user mode driver that populates bpffs. | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；BPF_PRELOAD 模块/Kconfig；依赖 4c720e21、UMD；需 userprogs；写入 optional-other-w2.txt |
| W2#590 | `e305855c6c0a9e408f7a6b96d2e561851ed1d13d` | Yonghong Song | UPSTREAM: bpf: Implement link_query for bpf iterators | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#591 | `10bca7f9b873c3eecc89a72541b59bb885e26c5a` | Yonghong Song | UPSTREAM: bpf: Implement link_query callbacks in map element iterators | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#658 | `abd008cc444ec415565098f701ac6553b94de00f` | Alexei Starovoitov | UPSTREAM: bpf: Disallow BPF_PRELOAD in allmodconfig builds | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；BPF_PRELOAD 在 allmodconfig 下禁用；写入 optional-other-w2.txt |
| W2#671 | `7a880b11ba777de3948bdd489dd65b98ad888077` | Yonghong Song | UPSTREAM: bpf: Make bpf_link_info.iter similar to bpf_iter_link_info | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#686 | `eddb02ed84d1df1537b700dde2ca04c27e7061d7` | Yonghong Song | UPSTREAM: bpf: Avoid iterating duplicated files for task_file iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#687 | `fed2461deca1942c91f7a9b0d5ff0f3420cd75be` | Yonghong Song | UPSTREAM: bpf: Do not use bucket_lock for hashmap iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#739 | `eb54ffe84e6fcaaf99ce1fd57d7138031bb9d86e` | Lorenz Bauer | UPSTREAM: bpf: sockmap: Enable map_update_elem from bpf_iter | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#746 | `f864ae942d02bb157e860ba57a4cc8b56b26b6b9` | Alan Maguire | UPSTREAM: bpf: Bump iter seq size to support BTF representation of large data structures | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#748 | `1d665482175cd9f37a2afaf4eb0e81caac1dd3db` | Toke Høiland-Jørgensen | UPSTREAM: bpf/preload: Make sure Makefile cleans up after itself, and add .gitignore | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；BPF_PRELOAD Makefile/.gitignore 清理；写入 optional-other-w2.txt |
| W2#749 | `a943554028a5bbd6d0c0c2345aaf11178859b07b` | Toke Høiland-Jørgensen | UPSTREAM: bpf: Move prog->aux->linked_prog and trampoline into bpf_link on attach | 原候选 | 必需（iterators/前置）；主清单 W2#749；更新 iterators 适配 bpf_link；主清单已有，不写入 optional-other txt |
| W2#815 | `7c1a04eeb85d9729a88626848a98c9ebeb0cae3c` | Martin KaFai Lau | UPSTREAM: bpf: Enforce id generation for all may-be-null register type | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#817 | `3cabd7350dcfedd5ab06f79ab3d10a05b29a59ec` | Randy Dunlap | UPSTREAM: bpf: BPF_PRELOAD depends on BPF_SYSCALL | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；BPF_PRELOAD 依赖 BPF_SYSCALL；写入 optional-other-w2.txt |
| W2#825 | `fe91eea0004939fe25337acccfca72f9794e7a25` | Song Liu | UPSTREAM: bpf: Simplify task_file_seq_get_next() | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#826 | `733d0149d206ab33be04252fbb1d9ce372ff01ae` | Jonathan Lemon | UPSTREAM: bpf: Save correct stopping point in file seq iteration | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#833 | `ddd3744a1662002618275cf4fce2944d424d0fa5` | Quentin Monnet | UPSTREAM: bpf, preload: Fix build when $(O) points to a relative path | 新候选（原 union 已含） | 功能实现（BPF_PRELOAD；当前不可构建）；BPF_PRELOAD 相对 O= 构建修复；写入 optional-other-w2.txt |
| W2#837 | `ba0e51db691297ef043a398e5c44a7e6e9f1022b` | Yonghong Song | UPSTREAM: bpf: Fix an unitialized value in bpf_iter | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#904 | `7b340779fc5fd1b5ddda3b3538342e7f377daae7` | Hou Tao | UPSTREAM: bpf: Acquire map uref in .init_seq_private for array map iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |
| W2#905 | `464e07d4f6f45845cbbd94cb6ff35950e2658acf` | Hou Tao | UPSTREAM: bpf: Acquire map uref in .init_seq_private for hash map iterator | 原候选 | 必需（iterators/前置）；主清单已有，不写入 optional-other txt |

### 3.3 bpfilter

共 16 项（不含 §3.1 共享 UMD）。W1 骨架和修复在 #463/#757/#1649–#1657；W2 构建修复在 #582/#584–#587。依赖：`0723b03a` → `fd3c7746`；W1 `#1646–#1648` UMH → `#1649+` bpfilter 修复；W2 UMD 链 → `fed51ca2`/bpfilter 提交。bpfilter 的 Kconfig 默认 n；源码导入不影响 arm64 构建。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W1#463 | `fd3c77464bc29d0d4c8acdaa27217b96179649a4` | Alexei Starovoitov | UPSTREAM: net: add skeleton of bpfilter kernel module | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；bpfilter 骨架；依赖 0723b03；写入 optional-other-w1.txt |
| W1#757 | `bbd59ae5073c251fc2bea9503f61b051451e4421` | YueHaibing | UPSTREAM: bpfilter: Fix mismatch in function argument types | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1649 | `b29c06bb698d5e4f61a373d1854a2b056fef9dee` | Arnd Bergmann | UPSTREAM: bpfilter: fix building without CONFIG_INET | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1650 | `89540ab36e455dee5062827290a5150ffbe43296` | Alexei Starovoitov | UPSTREAM: bpfilter: fix race in pipe access | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1651 | `821a3fd81c6da32d19a797784ba5762c0b10f8df` | Masahiro Yamada | BACKPORT: bpfilter: include bpfilter_umh in assembly instead of using objcopy | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1652 | `e0a9cb2c5010725b0b392fcc0c49e44673c52aac` | Shanthosh RK | UPSTREAM: net: bpfilter: Fix type cast and pointer warnings | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1653 | `9a70f5d8164e5efeae1b136c8039a4d806ec0be1` | Taehee Yoo | UPSTREAM: net: bpfilter: use get_pid_task instead of pid_task | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1654 | `2da90d655537410a6dc673a586c4776f615e5150` | Eric W. Biederman | UPSTREAM: signal/bpfilter: Fix bpfilter_kernl to use send_sig not force_sig | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1655 | `92eea58c980ce5b04bd085602efdd88ce1d5556e` | Taehee Yoo | UPSTREAM: net: bpfilter: use cleanup callback to release umh_info | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1656 | `45a828d807d9f9f2127f64b1129b129ffd0c7b0f` | Taehee Yoo | UPSTREAM: net: bpfilter: restart bpfilter_umh when error occurred | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W1#1657 | `40037adc9795d4f3a0516b892b565a432c67bedd` | Taehee Yoo | UPSTREAM: net: bpfilter: disallow to remove bpfilter module while being used | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w1.txt |
| W2#582 | `fed51ca255a573199c6bcf88a2ed2990451b1e40` | Alexei Starovoitov | UPSTREAM: bpfilter: fix build dependency | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w2.txt |
| W2#584 | `650c879bba060cf3e9e6a6fe39af47d112635b7e` | Jakub Kicinski | UPSTREAM: bpfilter: don't pass O_CREAT when opening console for debug | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w2.txt |
| W2#585 | `dabe6689da2691d74605dc8e6b92e15eee6cf677` | YueHaibing | UPSTREAM: bpfilter: fix a build err | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w2.txt |
| W2#586 | `0af62f853e5e2d7be16b87690c3782c4a625b385` | Alexei Starovoitov | UPSTREAM: bpfilter: switch to CC from HOSTCC | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w2.txt |
| W2#587 | `7d4e9d4ec3feb3a47c742a4719704904f8b03975` | Matteo Croce | UPSTREAM: bpfilter: ignore binary files | 新候选（原 union 已含） | 必需（bpfilter 功能/构建）；写入 optional-other-w2.txt |

### 3.4 media LIRC/BPF

共 54 项。包含：
- LIRC kAPI/rc-core 改造链（`lirc_dev`/`ir-lirc-codec`/`rc-core-priv.h`/`include/media/lirc_dev.h` 等，W1 #497–#606）：BPF 提交 `986d311d` 的上下文依赖（`struct lirc_fh`、`lirc_fops`、`ir_lirc_raw_event`、`lirc_bpf_run` 等）；
- BPF 功能/修复：`986d311d`、`bc6308ab`、`57370f00`、`114a1619`、`8aa51c25`（配置依赖）、W2 `fa9fa820`（CAP_BPF）；
- LIRC 文档：`fbe18fa3`、`a7c5aa62`（可选）；
- 与主清单交叉的核心提交：`7cab608f`、`52b32e66`、`6eb195c6`、`8aa51c25`、`fa9fa820`。
- 不包含：W1 media/rc 驱动回移、SPDX/格式提交、`4f3087cd` 整块回退。

**严格必需 vs 可选**：LIRC kAPI 核心链（#497–#585，含 `2e436301` 删除旧 lirc_zilog、`5054fc2c` 删除旧头）与 BPF 功能/修复为编译或功能必需；#596–#606 为同块 LIRC 核心修复（建议随链保留，但非 `986d311d` 编译所必需）；#580/#590 仅为文档（可选）；#1387/#ca86 为 lirc_zilog 过渡更新（随后由 #563 删除，随链保留即可）。

**Pzqqt 适配点**：`CONFIG_IR_SPI=y`；Pzqqt `drivers/media/rc/ir-spi.c` 只 include `media/lirc_dev.h` 并用 `LIRC_SET_SEND_MODE`；`5054fc2c` 删除该头后需手工删 include（或保留空兼容头）。参考分支的 rc-core 版 ir-spi（W1 的 `d7dfc9d9`/`915d6a0d`/`c101b5e6`）不适用于 Pzqqt 的 Xiaomi 驱动，已排除。基线 `rc-main.c`/`ir-lirc-codec.c` 与参考 W1 前（已做 `4f3087cd` 回退）有差异，LIRC 核心 cherry-pick 可能需 hunk 适配。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W1#497 | `def5c1d34573469dc1dae1652bd405651128b6a2` | David Härdeman | UPSTREAM: [media] media: lirc_dev: clarify error handling | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#498 | `056b57767057ecbcd9edd81a3bc9b0e24fade272` | David Härdeman | UPSTREAM: [media] media: lirc_dev: remove support for manually specifying minor number | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#499 | `0fc148759dd2c0f73ec45563577dbc4e7d4e96b5` | David Härdeman | UPSTREAM: [media] media: lirc_dev: use cdev_device_add() helper function | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#500 | `8f9dd04f923547f1dfe330bb01fc75e0f532ac5e` | David Härdeman | UPSTREAM: [media] media: lirc_dev: make better use of file->private_data | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#501 | `84f7e0eb608371269ad99815fb22613fb3b70f7f` | David Härdeman | UPSTREAM: [media] media: lirc_dev: make chunk_size and buffer_size mandatory | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#502 | `fa6b1218ac8434a4772840cc6877e4ede16258e0` | David Härdeman | UPSTREAM: [media] media: lirc_dev: change irctl->attached to be a boolean | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#503 | `6735f66749657d8cf67e801477aaa9eebdec7e5d` | David Härdeman | UPSTREAM: [media] media: lirc_dev: sanitize locking | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#504 | `53115c94e8b87df21e28b818fe4f9ecc0b6a919e` | David Härdeman | UPSTREAM: [media] media: lirc_dev: use an IDA instead of an array to keep track of registered devices | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#505 | `eeb96d176aaccec3df03f9fbcb1aae3c9e17ed5e` | David Härdeman | UPSTREAM: [media] media: rename struct lirc_driver to struct lirc_dev | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#506 | `979cd113d8ff0b26954099131bc8c070eb05ccc0` | David Härdeman | UPSTREAM: [media] media: lirc_dev: introduce lirc_allocate_device and lirc_free_device | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#507 | `1387e36059616373e0e69a2de850a0d903664ee2` | David Härdeman | UPSTREAM: [media] media: lirc_zilog: add a pointer to the parent device to struct IR | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#508 | `ca8645be7ad6598fdde9ed19653aeb51f6e8350e` | David Härdeman | UPSTREAM: [media] media: lirc_zilog: use a dynamically allocated lirc_dev | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#509 | `9e316c4dac0046a0691999a7a44a42c13dbc1c63` | David Härdeman | UPSTREAM: [media] media: lirc_dev: merge struct irctl into struct lirc_dev | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#535 | `34511969aeda239e23607806f661b794afa45983` | David Härdeman | UPSTREAM: media: lirc_dev: remove min_timeout and max_timeout | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#563 | `2e436301cea47decb85e667e155f39c018d840cb` | Sean Young | BACKPORT: media: staging: remove lirc_zilog driver | 新候选（union 未含） | 必需（LIRC kAPI 前置）；删除 lirc_zilog（旧 lirc kAPI 用户）；写入 optional-other-w1.txt |
| W1#564 | `0c8932758b09b9d9bd20c366af52d4689851de4c` | Sean Young | UPSTREAM: media: lirc: remove LIRCCODE and LIRC_GET_LENGTH | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#565 | `051d86f7d662a8d0a49445a5b542525f47f3e754` | Sean Young | UPSTREAM: media: lirc: implement scancode sending | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#566 | `4f66d9890ef62dff71740614829711fe39d60e79` | Sean Young | UPSTREAM: media: lirc: use the correct carrier for scancode transmit | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#567 | `5ef1078e456375a89b892bc9034037ec222b79b2` | Sean Young | UPSTREAM: media: rc: auto load encoder if necessary | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#568 | `42e46e0e1300688d86e3607bbb1bd2caad1eee8d` | Sean Young | UPSTREAM: media: lirc: lirc interface should not be a raw decoder | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#569 | `f27c5589cd455051b1c202ecc0981d15e49534ff` | Sean Young | UPSTREAM: media: lirc: validate scancode for transmit | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#570 | `f12260a5aafaa5176e6e2035fbba8b5a277a313d` | Sean Young | UPSTREAM: media: rc: document and fix rc_validate_scancode() | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#571 | `fd4ee678996a204c7652e192acc78ee0adc4345e` | Sean Young | UPSTREAM: media: lirc: merge lirc_dev_fop_ioctl and ir_lirc_ioctl | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#572 | `87af46eb0bbc8a09913cf2e78b9006dbd3d607f3` | Sean Young | UPSTREAM: media: lirc: use kfifo rather than lirc_buffer for raw IR | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#573 | `d94e7982bd3492464639e9d9f81bfa3438f691d3` | Sean Young | UPSTREAM: media: lirc: move lirc_dev->attached to rc_dev->registered | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#574 | `a4604ad6447ea4a087cb86d72edaac99c9a205a2` | Sean Young | UPSTREAM: media: lirc: do not call close() or open() on unregistered devices | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#575 | `7a653bfef3d43d16f9941046e30c7c1732853557` | Sean Young | UPSTREAM: media: lirc: create rc-core open and close lirc functions | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#576 | `8dc1e0cea8828ef1e358ad0daf509ee47e484795` | Sean Young | UPSTREAM: media: lirc: remove name from lirc_dev | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#577 | `5054fc2c65e389f4da916d20cc5c222937a3cd15` | Sean Young | UPSTREAM: media: lirc: remove last remnants of lirc kapi | 新候选（union 未含） | 必需（LIRC kAPI 前置）；删除 include/media/lirc_dev.h；Pzqqt ir-spi 需去掉该 include；写入 optional-other-w1.txt |
| W1#578 | `29ac0b052fa5ba95ac5a9cd466628ecd51c27f2e` | Sean Young | UPSTREAM: media: lirc: implement reading scancode | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#579 | `1debbe06573ccfe6f70db9b6340e74e532c4f5c0` | Sean Young | UPSTREAM: media: lirc: ensure lirc device receives nec repeats | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#580 | `fbe18fa30a682b276f6374796ed1da1ea3937f72` | Sean Young | UPSTREAM: media: lirc: document LIRC_MODE_SCANCODE | 新候选（union 未含） | 可选（LIRC 文档）；LIRC_MODE_SCANCODE 文档（可选）；写入 optional-other-w1.txt |
| W1#581 | `19df1c339bfa21fc5f066b23eced2a6b7d743e1b` | Sean Young | UPSTREAM: media: lirc: scancode rc devices should have a lirc device too | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#582 | `a2b71659e2ea29f34c9739200fab1939a9ce2401` | Sean Young | UPSTREAM: media: rc: move ir-lirc-codec.c contents into lirc_dev.c | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#583 | `b8529ca02374fc85cc131452eeba5d01c9eaab6a` | Sean Young | UPSTREAM: media: rc: include <uapi/linux/lirc.h> rather than <media/lirc.h> | 新候选（union 未含） | 必需（LIRC kAPI 前置）；删除 include/media/lirc.h；无其他旧用户；写入 optional-other-w1.txt |
| W1#584 | `bbd3f89440d2cfd504ce6a35f55b37d730ecffc1` | Sean Young | UPSTREAM: media: lirc: allow lirc device to be opened more than once | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#585 | `b5aa61a89befa0727f15b68a23ee6354666c0005` | Sean Young | UPSTREAM: media: lirc: improve locking | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#590 | `a7c5aa625f605cf6c61f7a91fc41c9f931e68b1c` | Mauro Carvalho Chehab | UPSTREAM: media: RC docs: add enum rc_proto description at the docs | 新候选（union 未含） | 可选（LIRC 文档）；RC enum 文档（可选）；写入 optional-other-w1.txt |
| W1#596 | `3a9dc09fdb70ea90d910ba4bfc6c36df9e8d1de2` | Sean Young | UPSTREAM: media: lirc: when transmitting scancodes, block until transmit is done | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#598 | `7ca629981ac940f8b4fe8ac2da4911ace387b7d1` | Sean Young | UPSTREAM: media: lirc: do not pass ERR_PTR to kfree | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#599 | `44574857acb9ae83368af57357741a04aad2f1ce` | Sean Young | UPSTREAM: media: lirc: no need to recalculate duration | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#600 | `9b279fa307c6ea67cafe79fae351cd04042d7d03` | Sean Young | UPSTREAM: media: lirc: release lock before sleep | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#604 | `abf592939fe0b5bdab238bf54d3b4fa01d5975c0` | Colin Ian King | UPSTREAM: media: lirc: don't kfree the uninitialized pointer txbuf | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#605 | `339418276ed9a1fdd1d64f6c09f6c506f8d8f9be` | Sean Young | UPSTREAM: media: lirc: add module alias for lirc_dev | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#606 | `9c5ae64bc68c74c889c802abdd0b470901e02486` | Sean Young | UPSTREAM: media: lirc: lirc daemon fails to detect raw IR device | 新候选（union 未含） | 必需（LIRC kAPI 前置）；写入 optional-other-w1.txt |
| W1#663 | `986d311d7f5dac693c1dc1dcd26bb276840aa772` | Sean Young | BACKPORT: media: rc: introduce BPF_PROG_LIRC_MODE2 | 原候选 | 主清单核心（与 LIRC 交叉）；BPF_PROG_LIRC_MODE2 功能提交（主清单 #663；需先补本节 LIRC 前置）；主清单已有，不写入 optional-other txt |
| W1#665 | `bc6308ab96ba0ba0e54cfbc818b41db059c49350` | Sean Young | UPSTREAM: media: bpf: ensure bpf program is freed on detach | 新候选（原 union 已含） | 必需修复（BPF_LIRC）；BPF LIRC detach 释放修复；写入 optional-other-w1.txt |
| W1#666 | `57370f0030b6310d8ca48e697152afe4c867d4fc` | Sean Young | UPSTREAM: media: rc: read out of bounds if bpf reports high protocol number | 新候选（原 union 已含） | 必需修复（BPF_LIRC）；BPF LIRC 协议号越界读取修复；写入 optional-other-w1.txt |
| W1#687 | `114a1619f7b5be93bed3aee67a90159b42c009ec` | Sean Young | UPSTREAM: media, bpf: Do not copy more entries than user space requested | 新候选（原 union 已含） | 必需修复（BPF_LIRC）；BPF LIRC 拷贝条数修复；写入 optional-other-w1.txt |
| W1#726 | `8aa51c25a79f5ea347db7852904b9cacec26065a` | Sean Young | UPSTREAM: bpf: fix attach type BPF_LIRC_MODE2 dependency wrt CONFIG_CGROUP_BPF | 原候选 | 主清单核心（与 LIRC 交叉）；BPF_LIRC/CGROUP_BPF 依赖修复；主清单 #726，改 bpf-lirc.c；主清单已有，不写入 optional-other txt |
| W1#768 | `7cab608fd88c2988452fc42f638073b70de6efdd` | Roman Gushchin | UPSTREAM: bpf: extend bpf_prog_array to store pointers to the cgroup storage | 原候选 | 主清单核心（与 LIRC 交叉）；主清单 #768；bpf_prog_array 扩展，改 bpf-lirc.c；主清单已有，不写入 optional-other txt |
| W1#894 | `52b32e66544fd807ec696bf4fc0044b7d0722adf` | Maciej Żenczykowski | BACKPORT: bpf: add bpf_ktime_get_boot_ns() | 原候选 | 主清单核心（与 LIRC 交叉）；主清单 #894；新增 helper，改 bpf-lirc.c；主清单已有，不写入 optional-other txt |
| W1#1124 | `6eb195c6353fd8e6e1fec40433a5bb414ac706ff` | Alban Crequy | UPSTREAM: bpf: add map helper functions push, pop, peek in more BPF programs | 原候选 | 主清单核心（与 LIRC 交叉）；主清单 #1124；map helper 扩展到 lirc，改 bpf-lirc.c；主清单已有，不写入 optional-other txt |
| W2#391 | `fa9fa8203617c77849bd30599b0af5bef6c0b45a` | Alexei Starovoitov | BACKPORT: bpf: Implement CAP_BPF | 原候选 | 必需（BPF_LIRC）；CAP_BPF；主清单 W2#391，改 bpf-lirc.c；主清单已有，不写入 optional-other txt |

### 3.5 x86/其它架构 JIT

共 52 项。arm64 目标构建不编译 x86/powerpc/s390 JIT，故这些是可选完整性项；其中混合核心+x86 JIT 的提交（BPF trampoline/dispatcher/trampoline poke/struct_ops/sleepable/MODIFY_RETURN 等）已在主清单，会改 `arch/x86/net/bpf_jit_comp.c`，需按源序应用。arm64 JIT 的 `fbafccce`/`8b0c8171` 已在主清单，不属于“其它架构”新增。W2 的 x86-only 前置（#16–#22、#82–#89、#1059、#1060）若缺失，只影响 x86 构建，不影响 phoenix。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W1#122 | `3e156f611b2570436142b0c908048a322a8d9ba0` | Alexei Starovoitov | UPSTREAM: bpf: fix net.core.bpf_jit_enable race | 已应用（原候选） | 主清单核心（含架构/JIT 改动）；全架构 JIT enable race；已应用；主清单已有，不写入 optional-other txt |
| W1#123 | `a8fb14fc8b5ac2f9f119233563a7a7f6a716eefd` | Alexei Starovoitov | BACKPORT: bpf: x64: add JIT support for multi-function programs | 已应用（原候选） | 主清单核心（含架构/JIT 改动）；x64 multi-function JIT；已应用；主清单已有，不写入 optional-other txt |
| W1#910 | `fbafcccecb116fa60612fab8e5aa61388dbc846b` | Alexei Starovoitov | UPSTREAM: bpf: arm64: add JIT support for multi-function programs | 原候选 | arm64 目标 JIT（主清单）；arm64 JIT multi-function（目标架构，主清单）；主清单已有，不写入 optional-other txt |
| W1#911 | `8b0c8171dbf962f6b34fac72457b4b2cb7ba8319` | Alexei Starovoitov | UPSTREAM: bpf: arm64: fix uninitialized variable | 原候选 | arm64 目标 JIT（主清单）；arm64 JIT 未初始化变量（目标架构，主清单）；主清单已有，不写入 optional-other txt |
| W1#912 | `21722bdb48bab6998c785d841b75c1da525bcb2b` | Daniel Borkmann | BACKPORT: bpf: Introduce BPF nospec instruction for mitigating Spectre v4 | 原候选 | 主清单核心（含架构/JIT 改动）；BPF nospec；覆盖 x86/ppc/s390/arm64 等；主清单已有，不写入 optional-other txt |
| W1#999 | `689546273384f546f32494585c5a45e9cc1bf584` | Sandipan Das | UPSTREAM: bpf: powerpc64: add JIT support for multi-function programs | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；powerpc64 multi-function JIT；写入 optional-other-w1.txt |
| W1#1000 | `426c47d0e9380528232a5757606b555b23a00966` | Daniel Borkmann | UPSTREAM: bpf, ppc64: remove ld_abs/ld_ind | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；ppc64 remove ld_abs/ld_ind；写入 optional-other-w1.txt |
| W1#1001 | `285e44e69bb90d17cba82be8d0e70f7ae3fd9d66` | Daniel Borkmann | UPSTREAM: bpf, ppc64: generalize fetching subprog into bpf_jit_get_func_addr | 原候选 | 主清单核心（含架构/JIT 改动）；ppc64 helper + core；主清单已有，不写入 optional-other txt |
| W1#1009 | `f67c48d4800197fc884bd0605bea3ed91552500c` | Daniel Borkmann | UPSTREAM: bpf, x64: fix memleak when not converging on calls | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；x86_64 JIT 修复；写入 optional-other-w1.txt |
| W1#1010 | `3b4ba701017a5bb653fde514b5740ec314414d50` | Martin KaFai Lau | BACKPORT: bpf: Add bpf_line_info support | 原候选 | 主清单核心（含架构/JIT 改动）；x86 JIT line_info + core；主清单已有，不写入 optional-other txt |
| W1#1314 | `4d0efce4e7688c9c0902a3e4123b512b7dadbfe9` | Josh Poimboeuf | UPSTREAM: bpf: Fix ORC unwinding in non-JIT BPF code | 原候选 | 主清单核心（含架构/JIT 改动）；x86 ORC unwinding 修复（core 文件）；主清单已有，不写入 optional-other txt |
| W1#1321 | `b58b6095421c96d055cfbb4dbcb855b11df0df8c` | Ilya Leoshkevich | UPSTREAM: bpf: fix narrower loads on s390 | 原候选 | 主清单核心（含架构/JIT 改动）；s390 narrower loads 修正（core filter.h/verifier）；主清单已有，不写入 optional-other txt |
| W1#1354 | `ff61ee827097f530f53eab23d9d9d378c26b6859` | Ilya Leoshkevich | UPSTREAM: bpf: fix accessing bpf_sysctl.file_pos on s390 | 原候选 | 主清单核心（含架构/JIT 改动）；s390 bpf_sysctl.file_pos 修正（core）；主清单已有，不写入 optional-other txt |
| W2#16 | `ccda100a727d9ec0a9f04f2aff080d316eedfa6d` | Daniel Borkmann | UPSTREAM: bpf, x64: remove bpf_flush_icache | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#17 | `5d1bfed5b96375b26b21643c1c86d63140102c33` | Daniel Borkmann | UPSTREAM: bpf, x64: save 5 bytes in prologue when ebpf insns came from cbpf | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#18 | `5c490525078bc45ab6ba4c2928ad36d48d5af535` | Daniel Borkmann | UPSTREAM: bpf, x64: save several bytes by using mov over movabsq when possible | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#19 | `43333980db6db32adf66487fed1811af7b61a388` | Daniel Borkmann | BACKPORT: bpf, x86: small optimization in alu ops with imm | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#20 | `ef78a101f31218e917e38c2f610310494e1a639a` | Daniel Borkmann | UPSTREAM: bpf, x64: save several bytes when mul dest is r0/r3 anyway | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#21 | `d10d029c83b30d10ce4dd31a9b67a262142b7291` | Daniel Borkmann | UPSTREAM: bpf, x64: save few bytes when mul is in alu32 | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#22 | `179c38407d72c37d42ec076b5c8c1d380ced145a` | Ingo Molnar | BACKPORT: x86/bpf: Clean up non-standard comments, to make the code more readable | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#23 | `527332a3a1278da150a04b6b63419b54bdfac73b` | Alexei Starovoitov | BACKPORT: bpf: Add support for BTF pointers to x86 JIT | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#30 | `6f1a0b806b3288580abc09ce649729ddde659708` | Alexei Starovoitov | UPSTREAM: bpf: Fix bpf jit kallsym access | 原候选 | 主清单核心（x86 JIT 相关）；JIT kallsym（主清单）；主清单已有，不写入 optional-other txt |
| W2#80 | `e66fe7ffdd6508be43772cf1fdca1dd4b38fbc95` | Ilya Leoshkevich | UPSTREAM: bpf: Support doubleword alignment in bpf_jit_binary_alloc | 原候选 | 主清单核心（x86 JIT 相关）；bpf_jit_binary_alloc 对齐（主清单）；主清单已有，不写入 optional-other txt |
| W2#81 | `c00afd21036300bc1380aa1dbf057d0faafdd783` | Alexei Starovoitov | UPSTREAM: bpf: Add bpf_arch_text_poke() helper | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#82 | `58158faef9f9e0f7e4e47b22ff628f02f383d689` | Jiong Wang | UPSTREAM: x86_64: bpf: implement jitting of JMP32 | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#83 | `0f7e352375857ff5c1d7fdb74c93a90b6cd14a8e` | Daniel Borkmann | BACKPORT: bpf, x64: remove ld_abs/ld_ind | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#84 | `1344966a245aeb553533e56c0d902e6ec5145c15` | Alexei Starovoitov | BACKPORT: bpf: fix x64 JIT code generation for jmp to 1st insn | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#85 | `aa8497689e8f76bb1b27dea7a354d2cb20d5aef2` | Daniel Borkmann | UPSTREAM: bpf, x86: Small optimization in comparing against imm0 | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#86 | `ffb4344253b3648d3e65d95bbda132cc7bbaac87` | Luke Nelson | BACKPORT: bpf, x86: Fix encoding for lower 8-bit registers in BPF_STX BPF_B | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#87 | `b7777502919f96856f595e8442e45ffeb972b5d4` | Alexei Starovoitov | UPSTREAM: bpf: Refactor x86 JIT into helpers | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#88 | `9af0a84bd582d8f8b48db5f72fcc58aed9494c01` | Alexei Starovoitov | UPSTREAM: bpf, x64: fix stack layout of JITed bpf code | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#89 | `0fb926b084231727213a0b81c6469dc4ec2263ee` | Alexei Starovoitov | UPSTREAM: bpf: Reserve space for BPF trampoline in BPF programs | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#90 | `c4d691214243e14e6957be0b7873d4e3de6353df` | Alexei Starovoitov | UPSTREAM: bpf: Introduce BPF trampoline | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#94 | `cb87c32e13df51b56b346518859cda0b74d3087a` | Hendrik Brueckner | UPSTREAM: s390/bpf: correct broken uapi for BPF_PROG_TYPE_PERF_EVENT program type | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#98 | `69eae73b7e8971fd02fb4cd713a9ca883871b2d8` | Alexei Starovoitov | UPSTREAM: bpf: Support attaching tracing BPF program to other BPF programs | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#117 | `2dcda2316b1f223c6acb0dd677516452ff4e708c` | Daniel Borkmann | UPSTREAM: bpf, x86: Generalize and extend bpf_arch_text_poke for direct jumps | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#142 | `5af7a01f5f3ad2b0af9247efce5bff52715c96de` | Daniel Borkmann | UPSTREAM: bpf, x86, arm64: Enable jit by default when not built as always-on | 原候选 | 主清单核心（x86 JIT 相关）；x86/arm64 默认启用 JIT 配置改动（主清单）；主清单已有，不写入 optional-other txt |
| W2#144 | `37b7734f169f9bc1f8d5caa8de82abb33ea228e9` | Björn Töpel | UPSTREAM: bpf: Introduce BPF dispatcher | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#147 | `8a26a4cfe7408c743b9d384d7af9efe6ddcd1ea7` | Björn Töpel | UPSTREAM: bpf, x86: Align dispatcher branch targets to 16B | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#169 | `6b86ad36f44f8426339ad3bcf8084e954d6ccb3a` | Martin KaFai Lau | UPSTREAM: bpf: Introduce BPF_MAP_TYPE_STRUCT_OPS | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#235 | `43ebbda5a3dd34fb9233c8e2919468c87e203e59` | KP Singh | UPSTREAM: bpf: Refactor trampoline update code | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#236 | `f6cc7d3d3a255b810ceff7e1b9213a8d086de0b8` | KP Singh | BACKPORT: bpf: Introduce BPF_MODIFY_RETURN | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#681 | `057dfc4c53dbd2f713ffcc83baca0dbec08ff64b` | Alexei Starovoitov | UPSTREAM: bpf: Introduce sleepable BPF programs | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#700 | `db56eafea09fc75080102a637fcda87fd41553f7` | Maciej Fijalkowski | UPSTREAM: bpf: rename poke descriptor's 'ip' member to 'tailcall_target' | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#701 | `12b6ff02ed01ff0f06473b55abfed730863752cc` | Maciej Fijalkowski | UPSTREAM: bpf, x64: rework pro/epilogue and tailcall handling in JIT | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#843 | `26090545f5c2ba6d54022889a4779c344ebd8af4` | Alexei Starovoitov | UPSTREAM: bpf: Fix fexit trampoline. | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#844 | `8183cbfdfe7d0665e3adbf955c43caf78b9248a0` | Greg Kroah-Hartman | UPSTREAM: Revert "bpf: Fix fexit trampoline." | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#868 | `95202d1362a581b3a37427e665d5e86de793f480` | John Fastabend | UPSTREAM: bpf: Track subprog poke descriptors correctly and fix use-after-free | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#878 | `412b5f593fe2cd7704abb0fa8721569955969f56` | Hou Tao | BACKPORT: bpf: Handle return value of BPF_PROG_TYPE_STRUCT_OPS prog | 原候选 | 主清单核心（x86 JIT 相关）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；主清单已有，不写入 optional-other txt |
| W2#886 | `585ef3a3e6b3fc9d04f07cc1e3c21d38fc604b75` | Björn Töpel | UPSTREAM: bpf, x86: Fix "no previous prototype" warning | 原候选 | 主清单核心（含架构/JIT 改动）；x86 JIT no-prototype 警告修正（头文件）；主清单已有，不写入 optional-other txt |
| W2#1059 | `c9f9436312cc4d46de8fbc8c1e374375e4afc5c7` | Wang YanQing | BACKPORT: bpf, x86_32: add eBPF JIT compiler for ia32 | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |
| W2#1060 | `d1637bde42b3e736a9e00fb6c6433705fa87aed6` | Maciej Fijalkowski | BACKPORT: bpf, x64: use %rcx instead of %rax for tail call retpolines | 新候选（原 union 已含） | 可选（非 arm64 JIT；arm64 不编译）；非 arm64 JIT/相关提交（arm64 目标不编译用；核心混入者按主清单）；写入 optional-other-w2.txt |

### 3.6 selftests/samples/tools/Documentation（纯提交）

共 7 项纯 tools/docs 提交（全部文件在 `tools/`、`samples/`、`Documentation/`、`scripts/` 下）。这些不影响内核镜像；`tools/lib/bpf`/uapi 同步是 BPF_PRELOAD 构建前置。其余同时改内核核心的混合提交见 §9（不列入本表，也不重复计入 optional-other txt）。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 说明 |
| --- | --- | --- | --- | --- | --- |
| W1#160 | `7a2a482641da059ad962ed3d342e804bed4ffc37` | Daniel Borkmann | UPSTREAM: bpf: mark dst unknown on inconsistent {s, u}bounds adjustments | 新候选（原 union 已含） | 可选（测试/文档）；纯 verifier selftest；源序 160 位于当前已应用区间，建议测试阶段追加；写入 optional-other-w1.txt |
| W1#1187 | `eaa94bcf5d13ea150305480fc2490dd91b474409` | Magnus Karlsson | BACKPORT: samples/bpf: sample application and documentation for AF_XDP sockets | 新候选（原 union 已含） | 可选（测试/文档）；AF_XDP sample+doc；与 AF_XDP 组可能重叠；写入 optional-other-w1.txt |
| W2#175 | `6ef2686ab813428fed38b8a8c3cf3455b7df3019` | Tim Zimmermann | tools: Update bpf uapi header | 新候选（原 union 已含） | 可选（测试/文档）；tools bpf uapi 同步；BPF_PRELOAD/libbpf 依赖；写入 optional-other-w2.txt |
| W2#331 | `109ef5560f80e22264194dba7b406e34b1c5b9b2` | Tim Zimmermann | selftests/bpf: Bring in sync with 4.19 kernel | 新候选（原 union 已含） | 可选（测试/文档）；selftests/bpf 同步（含 test_lirc_mode2）；写入 optional-other-w2.txt |
| W2#362 | `a06b8972df3a5b76b9cca09e1f69aa4f095ef7b5` | Tim Zimmermann | bpf: Sync bpf_helpers_doc.py with 4.19 kernel | 新候选（原 union 已含） | 可选（测试/文档）；bpf_helpers_doc.py 同步；写入 optional-other-w2.txt |
| W2#366 | `2487db13c937615ebe6e9ddfc19996a562bd2e96` | Tim Zimmermann | libbpf: Bring in sync with 4.19 kernel | 新候选（原 union 已含） | 可选（测试/文档）；libbpf 同步；BPF_PRELOAD 编译（skeleton API）依赖；写入 optional-other-w2.txt |
| W2#818 | `33b553aecf5a66273ff33ef8c5f826ecedd01bce` | David Verbeiren | UPSTREAM: bpf: Zero-fill re-used per-cpu map element | 新候选（原 union 已含） | 可选（测试/文档）；map_init selftest；对应 W1 579cfbe；写入 optional-other-w2.txt |

## 4. 建议插入顺序

核心原则：**按源 first-parent 顺序合并，不按分组重排**。依赖关系都在源序上对齐：
- W1：`7a2a4826`(#160, 纯 selftest，位于已应用区间，可后续追加或留测试阶段) → `0723b03a`(#462) → `fd3c7746`(#463) → LIRC 核心链 #497–#606 → 主清单 `986d311d`(#663)、BPF 修复 #665/#666/#687、`8aa51c25`(#726) → `bbd59ae5`(#757) → arch JIT #999/#1000/#1009 → `eaa94bcf`(#1187, AF_XDP sample) → UMH #1646–#1648 → bpfilter 修复 #1649–#1657。
- W2：arch JIT #16–#22 在主清单 `527332a3`(#23) 前；#82–#89 在 #90 前；tools #175（uapi）和 #366（libbpf）在 BPF_PRELOAD #572/#588 前；迭代器 #350 起（主清单）在 `4c720e21`(#572) 前；UMD #573–#583 在 #578/#579 主清单与 #588 前；bpfilter #582/#584–#587 在 `b859dafb`(#588) 前；preload 配置修复 #658/#748/#817/#833；`a9435540`(#749, 主清单) 依赖 #572；x86_32/tailcall retpoline #1059/#1060 在最后。
- W1 新候选除 #160 外全部在 #230 之后，可直接在当前断点后插入；W1 #160 若加入不能严格插回已应用历史，建议作为后续低优先级提交 cherry-pick 或留给 selftests 阶段。
- W1 与 W2 之间的 62 个 gap 提交对本组无新增依赖（仅已知 2 个 BPF 修正 `78411b6e`、`d4630886` 已由主计划处理）。

## 5. 配置建议

| 配置 | 建议 | 依赖/风险 |
| --- | --- | --- |
| `CONFIG_BPF_PRELOAD` | **暂保持 n**（可先导源码） | Kconfig 由 `b859dafb` 加入；`depends on BPF && BPF_SYSCALL && !COMPILE_TEST`，`select USERMODE_DRIVER`。 |
| `CONFIG_BPF_PRELOAD_UMD` | **暂保持 n** | 默认 m；`bpf_preload_umd` 需要 kbuild `userprogs` 基础设施，W1/W2 树没有；启用会构建失败。 |
| `CONFIG_BPFILTER` / `CONFIG_BPFILTER_UMH` | **先保持 n**；若启用需单独验证 | 默认 n/m；`depends on NET && BPF && INET`、`select USERMODE_DRIVER`；`hostprogs-y` 可用，但 `HOSTCC := $(CC)` 在 Clang/LLVM arm64 cross 下可能生成非 arm64 的 `bpfilter_umh`；内置（=y）还加 `-static`。 |
| `CONFIG_BPF_LIRC_MODE2` | 若要 LIRC 功能则 **y** | `depends on BPF_SYSCALL && RC_CORE=y && LIRC`；当前 `CONFIG_RC_CORE=y`、`CONFIG_LIRC=y`、`CONFIG_BPF_SYSCALL=y`。需要 Pzqqt ir-spi include 适配。 |
| `CONFIG_USERMODE_DRIVER` | 由 BPF_PRELOAD/BPFILTER select | 定义在 `kernel/bpf/preload/Kconfig`（`b859dafb`）；不导入 `b859dafb` 时 `BPFILTER` 的 select 无定义。 |
| `CONFIG_DEBUG_INFO_BTF` | 维持 n | 与计划一致。bpf_iter 的 map/prog iterator 按 target 名匹配；但 tcp/udp 等 `btf_sock_ids` 在 `DEBUG_INFO_BTF=n` 时为 0（`include/linux/btf_ids.h` 的 #else），BTF 参数的 verifier 行为受限；BPF_PRELOAD 的 `iter/bpf_map`、`iter/bpf_prog` 不依赖内核 BTF。 |
| `CONFIG_IR_SPI` | 维持 y（不要为绕过编译关闭） | Pzqqt Xiaomi IR SPI 仍使用 `media/lirc_dev.h`，需删该 include；若保留旧驱动必须处理。 |
| 架构 JIT 配置 | arm64 不需要特别为 x86/ppc/s390 改动 | 当前 `CONFIG_BPF_JIT=y`、`CONFIG_HAVE_EBPF_JIT=y`；x86/ppc/s390 的 Kconfig 仅在该架构构建时生效。 |

构建环境注意：`BPF_PRELOAD` 还需 host `libelf`/`zlib` 与 `tools/lib/bpf` skeleton API；当前 `.kernel-stage3-build.sh` 使用 Clang/LLVM 与 Android prebuilt，未验证 userprogs host 构建。

## 6. 冲突与风险（按严重度）

1. **BPF_PRELOAD 不可构建（高）**：缺 `userprogs` kbuild 基础设施；不要照计划直接启用 `CONFIG_BPF_PRELOAD_UMD`。导入源码不会影响现有 arm64 构建，但启用会失败。
2. **bpfilter UMH 架构/静态链接（中高）**：`HOSTCC := $(CC)` 与现有 Clang/LLVM `CC=clang`+`CLANG_TRIPLE` 交叉环境不匹配风险；`bpfilter_umh` 被嵌入内核并在目标执行，需确认 aarch64 可执行文件；`CONFIG_BPFILTER_UMH=y` 需 `-static`。建议先用 arm64 目标编译/检查 `file`，不要在未验证前启用。
3. **media LIRC 的 Pzqqt ir-spi include（中）**：`CONFIG_IR_SPI=y`；删除 `media/lirc_dev.h` 会断编译；一行 include 适配 + 编译闭环。不要套用参考分支的 ir-spi 提交（与 Pzqqt Xiaomi 驱动分叉）。
4. **LIRC 核心链与基线的 media/rc 差异（中）**：基线未做 `4f3087cd` 的 30+ 个 media/rc 回退；`rc-main.c`/`ir-lirc-codec.c` 等上下文不同；cherry-pick 需 hunk 审查。`include/media/lirc_dev.h` 删除还需要处理 `Documentation/media/kapi/rc-core.rst`（文档引用，不影响编译）。
5. **UMD 系列与 4.14 UMH 差异（中）**：`fe3c9538` 把 `usermode_driver.c` 从 `umh.c` 拆出并改 `kernel/Makefile`、`include/linux/sched.h`、`kernel/exit.c`；W2 还依赖 W1 `8d787883`/`0ec8331e`/`a3babbf4` 的 UMH API。必须按序导入 W1 UMH 前置；否则 W2 UMD/cherry-pick 会冲突。
6. **bpf_iter/BPF 核心共享文件冲突（中）**：`include/uapi/linux/bpf.h`、`include/linux/bpf.h`、`kernel/bpf/verifier.c`、`syscall.c`、`btf.c`、`inode.c` 与主清单大量重叠；按源序 + `-x` cherry-pick，预期多处 hunk 冲突，需逐 hunk 保留双方功能。
7. **架构 JIT 的 arch 上下文（低，arm64 目标）**：x86 JIT 的 #16–#22/#82–#89 等上游优化若未先入，主清单 x86 JIT 核心提交在 x86 构建可能冲突；phoenix arm64 不编译这些文件，不影响目标构建。若要求 x86 也编译通过，按 §4 源序导入。
8. **tools/lib/bpf 大同步（低，内核镜像；中，BPF_PRELOAD）**：`2487db13`（998 行 libbpf 变化）和 `6ef2686a`（3441 行 uapi 变化）体量大，但与内核源码无直接编译耦合；只有启用 BPF_PRELOAD 时需要 skeleton 支持。
9. **treewide/SPDX 混入风险**：已排除；不要把 `543ff330`、`d2af4713` 等带入（`543ff330` 同时改 `kernel/bpf` 和 `samples/bpf`，但仍是 treewide SPDX 规则 295）。
10. **作者过滤**：W1/W2 first-parent 非 merge 0 个 kmzs123；若从侧支/其他分支取候选，必须重新检查作者。

## 7. 排除项

### 7.1 纯 treewide/SPDX/格式（本特性路径相关示例）

| 完整 hash | 源序 | 作者 | 主题 | 原因 |
| --- | --- | --- | --- | --- |
| `543ff330a58fca81544610de2d6ccdcce9ff02d3` | W1#1167 | Thomas Gleixner | BACKPORT: treewide: Replace GPLv2 boilerplate/reference with SPDX - rule 295 | 排除（treewide/SPDX/格式机械转换） |
| `d2af4713c5cdd3886cffd9ceaa98492540f68fe0` | W1#561 | Mauro Carvalho Chehab | UPSTREAM: media: rc: add SPDX identifiers to the code I wrote | 排除（treewide/SPDX/格式机械转换） |
| `90da3c3b455a0984acae8f54ca20fc88e09e5d06` | W1#562 | Mauro Carvalho Chehab | UPSTREAM: media: rc keymaps: add SPDX identifiers to the code I wrote | 排除（treewide/SPDX/格式机械转换） |
| `7372571e9ba5ad395ef34155681246da76dc0d15` | W1#592 | Mauro Carvalho Chehab | BACKPORT: media: fix SPDX comment on some header files | 排除（treewide/SPDX/格式机械转换） |
| `d7dfc9d99d773a95c25aeeeb9da8686d15e53b2e` | W1#601 | Andi Shyti | UPSTREAM: media: ir-spi: add SPDX identifier | 排除（treewide/SPDX/格式机械转换） |
| `d8769e2516b8e0950046626707f3bbe4eff1d1a4` | W1#602 | Mauro Carvalho Chehab | BACKPORT: media: fix usage of whitespaces and on indentation | 排除（treewide/SPDX/格式机械转换） |
| `ca1adf66d042404c09c8dc8ee51f0ef9e3d9c1c8` | W1#603 | Mauro Carvalho Chehab | BACKPORT: media: replace all <spaces><tab> occurrences | 排除（treewide/SPDX/格式机械转换） |
| `51d14e5db2e20dd119b7c751ac07efe320cf2c77` | W1#610 | Linus Torvalds | BACKPORT: vfs: do bulk POLL* -> EPOLL* replacement | 排除（treewide/SPDX/格式机械转换） |
| `34558c647c95e14011c2d0d95fd92059365fe50d` | W1#647 | Mauro Carvalho Chehab | BACKPORT: MAINTAINERS & files: Canonize the e-mails I use at files | 排除（treewide/SPDX/格式机械转换） |
| `4f3087cdaf8d37a353e2cb47559eca2c1a4dd143` | W1#496 | Tim Zimmermann | Squashed revert of android-4.14-stable media/rc backports | 排除（W1 media/rc 整块回退前置；回退 30+ 个 Android stable media 修复，非最小 LIRC 链所需） |

`4f3087cd` 是 W1 media/rc 整块回退（Tim Zimmermann），会把 30+ 个 Android stable media 修复回退；它不是 LIRC/BPF 最小链所需，且先回退后重放会引入安全回退风险，故不纳入。若后续决定完整回移 W1 media/rc 块，再单独评估。

### 7.2 W1 media/rc 驱动回移（无关非 BPF 块）

W1 中路径 `drivers/media/rc`、`include/media/rc-core.h`、`include/media/lirc_dev.h`、`include/uapi/linux/lirc.h`、`drivers/staging/media/lirc` 共 204 个提交；本报告 LIRC 组在 W1 纳入 53 个（51 个触及上述路径 + 2 个纯 LIRC 文档 `fbe18fa3`/`a7c5aa62`），排除 153 个；W2 另有 1 个 `fa9fa820`。排除主体为：
- 约 132 个媒体/RC 驱动修复或新功能（mceusb、imon、iguanair、ite-cir、serial_ir、sir_ir、gpio-ir、mtk-cir、redrat3、weather 等；以及 RC timeout/repeat period、nec 解码器等）；与 BPF_LIRC 功能无关。
- 6 个 keymap 提交、7 个文档/kernel-doc 提交（与 BPF 无关）、4 个 SPDX 提交、3 个格式/批量替换提交（上面 7.1 已列代表）。
- 3 个 ir-spi 提交（`d7dfc9d9`、`915d6a0d`、`c101b5e6`）基于参考分支已改写的 rc-core ir-spi；Pzqqt 是 Xiaomi 旧 lirc 驱动，不能套用。
- `4f3087cd`（整块回退）见 7.1。
- 完整的 LIRC/RC 驱动排除项可由同一路径查询复现；本报告不逐个列举以避免误导为候选。

### 7.3 其它

- OpenELA 4.14.357 merge `9be6616473e5`（W2 端点）及其侧支：按任务排除，不在 first-parent 非 merge 列表。
- 作者 kmzs123：W1/W2 first-parent 非 merge 中 0 个；无排除对象。
- W2 `b40d96d9` 通用 sysctl 转换：主清单通用依赖，不属于本组可选候选。
- W2 `9dc1c2dc`（ANDROID CFI validate bpf_func revert）等 CFI 相关：不在这些可选特性的最小功能范围；由主计划/CFI 决策处理。

## 8. W1 前/间隙与参考基线差异

- W1/W2 之间的 62 个 first-parent 非 merge gap 提交中，与本组特性相关的只有主计划已记录的 `78411b6e`（cgroup_bpf 生命周期 fixup）和 `d4630886`（`*_or_null` verifier 修复）；没有 UMD/LIRC/JIT/bpfilter 新依赖。
- 参考 W1 前的 BPF 基线已有 2024/2025 的 BPF name/info、arm64 JIT 可执行内存预提交（主计划已补 7 个）。
- media/rc 方面，base `f90ec5738ea6` 与参考 W1 起点 `66beaaa3~1` 在 `drivers/media/rc` + `include/media` 只有 4 个文件不同：`Kconfig`、`imon.c`、`ir-lirc-codec.c`、`ir-spi.c`；其中核心 `lirc_dev.c`/`rc-core-priv.h`/`include/media/lirc_dev.h`/`include/media/rc-core.h` 相同。差异主要来自参考分支的 pre-W1 提交（如 `54f6a725` 的 LIRCBUF_SIZE=1024、`040f4c0c`/`7c658edd` 的 ir-spi 调整，以及 OpenELA/Lineage 的媒体合并）。这些不是 W1/W2 候选；如需减少 LIRC cherry-pick 冲突，可额外评估 `54f6a72596bd`（作者 Sean Young，非 kmzs），但非必需。`ir-spi` 的参考版是 rc-core 新驱动，Pzqqt 版是 Xiaomi 旧 lirc 驱动，不能互换。
- 由于参考树在 W1 `#496` 执行了 `4f3087cd`，base 与参考在 `rc-main.c`（22 个 media/rc 文件差异）也不同；本报告不导入该回退。

## 9. 附录：混合核心+tools/docs 提交（非纯 tools/docs，不重复写入 txt）

以下提交触及 BPF/XDP 的 tools/selftests/samples/Documentation 路径，但同时修改内核核心代码；它们不是纯 tools/docs 候选。绝大多数已在 `w1/w2-candidates` 或当前分支中（状态列），应按其核心功能在主清单中按源序处理；`兼属` 列标出也在本报告 §3 其他分组中的提交。纯 tools/docs 的 7 个提交见 §3.6。

> 注意：本附录的状态列只是相对原候选清单/union 的机械标注，不代表建议把所有这些混合提交都加入 `optional-other` txt。例如 `2e5982a3`（xsk 核心 + `af_xdp.rst`）属于 AF_XDP 组，`543ff330` 是 §7.1 已排除的 treewide SPDX；其余混合提交按主清单的核心功能处理，不重复写入本报告 txt。

| 源序 | 完整 hash | 作者 | 主题 | 状态 | 兼属 |
| --- | --- | --- | --- | --- | --- |
| W1#47 | `5672a71aea62d59db272467af9bd6ea9c9a8e481` | Alexei Starovoitov | BACKPORT: bpf: enforce return code for cgroup-bpf programs | 已应用（原候选） | - |
| W1#60 | `8e82f81104a6bbefb6b0f73d58cb67d82dfd8f5c` | Jesper Dangaard Brouer | BACKPORT: bpf: introduce new bpf cpu map type BPF_MAP_TYPE_CPUMAP | 已应用（原候选） | - |
| W1#266 | `9a93a8d76d7a4573902e8a2b9c5308f0081e9ff5` | Quentin Monnet | BACKPORT: bpf: add script and prepare bpf.h for new helpers documentation | 已应用（原候选） | - |
| W1#829 | `04cd57d88184497b42c046450f6874eca6dd7961` | Jiong Wang | UPSTREAM: bpf: relax verifier restriction on BPF_MOV \| BPF_ALU | 原候选 | - |
| W1#947 | `b8f0d0e6ebcf2382f5b5a3a5db3ee18889685ce5` | Joe Stringer | UPSTREAM: bpf: Simplify ptr_min_max_vals adjustment | 原候选 | - |
| W1#1024 | `f68344f1056a60685344be1114ea31836d0846fb` | Daniel Borkmann | UPSTREAM: bpf: remove useless version check for prog load | 原候选 | - |
| W1#1046 | `c6085ff1231f6647ed00897fca6b819a60770d43` | Jiong Wang | UPSTREAM: bpf: allocate 0x06 to new eBPF instruction class JMP32 | 原候选 | - |
| W1#1167 | `543ff330a58fca81544610de2d6ccdcce9ff02d3` | Thomas Gleixner | BACKPORT: treewide: Replace GPLv2 boilerplate/reference with SPDX - rule 295 | 原候选 | - |
| W1#1188 | `2e5982a3fbacdc24fe2ae0a3f0e410beaab30f37` | Björn Töpel | UPSTREAM: xsk: new descriptor addressing scheme | 新候选（union 未含） | - |
| W1#1386 | `579cfbe4bae308d932060b93fdfd2365ee384d8b` | David Verbeiren | UPSTREAM: bpf: Zero-fill re-used per-cpu map element | 原候选 | - |
| W1#1633 | `43ba15dd7d715f556deb1f64837fd0da2ddc7013` | Matt Mullins | UPSTREAM: selftests: bpf: test writable buffers in raw tps | 原候选 | - |
| W2#180 | `04777384da984165d259f02b5e95ebcce5a70d89` | Yonghong Song | UPSTREAM: bpf: Add bpf_send_signal_thread() helper | 原候选 | - |
| W2#203 | `d97be83235c4c2e4c5cb2844ec58eca4208fc3a8` | Toke Høiland-Jørgensen | UPSTREAM: bpf, uapi: Remove text about bpf_redirect_map() giving higher performance | 原候选 | - |
| W2#234 | `07484eab401c2aab87a7fc9b7cf456351e495d56` | Andrii Nakryiko | UPSTREAM: bpf: Switch BPF UAPI #define constants used from BPF program side to enums | 原候选 | - |
| W2#236 | `f6cc7d3d3a255b810ceff7e1b9213a8d086de0b8` | KP Singh | BACKPORT: bpf: Introduce BPF_MODIFY_RETURN | 原候选 | archjit |
| W2#240 | `c26a3b36c635ef9911d12ee1c61ae1b0ae5dfd73` | KP Singh | UPSTREAM: bpf: Add selftests for BPF_MODIFY_RETURN | 原候选 | - |
| W2#254 | `659f8a8cbc3a977f4e9b92e83a5761bcd33a6301` | Carlos Neira | BACKPORT: bpf: Added new helper bpf_get_ns_current_pid_tgid | 原候选 | - |
| W2#255 | `d9d3c3d225e0e1246d8cdad6d2efc2af7cb253c2` | Eelco Chaudron | UPSTREAM: bpf: Add bpf_xdp_output() helper | 原候选 | - |
| W2#277 | `8d5846321a19ebaf09c158bbc835f41a55654379` | Daniel Borkmann | UPSTREAM: bpf: Add netns cookie and enable it for bpf cgroup hooks | 原候选 | - |
| W2#287 | `d57eda1a5be87b693aea9097968ba07a4a302936` | Daniel Borkmann | UPSTREAM: bpf: Enable bpf cgroup hooks to retrieve cgroup v2 and ancestor id | 原候选 | - |
| W2#291 | `2b8b7140255508810776eed6767535313ab8a7ec` | KP Singh | UPSTREAM: bpf: Introduce BPF_PROG_TYPE_LSM | 原候选 | - |
| W2#310 | `2d631c757aa271c027ab8c4012eeeb6450b3a61f` | Joe Stringer | UPSTREAM: bpf: Add socket assign support | 原候选 | - |
| W2#316 | `d4dca93c0d058b9475254620e1c02598bf76e594` | Andrii Nakryiko | BACKPORT: bpf: Implement bpf_link-based cgroup BPF program attachment | 原候选 | - |
| W2#324 | `0faf714c0ed85a337f688f8bec113b37173659f8` | Jakub Wilk | UPSTREAM: bpf: Fix reStructuredText markup | 原候选 | - |
| W2#338 | `246fee616e11be740b86d83af648969c86e42aaa` | Andrii Nakryiko | BACKPORT: bpf: Add support for BPF_OBJ_GET_INFO_BY_FD for bpf_link | 原候选 | - |
| W2#343 | `99e1a65000a28c1a1372445636e350240e3adfd2` | Song Liu | BACKPORT: bpf: Sharing bpf runtime stats with BPF_ENABLE_STATS | 原候选 | - |
| W2#344 | `1c3e3489e05bc1ec7c961aa9ad37e0056300817e` | Stanislav Fomichev | UPSTREAM: bpf: Bpf_{g,s}etsockopt for struct bpf_sock_addr | 原候选 | - |
| W2#349 | `181aa583339c51a20ef0f20072c4dbb6b22a8a74` | Stanislav Fomichev | UPSTREAM: bpf: Allow any port in bpf_bind helper | 原候选 | - |
| W2#351 | `7b56d73e00dcdd65c801638bd828b44f39d096ba` | Yonghong Song | UPSTREAM: bpf: Allow loading of a bpf_iter program | 原候选 | preload_iter |
| W2#352 | `00c559329e32aa5e15660f993b568c143e07adfe` | Yonghong Song | UPSTREAM: bpf: Support bpf tracing/iter programs for BPF_LINK_CREATE | 原候选 | preload_iter |
| W2#355 | `1bcdea452ec450d66d45a172728fb4843f73b199` | Yonghong Song | UPSTREAM: bpf: Create anonymous bpf iterator | 原候选 | preload_iter |
| W2#363 | `a49689de192feb7b062eb732ae17be9a041b0d26` | Yonghong Song | UPSTREAM: bpf: Add bpf_seq_printf and bpf_seq_write helpers | 原候选 | preload_iter |
| W2#367 | `1dc2f9e90787289716689d9ba8a3e63f66e02e99` | Gustavo A. R. Silva | UPSTREAM: bpf, libbpf: Replace zero-length array with flexible-array | 原候选 | - |
| W2#368 | `d521e47f0cb43221b4535d0444b96935d9a37df8` | Quentin Monnet | UPSTREAM: bpf: Minor fixes to BPF helpers documentation | 原候选 | - |
| W2#369 | `fdd9912900a401700a32a3871581c88426a674f9` | Yonghong Song | UPSTREAM: bpf: Change btf_iter func proto prefix to "bpf_iter_" | 原候选 | preload_iter |
| W2#377 | `5157aee74d33d47c9ea2faf34a6c5044b2dcaa00` | Andrey Ignatov | UPSTREAM: bpf: Support narrow loads from bpf_sock_addr.user_port | 原候选 | - |
| W2#381 | `4fa2dccccf6b6f465b131cc115c923fa2f040313` | Andrey Ignatov | UPSTREAM: bpf: Introduce bpf_sk_{, ancestor_}cgroup_id helpers | 原候选 | - |
| W2#394 | `5d1a3f38e25df38e03d5e37c81c8d0e70636c091` | Daniel Borkmann | BACKPORT: bpf: Add get{peer, sock}name attach types for sock_addr | 原候选 | - |
| W2#405 | `ef2dcc246b5f32bcf2c518341d970497cd32cd32` | John Fastabend | UPSTREAM: bpf, sk_msg: Add get socket storage helpers | 原候选 | - |
| W2#407 | `24f79a5bf90e906c4b74fabdff4be03fbd9c2898` | Andrii Nakryiko | UPSTREAM: bpf: Implement BPF ring buffer and verifier support for it | 原候选 | - |
| W2#414 | `7398564e2ac70b70e29afc3e7f78864a522c625f` | David Ahern | BACKPORT: bpf: Add support to attach bpf program to a devmap entry | 原候选 | - |
| W2#415 | `d77431d3e45e1b5de678a2a2ad2394cf992bda4e` | David Ahern | UPSTREAM: xdp: Add xdp_txq_info to xdp_buff | 原候选 | - |
| W2#446 | `7caba25e63d9f7f32144fafef149597aa5e3a102` | Jakub Sitnicki | UPSTREAM: bpf: Add link-based BPF program attachment to network namespace | 原候选 | - |
| W2#449 | `c6065ce58304fd29068c94761c2dbbbd7ca9e101` | Daniel Borkmann | UPSTREAM: bpf: Fix up bpf_skb_adjust_room helper's skb csum setting | 原候选 | - |
| W2#450 | `57a239f7683d5a1853537ada27eaa26901c7f564` | Daniel Borkmann | UPSTREAM: bpf: Add csum_level helper for fixing up csum levels | 原候选 | - |
| W2#462 | `49f6d7b6b581edad24caff962e990a580ae8f648` | Andrii Nakryiko | UPSTREAM: bpf: Fix definition of bpf_ringbuf_output() helper in UAPI comments | 原候选 | - |
| W2#468 | `14172ec5f0b354004efcd2d03a561eaf52388848` | Andrii Nakryiko | BACKPORT: bpf: Switch most helper return values from 32-bit int to 64-bit long | 原候选 | - |
| W2#471 | `b9176e9fdec88f40e20540d00ffaf78fed2bf7e9` | Quentin Monnet | UPSTREAM: bpf: Fix formatting in documentation for BPF helpers | 原候选 | - |
| W2#475 | `ff9551b6284b4d566fa26452a2426bb86def4ff6` | Dmitry Yakunin | UPSTREAM: bpf: Add SO_KEEPALIVE and related options to bpf_setsockopt | 原候选 | - |
| W2#476 | `c1a3874db0b029157572d958c79fa7efe3d99a60` | Yonghong Song | UPSTREAM: bpf: Add bpf_skc_to_tcp6_sock() helper | 原候选 | - |
| W2#477 | `3fa7a1a0055ad29682428d82e14cb67273f71684` | Yonghong Song | UPSTREAM: bpf: Add bpf_skc_to_{tcp, tcp_timewait, tcp_request}_sock() helpers | 原候选 | - |
| W2#478 | `85e9a5f659e3175c31d0326e413328a7b78a47ba` | Yonghong Song | UPSTREAM: bpf: Add bpf_skc_to_udp6_sock() helper | 原候选 | - |
| W2#493 | `90b6df0bc39526d67fc0313242e4b89fc4f5609b` | Song Liu | UPSTREAM: bpf: Introduce helper bpf_get_task_stack() | 原候选 | - |
| W2#505 | `189f2f4698acb0021e63bd6b7ef02dab1391741f` | Lorenzo Bianconi | UPSTREAM: cpumap: Formalize map value as a named struct | 原候选 | - |
| W2#508 | `005a2d599f0e2a48fb74e0fad271a090e8253740` | Lorenzo Bianconi | UPSTREAM: bpf: cpumap: Add the possibility to attach an eBPF program to cpumap | 原候选 | - |
| W2#509 | `46307533c9071abe5b4b082e3f1af9e84a17a732` | Randy Dunlap | UPSTREAM: bpf: Drop duplicated words in uapi helper comments | 原候选 | - |
| W2#512 | `2884cf7cca9d341e150ca7d9e6109fd44b85d528` | Jakub Sitnicki | UPSTREAM: bpf: Introduce SK_LOOKUP program type with a dedicated attach point | 原候选 | - |
| W2#526 | `fa3e3cf1ab9acf30e9990fa639293053a3fd8f1c` | Yonghong Song | UPSTREAM: bpf: Implement bpf iterator for map elements | 原候选 | preload_iter |
| W2#556 | `dd3b5bd2c0403769bb61f955ff942d2b42aab837` | Andrii Nakryiko | UPSTREAM: bpf: Fix bpf_ringbuf_output() signature to return long | 原候选 | - |
| W2#588 | `b859dafb209181f775f46b5caee2e379c157e6fe` | Alexei Starovoitov | BACKPORT: bpf: Add kernel module with user mode driver that populates bpffs. | 新候选（原 union 已含） | preload_iter |
| W2#589 | `dd78094d1b55f926ff52d16d33a3a47218078967` | Tobias Klauser | UPSTREAM: bpf: Fix two typos in uapi/linux/bpf.h | 原候选 | - |
| W2#590 | `e305855c6c0a9e408f7a6b96d2e561851ed1d13d` | Yonghong Song | UPSTREAM: bpf: Implement link_query for bpf iterators | 原候选 | preload_iter |
| W2#608 | `b0b7552e7827f4fe4f57ecac8f70bcea2e14650d` | Martin KaFai Lau | UPSTREAM: tcp: bpf: Add TCP_BPF_DELACK_MAX setsockopt | 原候选 | - |
| W2#609 | `b0ce8a936529b52348855ee0bcf97c55125fd688` | Martin KaFai Lau | UPSTREAM: tcp: bpf: Add TCP_BPF_RTO_MIN for bpf_setsockopt | 原候选 | - |
| W2#618 | `94ba27c47ee7224e2c263530464f288eaf5dc1da` | Martin KaFai Lau | UPSTREAM: bpf: tcp: Add bpf_skops_parse_hdr() | 原候选 | - |
| W2#619 | `9e55fdbc96e56f33d6f92c112bea03a46cc6e0f2` | Martin KaFai Lau | BACKPORT: bpf: tcp: Add bpf_skops_hdr_opt_len() and bpf_skops_write_hdr_opt() | 原候选 | - |
| W2#621 | `a2556a2ab7443a2db1a43449067a43cab6e4e57e` | Martin KaFai Lau | BACKPORT: bpf: tcp: Allow bpf prog to write and parse TCP header option | 原候选 | - |
| W2#622 | `63f6429e3faf0bb24192ca6fa18a01eb37ded4e8` | Martin KaFai Lau | UPSTREAM: tcp: bpf: Optionally store mac header in TCP_SAVE_SYN | 原候选 | - |
| W2#627 | `a11907e5504bb5ff38f9227e7840ba3e392903b9` | KP Singh | UPSTREAM: bpf: Generalize bpf_sk_storage | 原候选 | - |
| W2#656 | `1d95ad86b251e63aeb8196c8f7ca48106e0da1e1` | KP Singh | BACKPORT: bpf: Implement bpf_local_storage for inodes | 原候选 | - |
| W2#657 | `348ad5dea32d9f2d5c177a203ab198229d1ed02e` | KP Singh | UPSTREAM: bpf: Allow local storage to be used from LSM programs | 原候选 | - |
| W2#668 | `46b6d15925102d82ae215d42bcd5340138e96d6f` | Jiri Olsa | UPSTREAM: bpf: Add d_path helper | 原候选 | - |
| W2#671 | `7a880b11ba777de3948bdd489dd65b98ad888077` | Yonghong Song | UPSTREAM: bpf: Make bpf_link_info.iter similar to bpf_iter_link_info | 原候选 | preload_iter |
| W2#681 | `057dfc4c53dbd2f713ffcc83baca0dbec08ff64b` | Alexei Starovoitov | UPSTREAM: bpf: Introduce sleepable BPF programs | 原候选 | archjit |
| W2#682 | `41dd7e817a55ec762e39db938a474abb376b15f9` | Alexei Starovoitov | UPSTREAM: bpf: Add bpf_copy_from_user() helper. | 原候选 | - |
| W2#692 | `06c26e6fa40bab7ecf4905295aa730c249c0e43d` | Song Liu | UPSTREAM: bpf: Fix comment for helper bpf_current_task_under_cgroup() | 原候选 | - |
| W2#698 | `b2a4b7a1b8bbb6b45583d3f87de04115d609bfd9` | YiFei Zhu | UPSTREAM: bpf: Add BPF_PROG_BIND_MAP syscall | 原候选 | - |
| W2#728 | `2ab8a7054139107bdb45e27aa416533139b7547d` | Martin KaFai Lau | UPSTREAM: bpf: Change bpf_sk_release and bpf_sk_*cgroup_id to accept ARG_PTR_TO_BTF_ID_SOCK_COMMON | 原候选 | - |
| W2#729 | `7b35c57041be1465d93044c30f53d0ab4ea662e7` | Martin KaFai Lau | UPSTREAM: bpf: Change bpf_sk_storage_*() to accept ARG_PTR_TO_BTF_ID_SOCK_COMMON | 原候选 | - |
| W2#730 | `d450aa1cc2f16730f3268e339d97aeb434995a38` | Martin KaFai Lau | UPSTREAM: bpf: Change bpf_tcp_*_syncookie to accept ARG_PTR_TO_BTF_ID_SOCK_COMMON | 原候选 | - |
| W2#731 | `877c1831b8a2c3c0f3700e1ceb064cdee55e4ff2` | Martin KaFai Lau | UPSTREAM: bpf: Change bpf_sk_assign to accept ARG_PTR_TO_BTF_ID_SOCK_COMMON | 原候选 | - |
| W2#734 | `d9772202bc4775e7a3db40323ec1dd0e5cba1fa0` | Song Liu | UPSTREAM: bpf: Enable BPF_PROG_TEST_RUN for raw_tracepoint | 原候选 | - |
| W2#745 | `42fcc54e6f46d8ddc7daa10325021eebea96b819` | Alan Maguire | UPSTREAM: bpf: Add bpf_snprintf_btf helper | 原候选 | - |
| W2#747 | `58c902694f2d0d3da887be2250f8865ff2d40cc9` | Alan Maguire | UPSTREAM: bpf: Add bpf_seq_printf_btf helper | 原候选 | - |
| W2#750 | `ede2981f2ecba0f713eba54c48b59c292ab140b5` | Toke Høiland-Jørgensen | UPSTREAM: bpf: Support attaching freplace programs to multiple attach points | 原候选 | - |
| W2#753 | `c6597680749daa11b80e4f5f66ae9a708909471b` | Daniel Borkmann | UPSTREAM: bpf: Add classid helper only based on skb->sk | 原候选 | - |
| W2#777 | `55fb7767d0b79bb81ab740cd6700fe7ba7b42096` | Daniel Borkmann | UPSTREAM: bpf: Add redirect_neigh helper as redirect drop-in | 原候选 | - |
| W2#778 | `5b8b9db28103fd877abd57646656423ff81cdac6` | Song Liu | UPSTREAM: bpf: Introduce BPF_F_PRESERVE_ELEMS for perf event array | 原候选 | - |
| W2#780 | `3e9eef629e8c961c5afe16b0c90c96a073ffe224` | Hao Luo | UPSTREAM: bpf: Introduce pseudo_btf_id | 原候选 | - |
| W2#781 | `a2fe4ccfd76aceeb49a1225c4d489e1b31cd3a93` | Hao Luo | UPSTREAM: bpf: Introduce bpf_per_cpu_ptr() | 原候选 | - |
| W2#782 | `0a5a3181a7ac639077eebc191bd53a747f3bb855` | Hao Luo | UPSTREAM: bpf: Introducte bpf_this_cpu_ptr() | 原候选 | - |
| W2#795 | `2ffbcd26870d834dc4b73e6f79283fe1190e1598` | Jakub Wilk | UPSTREAM: bpf: Fix typo in uapi/linux/bpf.h | 原候选 | - |
| W2#797 | `0dc3b180997a2ddc6cc85e6aeb41105d9f0dc3b5` | Nikita V. Shirokov | UPSTREAM: bpf: Add tcp_notsent_lowat bpf setsockopt | 原候选 | - |
| W2#798 | `debf79e7347ca09cba767f19ce497f9f30306296` | Alexei Starovoitov | UPSTREAM: bpf: Propagate scalar ranges through register assignments. | 原候选 | - |
| W2#800 | `bdba226ede7787b370241eade450f0ef993821e8` | Daniel Borkmann | UPSTREAM: bpf: Improve bpf_redirect_neigh helper description | 原候选 | - |
| W2#811 | `032a06ebd1f6cc0bac5dda00d5e60992ec1e496d` | Daniel Borkmann | BACKPORT: bpf: Add redirect_peer helper | 原候选 | - |
| W2#812 | `af0a05ee58d0b1b98a873e876964bf27556b86ac` | Daniel Borkmann | UPSTREAM: bpf: Allow for map-in-map with dynamic inner array map entries | 原候选 | - |
| W2#816 | `ab9759804c5448751fa1605e5c5d84380fba7d55` | Toke Høiland-Jørgensen | UPSTREAM: bpf: Fix bpf_redirect_neigh helper api to support supplying nexthop | 原候选 | - |
| W2#821 | `31d108c49e5d51a0e69854c50ca9274e16a66bed` | Dmitrii Banshchikov | UPSTREAM: bpf: Relax return code check for subprograms | 原候选 | - |
| W2#823 | `baf4c057a910659bcc536c76572fcc3432043155` | Andrii Nakryiko | UPSTREAM: bpf: Fix enum names for bpf_this_cpu_ptr() and bpf_per_cpu_ptr() helpers | 原候选 | - |
| W2#877 | `fe38290ead9e9c78290e184b4f46651474b8bcf8` | Kuniyuki Iwashima | UPSTREAM: bpf: Fix a typo of reuseport map in bpf.h. | 原候选 | - |
| W2#897 | `d3bcf1ecfc988135474701bc9639d4b17df25d98` | Hengqi Chen | UPSTREAM: bpf: Fix comment for helper bpf_current_task_under_cgroup() | 原候选 | - |
| W2#939 | `aaa480af4d3c15108c86673abef0f726e33a2785` | Stanislav Fomichev | UPSTREAM: bpf: Clarify error expectations from bpf_clone_redirect | 原候选 | - |
| W2#943 | `31ac030ad9543dfccfd3f4a9acc157b8758bdade` | Jordan Rome | UPSTREAM: bpf: Add crosstask check to __bpf_get_stack | 原候选 | - |
| W2#954 | `d767a37ea5c287afbc2ac85696e38380815fee6a` | Eduard Zingerman | UPSTREAM: bpf: Allow reads from uninit stack | 原候选 | - |

## 10. 文件与核对

- `optional-other-w1.txt`：68 行新候选，源序，完整 hash。
- `optional-other-w2.txt`：43 行新候选，源序，完整 hash。
- 本报告：`optional-other-report.md`。
- `optional-other-w1.txt` 中不在原 union 的项（需特别注意）：
`0723b03a2c91b1596dfe10d6a386af7ebe979315`
`def5c1d34573469dc1dae1652bd405651128b6a2`
`056b57767057ecbcd9edd81a3bc9b0e24fade272`
`0fc148759dd2c0f73ec45563577dbc4e7d4e96b5`
`8f9dd04f923547f1dfe330bb01fc75e0f532ac5e`
`84f7e0eb608371269ad99815fb22613fb3b70f7f`
`fa6b1218ac8434a4772840cc6877e4ede16258e0`
`6735f66749657d8cf67e801477aaa9eebdec7e5d`
`53115c94e8b87df21e28b818fe4f9ecc0b6a919e`
`eeb96d176aaccec3df03f9fbcb1aae3c9e17ed5e`
`979cd113d8ff0b26954099131bc8c070eb05ccc0`
`1387e36059616373e0e69a2de850a0d903664ee2`
`ca8645be7ad6598fdde9ed19653aeb51f6e8350e`
`9e316c4dac0046a0691999a7a44a42c13dbc1c63`
`34511969aeda239e23607806f661b794afa45983`
`2e436301cea47decb85e667e155f39c018d840cb`
`0c8932758b09b9d9bd20c366af52d4689851de4c`
`051d86f7d662a8d0a49445a5b542525f47f3e754`
`4f66d9890ef62dff71740614829711fe39d60e79`
`5ef1078e456375a89b892bc9034037ec222b79b2`
`42e46e0e1300688d86e3607bbb1bd2caad1eee8d`
`f27c5589cd455051b1c202ecc0981d15e49534ff`
`f12260a5aafaa5176e6e2035fbba8b5a277a313d`
`fd4ee678996a204c7652e192acc78ee0adc4345e`
`87af46eb0bbc8a09913cf2e78b9006dbd3d607f3`
`d94e7982bd3492464639e9d9f81bfa3438f691d3`
`a4604ad6447ea4a087cb86d72edaac99c9a205a2`
`7a653bfef3d43d16f9941046e30c7c1732853557`
`8dc1e0cea8828ef1e358ad0daf509ee47e484795`
`5054fc2c65e389f4da916d20cc5c222937a3cd15`
`29ac0b052fa5ba95ac5a9cd466628ecd51c27f2e`
`1debbe06573ccfe6f70db9b6340e74e532c4f5c0`
`fbe18fa30a682b276f6374796ed1da1ea3937f72`
`19df1c339bfa21fc5f066b23eced2a6b7d743e1b`
`a2b71659e2ea29f34c9739200fab1939a9ce2401`
`b8529ca02374fc85cc131452eeba5d01c9eaab6a`
`bbd3f89440d2cfd504ce6a35f55b37d730ecffc1`
`b5aa61a89befa0727f15b68a23ee6354666c0005`
`a7c5aa625f605cf6c61f7a91fc41c9f931e68b1c`
`3a9dc09fdb70ea90d910ba4bfc6c36df9e8d1de2`
`7ca629981ac940f8b4fe8ac2da4911ace387b7d1`
`44574857acb9ae83368af57357741a04aad2f1ce`
`9b279fa307c6ea67cafe79fae351cd04042d7d03`
`abf592939fe0b5bdab238bf54d3b4fa01d5975c0`
`339418276ed9a1fdd1d64f6c09f6c506f8d8f9be`
`9c5ae64bc68c74c889c802abdd0b470901e02486`
`8d787883e7525d9c598aae6c0ea1505430ed8c9f`
`0ec8331ea7728ab2d28f07d325952d948e7b17b3`
`a3babbf4c212d5fec81b7ca4ed5273fa2d91e824`
- `optional-other-w2.txt` 中不在原 union 的项：
`681fab1bb3f5ca57d8fb308bb4223976a3f2ebd1`
`42292e00148a96b70f86d63103d055801a2bcd07`
`4badb2cb0935dc5132b9bb1eb68368ca0199436c`
`e506508b1b44cf146fd5e0dbbc949d6ff13dd3dd`
`64c7cbc58a2a708e4f88f2997c633853dd05d618`
`bbc43c29fb22831a56859729e8a26bbd30d48045`
`80e6986b3174b6ef9dafb8ef696839a163412485`
`3805fa8d809d87ed55b35759ad63b89207f1a8da`
- 核验：W1/W2 first-parent 非 merge 范围及作者过滤结果如上；内核仓库工作树在生成前后均应为干净（见最终回复核对）。
