# 阶段 3 过程资料（归档）

> 这些文档原位于工作区 `.stage3-bpf/`。2026-12-27 工作区清理时，Markdown 记录移入本目录；原始日志、临时二进制、构建目录、pahole 工具和脚本已删除。

## 文件索引

- [compile-closure-notes.md](compile-closure-notes.md)：阶段 3 编译闭环和各轮真机失败/修复过程（Round 23–41）。
- [bpf-backport-audit-20261225.md](bpf-backport-audit-20261225.md)：BTF/BPF 回移审计。
- [btf-toolchain-research.md](btf-toolchain-research.md)：vmlinux BTF 与 pahole 工具链调研。
- [arm64-trampoline-research.md](arm64-trampoline-research.md)：arm64 BPF trampoline / ftrace direct-call 路线调研。
- [preload-umh-research.md](preload-umh-research.md)：BPF_PRELOAD / bpfilter 调研。
- [optional-af-xdp-report.md](optional-af-xdp-report.md)：AF_XDP / XDP_SOCKETS 候选分析。
- [optional-bpf-lsm-report.md](optional-bpf-lsm-report.md)：BPF_LSM 候选分析。
- [optional-other-report.md](optional-other-report.md)：其他可选 BPF 特性候选分析。
- [archive/20261226-before-docs-cleanup/](archive/20261226-before-docs-cleanup/)：2026-12-26 文档清理前的旧文档快照。

## 已清理的工作文件

- `logs/` 下的全部日志目录（boot pstore、热点 hostapd、post-boot 抓取、构建日志等）。
- `.stage3-bpf/` 下未归档的文本分析、patch bundle、BTF 二进制、临时模块/头文件、`musl-aarch64`、`tools/pahole-v1.32` 等。
- `.kernel-stage0-build.sh`、`.kernel-stage3-build.sh` 和临时输出目录。

文档正文中仍可能引用这些历史路径或日志文件；它们已不存在，只作为当时的操作记录保留。当前有效的分支、验证状态和归档说明见 [../../status.md](../../status.md) 以及内核归档分支的 `DSH_DOCS/DSH_NOTES.md`。
