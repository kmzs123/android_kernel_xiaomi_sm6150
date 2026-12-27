# 仓库、分支与上游参考

> 当前 HEAD 和阶段状态见 [status.md](status.md)。本文只记录仓库角色、目标分支和参考来源。

## 1. 工作仓库

| 本地目录 | 当前工作分支 | 来源 | 当前作用 |
| --- | --- | --- | --- |
| `android_kernel_xiaomi_sm6150` | `pzqqt-17.0-phoenix` | Pzqqt `paradox-rerebase`（Linux 4.14.336） | 内核基线 |
| `android_device_xiaomi_phoenix` | `pzqqt-17.0` | crDroid 设备树适配 | 使用 Pzqqt `phoenix_defconfig` |
| `android_device_xiaomi_sm6150-common` | `pzqqt-17.0-phoenix` | crDroid 公共设备树适配 | 已移除内核配置的公共赋值 |
| `proprietary_vendor_xiaomi_phoenix` | `pzqqt-17.0` | crDroid vendor 适配 | 当前未改内核相关内容 |
| `proprietary_vendor_xiaomi_sm6150-common` | `pzqqt-17.0-phoenix` | crDroid vendor 适配 | 当前未改内核相关内容 |

- 五个目录的远程均指向 `kmzs123` 自己的 fork。
- 在编写本文时，内核分支为 `pzqqt-17.0-phoenix`；设备 phoenix 分支为 `pzqqt-17.0`；设备 common、公共 vendor 为 `pzqqt-17.0-phoenix`；phoenix vendor 为 `pzqqt-17.0`。
- 当前内核分支是原版 Pzqqt，不含 OpenELA、BPF 或 root 改动。设备树已先把配置入口调整为 Pzqqt 的 `phoenix_defconfig`。

## 2. 上游与参考源

### 2.1 内核

- Pzqqt 上游：<https://github.com/Pzqqt/android_kernel_xiaomi_sm6150-1>，`paradox-rerebase`。
- 用户 fork：<https://github.com/kmzs123/android_kernel_xiaomi_sm6150>。
- crDroid 参考：<https://github.com/crdroidandroid/android_kernel_xiaomi_sm6150>。**参考优先级（用户 2026-12-26 明确）**：基线是 Pzqqt；主要参考分支是 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考是社区（全网）其他仓库，例如 LineageOS 的 `qcom-sm8150-20`（当前 W1/W2 补丁的直接来源）。
- 用户 fork 中的分支只用于确认本地基线和分支状态；查找社区修复时以 `crdroidandroid` 上游为准，并忽略作者为 `kmzs123` 的提交。
- 2026-12-26 核对主参考配置：这些分支的 ARM64 配置及 `phoenix.config` 片段（`vendor/sdmsteppe-perf_defconfig`、`sweet_defconfig`）均未启用 `CONFIG_DEBUG_INFO_BTF`（`17.0-sweet2` 的 `sweet_defconfig` 明确 `not set`；`17.0`/`16.0-phoenix` 的配置未包含且 Kconfig 默认 n）和 `CONFIG_BPF_LSM`（`sweet_defconfig` 明确 `not set`）。`CONFIG_BPF_SYSCALL`/`CONFIG_BPF_JIT` 启用。
- 内核基线只能是 Pzqqt；crDroid 内核分支只用来对照配置、补丁和构建方式。
- 本地 clone 和 remote 只是某一时刻的快照；查询最新分支、PR、issue、其他 fork 或上游项目时，可以使用联网搜索和网页获取，再把结果落到具体 commit 核实。

### 2.2 设备树与 vendor

- phoenix 设备树 fork：`kmzs123/android_device_xiaomi_phoenix`；当前工作分支 `pzqqt-17.0`。
- sm6150-common 设备树 fork：`kmzs123/android_device_xiaomi_sm6150-common`；当前工作分支 `pzqqt-17.0-phoenix`。
- phoenix vendor fork：`kmzs123/proprietary_vendor_xiaomi_phoenix`；当前工作分支 `pzqqt-17.0`。
- sm6150-common vendor fork：`kmzs123/proprietary_vendor_xiaomi_sm6150-common`；当前工作分支 `pzqqt-17.0-phoenix`。
- 参考实现优先看 `crdroidandroid` 对应仓库；sweet / sweet2 只作参考，不要照搬设备专用配置。

### 2.3 分支命名规律

- `15.0` / `16.0` / `17.0`：sweet。
- `15.0-sweet2` / `16.0-sweet2` / `17.0-sweet2`：sweet2。
- `15.0-phoenix` / `16.0-phoenix`：phoenix（Redmi K30 / POCO X2），当前主要参考取 `16.0-phoenix`；`17.0-phoenix` 不在 crdroidandroid 当前分支列表中。
- 没有设备代号的分支（例如 `16.0-ksu`、`17.0-ksu`）默认按 sweet 处理，不能当成 phoenix。
- 分支之间只有有限通用性；参考其他设备时要看上游 `crdroidandroid`，不要依赖 `kmzs123` fork 是否已同步。

## 3. 配置入口

crDroid 的设备配置原本通过公共设备树和 phoenix fragment 组合：

- `android_device_xiaomi_sm6150-common/BoardConfigCommon.mk` 原本设置 `TARGET_KERNEL_CONFIG := vendor/sdmsteppe-perf_defconfig`；
- phoenix 的 `BoardConfig.mk` 原本追加 `vendor/phoenix.config`；
- Pzqqt 内核没有 crDroid 期望的 `vendor/phoenix.config`，且它的 `vendor/sdmsteppe-perf_defconfig` 与 Pzqqt 的 `phoenix_defconfig` 不是同一套配置。

当前 phoenix 适配采用：

- 公共设备树的 `TARGET_KERNEL_CONFIG` 赋值已移除；
- phoenix 设备树设置 `TARGET_KERNEL_CONFIG := phoenix_defconfig`；
- 不使用 crDroid 的旧 base + fragment 组合。

后续不要为了省事把 crDroid 的 `sdmsteppe-perf_defconfig` 当底、把 `phoenix.config` 拼到 Pzqqt 上；那会把 Pzqqt 的 Phoenix 配置替换成旧 stock 配置。需要新增配置项时，优先单独说明其必要性和影响。

当前与内核适配相关的两个设备设置：

- `android_device_xiaomi_sm6150-common/product.prop` 保留 `ro.bpf.kver_override=5.10.239`，其必要性待阶段 2 研究。
- `android_device_xiaomi_sm6150-common/sm6150.mk` 保留 `PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false`，计划在阶段 6 移除该覆盖、恢复默认开启。

## 4. 同步与分支使用

- 源码修改在 DSH 中完成，提交后推送到 `kmzs123` 的 fork。
- 用户在自己的 `~/crDroid` 中按路径同步这些仓库；Agent 不直接改那棵树。
- 报告时说明分支名和提交，避免用户同步到错误的分支。
- 历史实验中基于 crDroid 内核的分支、混合了多个阶段的分支不能作为当前基线；如远端仍有，只能当参考。
