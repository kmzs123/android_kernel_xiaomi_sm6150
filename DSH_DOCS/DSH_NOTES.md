# DSH 内核工作归档说明

> 归档日期：2026-12-27（Asia/Shanghai）
> 适用项目：Redmi K30 4G / POCO X2（phoenix），Pzqqt Linux 4.14.336 内核，目标系统 crDroid 13 / Android 17。
> 本地归档分支：`pzqqt-17.0-phoenix-20261227`。
> 原开发分支 `stage3-bpf` 已删除（本地和远端）。
> 本文件随归档分支保存，不是当前持续开发分支的一部分。
> 本分支的全部 DSH 文档保存在 `DSH_DOCS/` 目录；DSH 工作区只保留五个项目目录。

## 1. 为什么归档

用户于 2026-12-27 终止原定的阶段路线（原计划依次推进构建兼容、KernelSU hooks 清理、LA.UM.9.1.r1、5.10 BPF、BakaSU/NoMount、完整 crDroid 构建和 VINTF 检查恢复），并转向标准分支继续工作。本分支保留此前在 DSH 工作区完成的内核成果，便于以后查阅或恢复。

原计划的详细记录已从 DSH 的 `.stage3-bpf/` 整理到本分支的 `DSH_DOCS/docs/archive/`；本次工作区清理移除了日志、临时脚本和构建辅助文件。DSH 的全部文档已移入本分支的 `DSH_DOCS/`，DSH 工作区不再保留文档；当前分支与状态以 `DSH_DOCS/docs/status.md` 为准。

## 2. 分支与提交

- 本分支从 Pzqqt `pzqqt-17.0-phoenix` 的提交 `f90ec5738ea6` 开始。
- 原 `stage3-bpf`（最终提交 `d783a7af6d1c`）已合并到本分支；合并为线性快进，合并后相对 `f90ec5738ea6` 共 2406 个提交。
- 本归档分支额外包含 `DSH_DOCS/DSH_NOTES.md` 和全部 DSH 文档归档提交。
- 归档分支名：`pzqqt-17.0-phoenix-20261227`。
- 原 `stage3-bpf` 已在本地和远端删除；更早的本地分支 `stage3-bpf-pre-arm64` 也已清理（其历史包含在已合并的 `stage3-bpf` 历史中）。

与归档配套的 DSH 设备/供应商分支（对应远端 `pzqqt-*` 分支保留，本地旧分支已清理）：

- `android_device_xiaomi_phoenix`：`pzqqt-17.0`（`45f4d1d`，包含 `TARGET_KERNEL_CONFIG := phoenix_defconfig`）。
- `android_device_xiaomi_sm6150-common`：`pzqqt-17.0-phoenix`（`ace4c448`，包含 `no_sehash_xattr`、ueventd `charging_enabled` 等设备侧改动）。
- 两个 vendor 仓库：`pzqqt-17.0` / `pzqqt-17.0-phoenix`。

当前工作区使用的标准分支（不包含本归档提交）：

- 内核、sm6150 common 设备树、sm6150 common vendor：`17.0-phoenix`。
- phoenix 设备树、phoenix vendor：`17.0`。

远端 fork 状态：`origin/pzqqt-17.0-phoenix` 已删除，归档分支已推送为 `origin/pzqqt-17.0-phoenix-20261227`；`origin/stage3-bpf` 已删除。删除旧默认分支后，GitHub 的默认分支变为 `17.0-phoenix`。其他仓库的远端 `pzqqt-*` 分支保留，未删除。

## 3. 已完成并纳入本分支的主要改动

- 阶段 0/0.5：适配 crDroid 的 Clang/LLVM 工具链完成 Pzqqt 4.14.336 单独编译；清理旧 KernelSU hooks；保留 `phoenix_defconfig`。
- 阶段 1：合并 LA.UM.9.1.r1-16400 的 base、audio-kernel、fw-api、qcacld-3.0 和 qca-wifi-host-cmn 更新。
- 阶段 3（部分完成）：回移 5.10 BPF 核心、map/helper、verifier、JIT、BTF 对象加载、ringbuf、local storage、BPF trampoline、bpf_iter、cgroup BPF、kTLS/TLS、XDP_SOCKETS、BPF_LIRC_MODE2、BPF cgroup sysctl、arm64 ftrace/direct-call 等。
  - vmlinux BTF 和 BPF_LSM 根据主参考保持关闭，`BPF_PRELOAD`/`BPFILTER` 也保持关闭。
- Android 17 兼容修复：
  - `sched_param` UAPI 冲突（`ad611c28ac8e`）。
  - ext4 扩展 mount options 与 `no_sehash_xattr`（`ab2e4c25fff2`、`651d927d00ca`）。
  - Lineage Health 所需的 qpnp-smb5 `charging_enabled` 节点（`ea9ae347d6c8`）。
  - bionic `close_range`/`CLOSE_RANGE_CLOEXEC` 回移（`0c56333579e5` 等）以及必须成对存在的 fdtable ALIGN 修复 `d711d91fb460`（`1bd295534d22`）。
  - Android 17 hostapd 的 WPA3 SAE PWE 支持：补回 `NL80211_ATTR_SAE_PWE`（值 298）及 285–298 的 nl80211 UAPI 编号、`nl80211_sae_pwe_mechanism`、`cfg80211_crypto_settings.sae_pwe`、解析和 NLA policy（`d783a7af6d1c`）。

## 4. 真机验证状态

已观察到的结果（原 DSH 日志已清理，以下为归档记录摘要）：

- 内核 `1bd295534d22`（构建号 #9）成功启动：`sys.boot_completed=1`、开机动画停止、SELinux Enforcing；此前 idmap2/static overlay/WebView provider 导致的启动崩溃循环消失。
- 更早的 `ea9ae347d6c8`（#7）确认 Wi-Fi、LTE 数据、ping、Lineage Health 服务工作；`NetBpfLoad` 未见致命失败，但 `bpf.progs_loaded` 因无 root/SELinux 限制无法由 shell 读取。
- 热点：dnsmasq 启动正常（close_range 问题解决）；WPA2-Personal 可以开启热点。WPA3_SAE_TRANSITION 在 `d783a7af6d1c` 中添加 SAE PWE 支持后尚未真机验证；WPA3 客户端认证也没有验证。
- `d783a7af6d1c` 只做了 `net/wireless/` 目标编译（rc=0），没有重新构建完整内核并刷机验证。

## 5. 尚未完成或保留的问题

- WPA3 热点和 WPA3 客户端认证未验证；若 AP 可启动但客户端 SAE 认证失败，仍需检查 qcacld external-auth/SAE 路径。
- 3 个 pre-W1 BPF 稳定修复尚未回移。
- `414a7215eb56`（`close_range()` descriptor table trimming）依赖更晚的 fdtable 重构，未纳入。
- 主参考的 `clone3`、`epoll_pwait2` 等 Android 17 兼容 syscall 未回移。
- 可选系统 BPF 程序仍存在旧 verifier 不支持的 BPF atomic 等问题；vmlinux BTF/BPF_LSM 暂缓。
- 启动日志中的 ftrace/`cgroup_setup_root` WARNING、`com.xiaomi.market` 崩溃（非内核问题）仍在。
- BakaSU/NoMount、完整 crDroid 构建和 VINTF 内核检查恢复未推进。

## 6. 重新构建本归档时的注意点

- 内核配置入口是 `arch/arm64/configs/phoenix_defconfig`；使用 Pzqqt 的配置路径，不要把 crDroid 的 `vendor/sdmsteppe-perf_defconfig` 与 `vendor/phoenix.config` 组合成新基线。
- 使用 crDroid 当前的 Clang/LLVM 和 kbuild 方式；不要使用 Pzqqt 遗留的 `build.sh`（硬编码旧工具链）。
- 设备树需要从远端配套使用上面的 `pzqqt-*` 分支（本地旧分支已清理）；尤其是设备树的 fstab `no_sehash_xattr` 需要本内核的 ext4 支持，ueventd 的 `charging_enabled` 需要本内核的 qpnp-smb5 节点。
- 最终 `boot.img`、`dtbo.img`、`recovery.img` 由用户在 crDroid 中构建、刷入；本归档没有包含最终可刷镜像。
- 本归档的 `pzqqt-17.0-phoenix` 内核分支与 DSH 当前工作区使用的标准 `17.0-phoenix` 分支不是同一条历史线；切换到标准分支后不会自动带上本归档改动。

## 7. 相关 DSH 文档

本分支 `DSH_DOCS/` 中的文档（DSH 工作区只保留五个项目目录，不再保留文档）：

- `docs/status.md`：终止计划后的最终分支与工作区状态。
- `docs/repositories.md`：仓库、分支与上游映射。
- `docs/engineering-notes.md`：技术结论和踩坑记录。
- `docs/archive/`：原阶段 2/3 计划、编译闭环记录和本次归档过程材料。

原 `.stage3-bpf/` 的 Markdown 记录已移入 `DSH_DOCS/docs/archive/stage3-bpf/`；原始日志、临时二进制和构建辅助文件已随工作区清理移除。
