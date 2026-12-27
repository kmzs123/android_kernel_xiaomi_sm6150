# 项目状态

> 当前有效状态、归档与工作区整理结果；历史过程见 [docs/archive/](archive/README.md)。
> 最后更新：2026-12-27
> 计划状态：原定阶段路线已终止；本次归档与工作区整理已完成，新方向待用户后续安排。

## 当前工作区

| 仓库 | 当前分支 | HEAD | 备注 |
| --- | --- | --- | --- |
| `android_kernel_xiaomi_sm6150` | `17.0-phoenix` | `e9e5db55e04f` | 标准分支；原 Pzqqt 工作归档在 `pzqqt-17.0-phoenix-20261227` |
| `android_device_xiaomi_phoenix` | `17.0` | `fe4898c` | 标准分支 |
| `android_device_xiaomi_sm6150-common` | `17.0-phoenix` | `4ef90699` | 标准分支 |
| `proprietary_vendor_xiaomi_phoenix` | `17.0` | `b625d76` | 标准分支 |
| `proprietary_vendor_xiaomi_sm6150-common` | `17.0-phoenix` | `1318e4a` | 标准分支 |

五个仓库工作区干净。远端 fork 的默认分支也已统一到上述标准分支：

- `android_kernel_xiaomi_sm6150`：`17.0-phoenix`
- `android_device_xiaomi_phoenix`：`17.0`
- `android_device_xiaomi_sm6150-common`：`17.0-phoenix`
- `proprietary_vendor_xiaomi_phoenix`：`17.0`
- `proprietary_vendor_xiaomi_sm6150-common`：`17.0-phoenix`

## 原阶段工作归档

- 内核原 `stage3-bpf` 已合并到 `pzqqt-17.0-phoenix`，并在该分支新增说明文档 `DSH_DOCS/DSH_NOTES.md`。
- 内核本地和远端分支 `pzqqt-17.0-phoenix` 已重命名为 `pzqqt-17.0-phoenix-20261227`，并已推送。
- 内核 `stage3-bpf` 已从本地和远端删除。原内核远端默认分支 `pzqqt-17.0-phoenix` 和 `stage3-bpf` 已不存在，默认分支现为 `17.0-phoenix`。
- DSH 全部文档（`README.md`、`AGENTS.md`、`docs/`）已完整移入归档分支的 `DSH_DOCS/` 目录，`DSH_NOTES.md` 也位于该目录；DSH 工作区只保留五个项目目录，不再保留文档。
- 归档分支说明文档 `DSH_DOCS/DSH_NOTES.md` 记录了分支来源、主要改动、真机验证状态、未完成事项和重新构建注意点。原开发日志、临时二进制和 `.stage3-bpf` 非 Markdown 文件已随工作区清理移除。
- 其他仓库对应的远端 `pzqqt-*` 分支保留（如 `pzqqt-17.0` / `pzqqt-17.0-phoenix`），用于配套设备侧历史分支；本地旧 `pzqqt-*` 分支和内核的 `stage3-bpf-pre-arm64` 已清理。本次没有删除任何远端分支。

## 已完成的原阶段工作（摘要）

- 阶段 0/0.5：Pzqqt 4.14.336 在 crDroid Clang/LLVM 工具链下单独编译通过；清理旧 KernelSU hooks。
- 阶段 1：合并 LA.UM.9.1.r1-16400 的 base、audio-kernel、fw-api、qcacld-3.0 和 qca-wifi-host-cmn 更新。
- 阶段 3（部分完成）：回移 5.10 BPF 核心与已选特性；vmlinux BTF/BPF_LSM 暂缓，BTF 对象加载和 BPF 核心保留。
- Android 17 兼容修复：`sched_param` UAPI、ext4 扩展 mount options 与 `no_sehash_xattr`、qpnp-smb5 `charging_enabled`、`close_range` 与 fdtable ALIGN 修复、WPA3 热点所需的 `NL80211_ATTR_SAE_PWE`（`d783a7af6d1c`）。
- 真机：`1bd295534d22` (#9) 成功启动；close_range/dnsmasq 正常；WPA2 热点可启动；WPA3 修复尚未真机验证；LTE/Wi-Fi 在早期版本验证；`bpf.progs_loaded` 仍缺 root 严格复核。

## 尚未完成的问题

保留在 [deferred.md](deferred.md)，主要包括：

- WPA3 热点与客户端认证未验证。
- 3 个 pre-W1 BPF 稳定修复、`clone3`/`epoll_pwait2`、`414a7215eb56` fdtable trimming。
- 可选系统 BPF 程序的 BPF atomic/BTF 缺口、ftrace/cgroup 启动 WARNING。
- BakaSU/NoMount、完整 crDroid 构建兼容和 VINTF 内核检查恢复未推进。

> 原阶段路线和验收标准已归档到 [archive/roadmap.md](archive/roadmap.md)；当前不再按原阶段计划推进。新方向由用户后续指定。

## 工作区清理结果

当前 `/home/kmzs/DSH` 只保留五个项目目录：

- 五个项目目录：kernel、device phoenix、device sm6150-common、vendor phoenix、vendor sm6150-common。

`README.md`、`AGENTS.md`、`docs/` 已全部移入归档分支的 `DSH_DOCS/` 目录。

已删除：

- `logs/` 全部日志（原 40M）。
- `.stage3-bpf/` 的临时二进制、审计辅助文件、工具和构建物（其中 Markdown 已移入 [archive/stage3-bpf/](archive/stage3-bpf/README.md)）。
- `.kernel-stage0-build.sh`、`.kernel-stage3-build.sh` 和临时构建目录（若存在）。

## 文档导航

- 当前仓库/分支/上游映射：[repositories.md](repositories.md)
- 稳定技术结论：[engineering-notes.md](engineering-notes.md)
- 暂缓/未完成项：[deferred.md](deferred.md)
- 归档计划与阶段 3 过程材料：[archive/README.md](archive/README.md)
- 内核归档分支说明：分支 `pzqqt-17.0-phoenix-20261227` 中的 `DSH_DOCS/DSH_NOTES.md`；完整 DSH 文档快照在同一 `DSH_DOCS/` 目录
