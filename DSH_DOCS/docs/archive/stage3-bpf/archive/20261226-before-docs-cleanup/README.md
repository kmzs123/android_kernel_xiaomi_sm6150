# Pzqqt 内核适配 crDroid 13 / Android 17

本项目用于把 Redmi K30 4G / POCO X2（`phoenix`）的 crDroid 内核切换到 Pzqqt 的 Linux 4.14 内核。目标是在尽量保留 Pzqqt 内核特性的前提下，补齐 Android 17 所需的 BPF、编译工具链和构建兼容性，最终用这套内核启动 crDroid 13，并接回用户现有的 BakaSU / NoMount 工作流。

工作目录是 `/home/kmzs/DSH`。完整源码位于用户自己的 `/home/kmzs/crDroid`，最终可刷机镜像由用户在 crDroid 中构建并刷入；Agent 只修改 DSH 下的项目并推送到 `kmzs123` 的 fork，但可以按 crDroid 当前的方式做内核验证编译，不修改 crDroid。

Pzqqt 留下的 `build.sh` 只有历史参考价值，不能作为构建入口。

## 当前路线

1. 从原版 Pzqqt 4.14.336 和原版配置出发，参考 crDroid 当前的 Clang/LLVM 工具链与 kbuild 方式，先解决单独编译问题。
2. 原版编译通过后，立即清理 Pzqqt 自带的旧 KernelSU hooks。
3. 跟进并合入 LA.UM.9.1.r1 更新；这一阶段必须在 BPF 之前完成。
4. 先研究 `ro.bpf.kver_override=5.10.239` 是否必要，以及 OpenELA 4.14.357 的价值和它与 BPF 的优先级；由用户判断 BPF 目标、是否合入 OpenELA。
5. 按研究结论实现必要的 BPF/BTF；若确认需要 5.10，则移植完整 5.10 栈。
6. 处理 BakaSU / NoMount。
7. 处理完整 crDroid 系统构建中暴露的兼容问题。
8. 移除 `PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false`，恢复 VINTF 内核检查默认开启并验证。

遇到问题优先查社区并 cherry-pick 上游/社区已有提交，确实没有再自己写。

查找上游/社区修复时，作者为 `kmzs123` 的提交一律忽略，不作为参考或 cherry-pick 来源。

不要只看本地 `git` 历史；当前环境提供联网搜索和网页获取时，应同时搜索 GitHub PR/issue、其他上游项目和社区。

目前处于阶段 0（原版基线编译）。最新分支、提交和下一步以 [docs/status.md](docs/status.md) 为准。

## 工作区

| 目录 | 用途 |
| --- | --- |
| `android_kernel_xiaomi_sm6150/` | 内核，基于 Pzqqt |
| `android_device_xiaomi_phoenix/` | phoenix 设备树 |
| `android_device_xiaomi_sm6150-common/` | sm6150 公共设备树 |
| `proprietary_vendor_xiaomi_phoenix/` | phoenix vendor |
| `proprietary_vendor_xiaomi_sm6150-common/` | sm6150 公共 vendor |

这五个仓库都允许修改，但只服务于 phoenix，不要求保持对其他 sm6150 设备的通用性。

## 文档导航

| 文档 | 内容 | 何时读 |
| --- | --- | --- |
| [AGENTS.md](AGENTS.md) | 项目常驻工作规则 | 每次会话开始 |
| [docs/status.md](docs/status.md) | 当前分支、状态、下一步 | 每次开始工作前读取；完成阶段工作后更新 |
| [docs/requirements.md](docs/requirements.md) | 目标、范围、协作约束、Git 规则 | 开始新阶段或需要判断边界时 |
| [docs/repositories.md](docs/repositories.md) | 仓库、分支、上游参考和配置入口 | 需要同步、对照上游或切换分支时 |
| [docs/roadmap.md](docs/roadmap.md) | 阶段划分、每阶段任务和验收标准 | 规划工作或判断是否进入下一阶段时 |
| [docs/engineering-notes.md](docs/engineering-notes.md) | 技术背景、已知坑和历史教训 | 改代码前，尤其是编译、BPF、KSU 相关工作时 |

## 文档约定

- **稳定性分层**：`AGENTS.md` 和 `docs/` 中除 `status.md` 外的主题文档记录相对稳定的规则与事实；`docs/status.md` 只记录会频繁变化的当前状态。
- **状态只写一处**：当前 HEAD、验证状态和下一步以 `docs/status.md` 为准；`docs/repositories.md` 只维护仓库角色、目标分支和上游映射。
- **状态不是日志**：`docs/status.md` 只保留当前有效事实、下一步和阻塞，不堆叠历史过程。历史结论只提炼成技术经验，不按时间顺序记录。
- **用户指示优先**：如果文档和用户最新指示冲突，以用户最新指示为准，并在完成工作后同步修订文档。
- **实况优先**：如果 `docs/status.md` 和仓库实际状态冲突，以 `git` 实际状态为准，并更新 `docs/status.md`。
