# BTF / resolve_btfids 工具链调研摘要（2026-12-25）

来源：只读调研 subagent `btf-tooling-a`，仓库 `/home/kmzs/DSH/android_kernel_xiaomi_sm6150`，分支 `stage3-bpf`，HEAD `62f539faa4d0`；调研未修改文件、未运行编译。原始结论已记录在此，供后续实施复核。

## 核心发现

- 本地所有 refs 及 `/home/kmzs/crDroid` 均无 `tools/bpf/resolve_btfids` 工具源码/历史；当前整个 `tools/bpf` 目录不存在。
- `lib/Kconfig.debug` 中完全没有 `config DEBUG_INFO_BTF`（只有 `DEBUG_INFO_DWARF4` 等）；即使 defconfig 写 `CONFIG_DEBUG_INFO_BTF=y` 也会被 Kconfig 丢掉。
- `include/linux/btf_ids.h` 仍使用 `.type symbol, @object`；上游 `11bb2f7a` 改为 `STT_OBJECT`，否则 arm/LLVM 交叉汇编可能报 `unrecognized symbol type`。
- `tools/lib/bpf` 只有旧文件（`bpf.c/bpf.h/libbpf.c/libbpf.h` 等），没有 `btf.c/btf.h/libbpf.map/libbpf_errno.c/nlattr.c/str_error.c`；当前 `libbpf.c` 已引用不存在的 `btf.h`/`str_error.h`，说明 W2 的 libbpf 同步不完整。
- v5.10 `resolve_btfids` 依赖 BTF-capable libbpf（`btf__parse()`、`btf__get_nr_types()`、`btf__type_by_id()`、`btf__name_by_offset()`、`btf_is_*()`、`libbpf_get_error()`）；旧 4.19 libbpf 也不够。
- 上游工具首提交 `fbbb68de80a45ad66b66600bee275485c5073aa7`；v5.10 文件为 `.gitignore/Build/Makefile/main.c`。从首提交到 v5.10 的关键修复：`11bb2f7a`（交叉编译/STT_OBJECT）、`f86ca3cffef1`（改用 btf__parse）、`d48556f4`、`51f6463a`、`193a983c`、`a5f53b1d`（支持 set 符号）、`1eb832ac`、`dc3652d3`、`c8a950d0`、`22e8ebe3`。
- v5.10 之后本环境必需：`0e3a1c902ffb56e9fe4416f0cd382c97b09ecbf6`（`tools/resolve_btfids: Build with host flags`；AOSP 有 `9e332a14f325`），让工具接收 crDroid 的 `HOSTCFLAGS/HOSTLDFLAGS`（sysroot/libelf/libz 路径）；5.10.151 的 `ecad3312111798d84dac1ce6a853e0ac9de8d505`（`kbuild: Add skip_encoding_btf_enum64 option to pahole`）。
- 当前树已有 `scripts/link-vmlinux.sh` 的 `gen_btf()`（pahole 版本检查 >=1.13、pahole -J、objcopy 提取 .BTF、vmlinux 重链）和 `${RESOLVE_BTFIDS} vmlinux`；缺的是 Kconfig、工具、libbpf/headers、top Makefile 构建入口、pahole flags。
- `include/asm-generic/vmlinux.lds.h` 的 BTF 段已由 `CONFIG_DEBUG_INFO_BTF` 守卫，无需改 arm64 lds；`file_layout.h`/`arm64` 相关未发现额外缺口（以实际编译为准）。
- `/home/kmzs/crDroid` 有完整用户态 libbpf/bpftool 源码可作 API 对照；crDroid prebuilts 已有 pahole v1.25 和 libelf 头/库；系统 glibc2.17 sysroot 有 zlib，无系统 libelf 开发包。

## 建议实施顺序

1. `lib/Kconfig.debug` 增加 `CONFIG_DEBUG_INFO_BTF`（参照 v5.10/`c3a8154b50c3`；`depends on DEBUG_INFO`，建议加 `!DEBUG_INFO_SPLIT && !DEBUG_INFO_REDUCED`）。
2. `include/linux/btf_ids.h` 的 `@object` → `STT_OBJECT`（上游 `11bb2f7a` 部分）。
3. 同步 v5.10 `tools/lib/bpf` 全量及必要 tools 头文件（至少 `tools/lib/{zalloc.c,ctype.c}`、`tools/include/linux/{zalloc.h,ctype.h,ring_buffer.h,filter.h}`、`tools/include/uapi/linux/{btf.h,if_xdp.h,if_link.h,netlink.h,ethtool.h}`；按报错再补 `perf_event.h`、`scripts/bpf_helpers_doc.py`）。本树 `tools/include/uapi/linux/bpf.h` 已是 5.10+（157 个 FN），不要降级。
4. 导入 v5.10 `tools/bpf/resolve_btfids/{.gitignore,Build,Makefile,main.c}`。
5. 适配 resolve_btfids Makefile：接收 crDroid `HOSTCFLAGS/HOSTLDFLAGS`（4.14 变量名），向 libbpf/subcmd 子 make 传 `EXTRA_CFLAGS`、导出 `LDFLAGS`（参考 `0e3a1c90`）。
6. 构建入口：
   - `tools/Makefile` 增加 `bpf`/`bpf/%`；
   - 新增最小 `tools/bpf/Makefile`（`resolve_btfids` 目标）或 v5.10 版本；
   - top `Makefile` 增加 `has_libelf`（使用 `HOSTCFLAGS/HOSTLDFLAGS`，不再仅在 `CONFIG_STACK_VALIDATION` 内定义）、`resolve_btfids_target`、`prepare-resolve_btfids`，挂到 `prepare`。
7. pahole flags：可加入 `scripts/pahole-flags.sh`（或等效逻辑），pahole >=1.24 追加 `--skip_encoding_btf_enum64`；按版本处理 `--skip_encoding_btf_vars` 等；`gen_btf()` 使用 `pahole -J ${PAHOLE_FLAGS}`。当前树 `gen_btf` 只调 `pahole -J`，且现有 1.25 pahole 会默认产生 5.10 内核不支持的 `BTF_KIND_ENUM64`。
8. 配置：最终 `phoenix_defconfig` 增加 `CONFIG_DEBUG_INFO_BTF=y`、建议 `CONFIG_DEBUG_INFO_DWARF4=y`（避免 Clang 22 DWARF5 风险），并启用 BPF_LSM；确保 `CONFIG_LSM` 包含 `bpf`。当前 `.kernel-out-stage3/.config` 暂未启用 BTF（开发配置），A 项完成前需验证后启用。

## 验证要点

- 构建日志出现 `BTF ... .btf.vmlinux.bin.o` 与 `BTFIDS vmlinux`，无 `FAILED unresolved symbol`、`load BTF from vmlinux`、`pahole ... not available/too old`、`No libelf found`、`BPF API too old`。
- `readelf -S vmlinux | grep -E '\.BTF|\.BTF_ids'`，确认 `.BTF_ids` 非空；`tools/bpf/resolve_btfids/resolve_btfids` 存在且可执行。
- 启动后 `/sys/kernel/btf/vmlinux` 存在非空；BPF_LSM 的 verify/attach 不再因 `btf_vmlinux`/`attach_btf_id` 失败，且 `CONFIG_LSM` 包含 `bpf`。
- BTF 中不应出现 5.10 不支持的 `BTF_KIND_ENUM64`/`DECL_TAG`/`TYPE_TAG`/`FLOAT`。

## 风险

- 同步 `tools/lib/bpf`/tools headers 面较大；该目录与 perf 等共用，本阶段只影响内核 `Image` 构建路径，后续 tools 构建需一起验证。
- Clang 22 + host tools 的 `-Werror` 可能触发新警告；优先回移上游警告修复，必要时只对 host tools 放宽，不能靠关闭内核功能。
- pahole/enum64、DWARF5 与 Clang 22、libelf/zlib 的 host flags 是主要失败点；要保留日志中的具体报错再定向修复。
- `CONFIG_DEBUG_INFO_BTF` 关闭时 BPF_LSM attach 必然失败；当前阶段不得把“关闭 BTF 后编译通过”当成 A 项完成。
