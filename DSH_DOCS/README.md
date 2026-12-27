# DSH 项目

> **2026-12-27**：用户终止了原定的 crDroid 13 / Android 17 阶段路线，并切换到标准分支。原 Pzqqt 内核工作已合并、归档并写入说明文档；DSH 工作区只保留五个项目目录，全部 DSH 文档保存在本目录。新方向待用户后续安排。

DSH 工作区位于 `/home/kmzs/DSH`，当前只保留五个项目目录；本目录是全部 DSH 文档的归档副本。工作区只修改这五个项目，不修改用户用于同步和构建的 `/home/kmzs/crDroid`。最终可刷机镜像由用户在 crDroid 中构建并刷入。

## 原项目背景（历史）

原计划把 Redmi K30 4G / POCO X2（`phoenix`）的 crDroid 内核切换到 Pzqqt 的 Linux 4.14 内核，按顺序补齐 Clang/LLVM 构建兼容、清理旧 KernelSU hooks、合入 LA.UM.9.1.r1、研究并回移 Android 17 所需的 5.10 BPF、接入 BakaSU/NoMount、处理完整 crDroid 构建兼容，最后恢复 VINTF 内核检查。

该计划已终止。已完成的内容和剩余问题只作为归档记录保留：

- 阶段计划与验收（已归档）：[docs/archive/roadmap.md](docs/archive/roadmap.md)
- 阶段 3 编译闭环与过程资料：[docs/archive/stage3-bpf/](docs/archive/stage3-bpf/README.md)
- 技术结论与经验：[docs/engineering-notes.md](docs/engineering-notes.md)
- 未完成事项：[docs/deferred.md](docs/deferred.md)

## 当前分支

五个仓库当前都在标准分支上；完整映射和远端默认分支见 [docs/status.md](docs/status.md) 和 [docs/repositories.md](docs/repositories.md)。

| 仓库 | 当前分支 |
| --- | --- |
| `android_kernel_xiaomi_sm6150` | `17.0-phoenix` |
| `android_device_xiaomi_phoenix` | `17.0` |
| `android_device_xiaomi_sm6150-common` | `17.0-phoenix` |
| `proprietary_vendor_xiaomi_phoenix` | `17.0` |
| `proprietary_vendor_xiaomi_sm6150-common` | `17.0-phoenix` |

### 原内核工作归档

- 归档分支：`pzqqt-17.0-phoenix-20261227`（内核仓库本地与远端同名分支）。
- 原 `stage3-bpf` 已删除（本地和远端）；原 `pzqqt-17.0-phoenix` 已改名并推送为时间戳归档分支。
- 归档分支的 `DSH_DOCS/` 目录保存全部 DSH 文档（`README.md`、`AGENTS.md`、`docs/`）以及 [DSH_NOTES.md](https://github.com/kmzs123/android_kernel_xiaomi_sm6150/blob/pzqqt-17.0-phoenix-20261227/DSH_DOCS/DSH_NOTES.md)；后者记录主要改动、验证状态、未完成事项和构建注意点。
- 当前检出的 `17.0` / `17.0-phoenix` 标准分支不包含该归档工作。

## 工作区

| 目录 | 用途 |
| --- | --- |
| `android_kernel_xiaomi_sm6150/` | 内核 |
| `android_device_xiaomi_phoenix/` | phoenix 设备树 |
| `android_device_xiaomi_sm6150-common/` | sm6150 公共设备树 |
| `proprietary_vendor_xiaomi_phoenix/` | phoenix vendor |
| `proprietary_vendor_xiaomi_sm6150-common/` | sm6150 公共 vendor |

DSH 工作区当前只保留这五个项目目录；全部文档保存在本目录（归档分支的 `DSH_DOCS/`）。原 `logs/`、`.stage3-bpf/` 非文档文件、构建脚本和临时输出已清理。

## 文档导航

| 文档 | 内容 |
| --- | --- |
| [AGENTS.md](AGENTS.md) | 项目常驻规则（含计划终止说明） |
| [docs/status.md](docs/status.md) | 当前分支、远端默认分支、归档和清理结果 |
| [docs/repositories.md](docs/repositories.md) | 仓库、当前分支、归档分支和上游来源 |
| [docs/engineering-notes.md](docs/engineering-notes.md) | 稳定技术结论和踩坑记录 |
| [docs/deferred.md](docs/deferred.md) | 未完成/暂缓事项 |
| [docs/archive/README.md](docs/archive/README.md) | 原计划文档与阶段 3 过程资料索引 |

## 文档约定

- 稳定性分层：`AGENTS.md` 和 `docs/` 中的主题文档记录相对稳定的规则、事实与归档；`docs/status.md` 只记录当前会变化的状态。
- 实况优先：如果文档与仓库实际状态冲突，以五个仓库的 `git` 状态为准，并更新 `docs/status.md`。
- 用户指示优先：如果文档和用户最新指示冲突，以用户最新指示为准，并在完成工作后同步修订文档。
