# 仓库、分支与上游参考

> 当前 HEAD 和阶段状态见 [status.md](status.md)。本文记录仓库角色、当前分支、归档分支和上游来源。
> 原阶段计划已于 2026-12-27 终止，原计划文档见 [archive/](archive/README.md)。

## 1. 工作仓库

| 本地目录 | 当前分支 | HEAD | 当前作用 |
| --- | --- | --- | --- |
| `android_kernel_xiaomi_sm6150` | `17.0-phoenix` | `e9e5db55e04f` | 标准分支；原 Pzqqt 工作归档在 `pzqqt-17.0-phoenix-20261227` |
| `android_device_xiaomi_phoenix` | `17.0` | `fe4898c` | phoenix 设备树标准分支 |
| `android_device_xiaomi_sm6150-common` | `17.0-phoenix` | `4ef90699` | sm6150 公共设备树标准分支 |
| `proprietary_vendor_xiaomi_phoenix` | `17.0` | `b625d76` | phoenix vendor 标准分支 |
| `proprietary_vendor_xiaomi_sm6150-common` | `17.0-phoenix` | `1318e4a` | sm6150 公共 vendor 标准分支 |

- 五个仓库的 `origin` 均指向 `kmzs123` 的 fork；当前工作区干净。
- 五个远端仓库的默认分支与上述当前分支一致：kernel、device sm6150-common、vendor sm6150-common 为 `17.0-phoenix`；device phoenix、vendor phoenix 为 `17.0`。
- 当前检出的标准分支不包含原 Pzqqt 阶段 3 的归档提交；原工作保存在内核归档分支。
- 设备/公共设备/vendor 仓库的远端旧 `pzqqt-*` 分支仍然保留（例如 `pzqqt-17.0`、`pzqqt-17.0-phoenix`），用于对应归档内核的设备侧分支；本地旧 `pzqqt-*` 分支已清理，远端没有删除。

### 内核归档分支

- 分支名：`pzqqt-17.0-phoenix-20261227`（本地和 `origin` 同名分支；原 `origin/pzqqt-17.0-phoenix` 已删除）。
- 内容：Pzqqt 4.14.336 基线、阶段 0/0.5/1 与阶段 3 的已实施改动；说明文档 `DSH_DOCS/DSH_NOTES.md` 与 DSH 现有文档快照（`README.md`、`AGENTS.md`、`docs/`）统一保存在 `DSH_DOCS/` 目录。
- 原内核 `stage3-bpf` 本地和远端均已删除。
- 归档说明文档地址：<https://github.com/kmzs123/android_kernel_xiaomi_sm6150/blob/pzqqt-17.0-phoenix-20261227/DSH_DOCS/DSH_NOTES.md>。

## 2. 上游与参考源

### 2.1 内核

- Pzqqt 上游：<https://github.com/Pzqqt/android_kernel_xiaomi_sm6150-1>，`paradox-rerebase`。
- 用户 fork：<https://github.com/kmzs123/android_kernel_xiaomi_sm6150>。
- crDroid 参考：<https://github.com/crdroidandroid/android_kernel_xiaomi_sm6150>。原阶段的主要参考分支是 `17.0`、`17.0-sweet2`、`16.0-phoenix`；`17.0-phoenix` 是当前 fork 中检出的标准分支。
- 原阶段查找社区修复时忽略作者为 `kmzs123` 的提交；该规则保留在 [AGENTS.md](../AGENTS.md) 中。
- 原 Pzqqt 基线和阶段 3 的完整导入/审计记录见 [archive/stage3-plan.md](archive/stage3-plan.md) 与 [archive/stage3-bpf/](archive/stage3-bpf/README.md)。当前默认内核分支已不是 Pzqqt 工作分支。

### 2.2 设备树与 vendor

- phoenix 设备树 fork：`kmzs123/android_device_xiaomi_phoenix`；当前标准分支 `17.0`。
- sm6150-common 设备树 fork：`kmzs123/android_device_xiaomi_sm6150-common`；当前标准分支 `17.0-phoenix`。
- phoenix vendor fork：`kmzs123/proprietary_vendor_xiaomi_phoenix`；当前标准分支 `17.0`。
- sm6150-common vendor fork：`kmzs123/proprietary_vendor_xiaomi_sm6150-common`；当前标准分支 `17.0-phoenix`。
- 原 Pzqqt 适配使用的是设备侧的 `pzqqt-17.0` / `pzqqt-17.0-phoenix` 分支；这些分支仍保留在 fork 中，作为归档内核的配套参考。
- 参考实现仍优先看 `crdroidandroid` 对应仓库；sweet / sweet2 只作参考，不照搬设备专用配置。

### 2.3 分支命名规律

- `15.0` / `16.0` / `17.0`：通常对应 sweet 分支名；是否有设备代号需按仓库实际分支判断。
- `15.0-sweet2` / `16.0-sweet2` / `17.0-sweet2`：sweet2。
- `15.0-phoenix` / `16.0-phoenix` / `17.0-phoenix`：phoenix（Redmi K30 / POCO X2）相关分支；当前 fork 的标准工作分支为 `17.0-phoenix`（sm6150 公共仓库）和 `17.0`（phoenix 设备/vendor 仓库）。
- 原 Pzqqt 工作分支为 `pzqqt-17.0` / `pzqqt-17.0-phoenix`；内核的 `pzqqt-17.0-phoenix` 已归档为 `pzqqt-17.0-phoenix-20261227`。
- 分支之间只有有限通用性；参考其他设备时看上游 `crdroidandroid`，不要依赖 `kmzs123` fork 是否已同步。

## 3. 配置入口（历史与当前）

原 Pzqqt 适配曾将 crDroid 的默认 `vendor/sdmsteppe-perf_defconfig` + `vendor/phoenix.config` 组合替换为 Pzqqt 的 `phoenix_defconfig`。该配置入口和设备侧配套改动保存在设备仓库的 `pzqqt-*` 分支和内核归档分支中；当前检出的标准分支按各自上游默认配置工作。重新构建归档内核时请使用 Pzqqt 配套设备分支，不要混用标准分支的设备侧配置。

当前检出分支中仍可观察到以下与内核适配相关的设置（以实际 `git` 为准）：

- `android_device_xiaomi_sm6150-common/product.prop`：`ro.bpf.kver_override=5.10.239`。
- `android_device_xiaomi_sm6150-common/sm6150.mk`：`PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false`（原计划的临时覆盖；后续是否恢复由新方向决定）。
- 设备 common 的 fstab 保留 `no_sehash_xattr`，ueventd 保留 `charging_enabled`；这些设置需要匹配的内核支持。

## 4. 同步与分支使用

- 源码修改在 DSH 中完成，提交后推送到 `kmzs123` 的 fork。
- 用户在自己的 `~/crDroid` 中按路径同步这些仓库；Agent 不直接修改 `/home/kmzs/crDroid`。
- 当前工作分支和远端默认分支均为 `17.0` / `17.0-phoenix`；原 Pzqqt 归档分支用于查阅和恢复旧工作。
- 历史实验中基于 crDroid 内核的分支、混合了多个阶段的分支不能作为当前归档基线；如远端仍有，只能当参考。
