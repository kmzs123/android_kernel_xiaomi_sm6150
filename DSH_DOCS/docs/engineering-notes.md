# 技术背景与经验记录

> **2026-12-27**：原阶段计划已终止；本文保留为技术参考，所述内核改动位于归档分支 `pzqqt-17.0-phoenix-20261227`。
> 记录稳定的技术结论、边界和踩过的坑。当前状态见 [status.md](status.md)，原阶段计划见 [stage3-plan.md](archive/stage3-plan.md)，阶段 3 详细历史见 [compile-closure-notes.md](archive/stage3-bpf/compile-closure-notes.md)。原阶段规范见 [requirements.md](archive/requirements.md)。

## 1. Android 17 与 BPF 目标

- Pzqqt 基线是 Linux 4.14.336；crDroid 13 / Android 17 通过 `ro.bpf.kver_override=5.10.239` 选择 BPF 程序版本。阶段 2 已确认保留该 override，目标为 5.10 BPF 核心运行时；删除或降低 override 不足以提供 Android 17 所需功能。
- **BPF 对象 BTF 与 vmlinux BTF 不同**：Android 17 加载 BPF 对象所需的 `BPF_BTF_LOAD` 由 `CONFIG_BPF_SYSCALL` 和 `kernel/bpf/btf.c` 提供，不要求 `CONFIG_DEBUG_INFO_BTF`。vmlinux 自带 BTF 才需要 pahole，主要供 CO-RE 和 BPF_LSM attach 使用。
- 主参考 crDroid `17.0`、`17.0-sweet2`、`16.0-phoenix` 都没有启用 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`；本树当前也不启用，详见 [deferred.md](deferred.md)。BPF 对象 BTF、BPF 核心和已选特性仍保留。
- 原阶段 3 已启用 BPF 核心、kTLS/TLS + `BPF_STREAM_PARSER`、`XDP_SOCKETS`、`BPF_LIRC_MODE2`、BPF cgroup sysctl、arm64 ftrace/BPF trampoline 等；`BPF_PRELOAD`/`BPFILTER` 按 GKI 5.10 关闭（它们需要目标 userprogs 的 libc/libelf）。
- Android 17 后续 QPR 可能要求更高的 BPF 版本；当前只按 26Q2 目标评估，5.15/未来版本以后另行研究。阶段 2 的完整证据和 OpenELA 讨论见 [stage2-research.md](archive/stage2-research.md)。

## 2. 构建与工具链

- crDroid 当前使用 Clang `r596125`（22.0.2）、`CC=clang`、`LD=ld.lld`、`LLVM=1`、`LLVM_IAS=1`，并传入预编译 host sysroot、`HOSTCFLAGS`、`HOSTLDFLAGS` 和 host 工具。不要用 Pzqqt 遗留的 `build.sh`。
- 阶段 0 已回移 Clang target 推断、vDSO32 的 Clang 集成汇编/`ld.lld` 路径、BoringSSL `extract-cert`、arm64 弱符号写法和若干告警修复；`LLVM_POLLY` 关闭以避免 Polly/ISL 断言。设备树不再附加 `CROSS_COMPILE`。
- `resolve_btfids` 的 host `ld` 依赖已通过 `c8a950d0d3b9`（本地 `8fbb1faba235`）修复；此问题只在启用 BTF 构建时出现。
- **pahole**：crDroid 预编译的宿主 pahole v1.25 在本树 Clang/LTO 构建下会错误编码 per-CPU BTF 变量，内核 BTF 校验报 `BPF:Invalid offset`；pahole v1.32 已验证正确。当前不启用 vmlinux BTF，因此不需要更新宿主 pahole；以后重新启用 BTF/BPF_LSM 时必须先处理工具版本，见 [deferred.md](deferred.md)。
- **完整 crDroid 构建的 UAPI 头冲突**：Soong 的 `generated_kernel_includes` 会把内核 `headers_install` 的输出加入 vendor 编译。旧内核 `include/uapi/linux/sched/types.h` 仍定义 `struct sched_param`，与 bionic `sched.h` 冲突，`hardware/qcom-caf/sm8150/display/libdrmutils` 等编译会报 `redefinition of 'sched_param'`。修复使用主参考 crDroid 的提交 `344f1241`（Linux `sched/headers: Move 'struct sched_param' out of uapi, to work around glibc/musl breakage`）：从 UAPI 移除该结构，改在 `include/linux/sched.h` 内定义。本项目已 cherry-pick 为 `ad611c28ac8e`；如果以后更新或回退内核，要确认导出头不再定义 `struct sched_param`。
- **persist 的 `no_sehash_xattr` 挂载选项**：设备 fstab 给 `/mnt/vendor/persist` 使用了 `no_sehash_xattr`；Pzqqt 4.14 原树不支持该 ext4 选项，启动日志会出现 `EXT4-fs: Unrecognized mount option "no_sehash_xattr"`，persist 不能挂载，随后 adsprpcd 读不到 sensors registry、ADSP `sensor_process` 崩溃（`SNS_REG_INIT`）。主参考 crDroid `17.0` 含 `945e505142b9`（扩展 mount options）和 `712420778484`（`no_sehash_xattr`）；本树已补回为 `ab2e4c25fff2`、`651d927d00ca`。除非确认接受 restorecon 行为变化，否则不要通过删除 fstab 选项绕过。
- **Lineage Health 与充电 sysfs 权限**：开机时 `system_server` 会等待 AIDL `vendor.lineage.health.IChargingControl/default`。健康服务依次尝试 `battery_charging_enabled`、`charging_enabled`、`input_suspend`、`qcom-battery/input_suspend`；若都无法读写，构造器会一直循环而不注册服务，系统停在开机动画，最终 `zygote-fatal` 重启。设备树 `ueventd.rc` 已改为只放行 `charging_enabled`（本地 `d8355ab8`），因此内核必须提供 qpnp-smb5 的 `POWER_SUPPLY_PROP_CHARGING_ENABLED`（主参考 `17.0` 的 `8801dfc2cac5`）。本树已补回为 `ea9ae347d6c8`。以后若启动卡在开机动画且日志反复报缺少 `IChargingControl`，先检查健康服务对电池节点的 `access()` 结果和 ueventd/驱动是否匹配。
- **Android 17 spawn 与 `close_range`**：bionic `libc/bionic/spawn.cpp` 在 `POSIX_SPAWN_CLOEXEC_DEFAULT` 路径调用 `close_range(3, ~0U, CLOSE_RANGE_CLOEXEC)`；若内核没有该 syscall，子进程会在 exec 前 `_exit(127)`。netd 打开的 dnsmasq 通过 posix_spawn 启动，症状是 `netd: Failed to send update command to dnsmasq (Broken pipe)`、`Tethering: ERROR setting DNS forwarders failed ... Remote I/O error (code 121)`，AP 能启动但随即反复关闭；hostapd 的 `Could not set channel` 只是 AP 被拆掉后的次生日志。内核必须包含主参考 `17.0` 的 close_range/`CLOSE_RANGE_CLOEXEC` 回移；本树已补回为 `0c56333579e5`。排查此类 spawn 失败时先检查 syscall 是否存在，而不是先怀疑 Wi-Fi 驱动或 BPF。
- **close_range 回移必须带 `d711d91fb460`**：`b1c5d0c12244` 在 `sane_fdtable_size()` 中先做 `max_fds = ALIGN(max_fds, BITS_PER_LONG)` 再 `min`；正常 fork 传入 `NR_OPEN_MAX`（`~0U`）时会溢出为 0，子进程 fdtable 被截断到 64 个 fd。表现为 zygote 报 `failed to execute idmap2`、`OverlayConfig: static overlays targeting "android" not loaded`，进而 `WebViewUpdateServiceImpl2` 报 `No available by default WebView Provider`，system_server 崩溃循环、卡开机动画。必须同时包含 `d711d91fb460`（`fs: fix fd table size alignment properly`，把 ALIGN 放到 `min` 之后）；本树已补为 `1bd295534d22`。不要把 `b1c5d0` 单独摘出。
- **Android 17 hostapd WPA3 热点与 `NL80211_ATTR_SAE_PWE`**：SoftAp 安全类型为 WPA3_SAE_TRANSITION/SAE 时，hostapd 在 `set_ap` 中发送 `NL80211_ATTR_SAE_PWE`（hostapd UAPI 编号 298）。如果内核没有该属性（本树此前 `NL80211_ATTR_MAX=284`），hostapd 又不对它做 `nl80211_attr_supported` 检查，`NEW_BEACON` 就会返回 `-EINVAL`；hostapd 日志表现为 `nl80211: sae_pwe=...` 后紧接 `Beacon set failed`。WPA2_PSK 不发送该属性，所以会正常启动。本树已在 `d783a7af6d1c` 回移 `SAE_PWE` 支持，并补齐 285–298 的 nl80211 UAPI 编号、`nl80211_sae_pwe_mechanism`、`cfg80211_crypto_settings.sae_pwe` 及 nl80211 解析/policy；不能只把属性定义成 285 或只改 hostapd。以后排查 WPA3 热点先看 hostapd 的 `Maximum supported attribute ID` 和 `nl80211: sae_pwe` 行。
- 构建脚本不要修改 ccache 或全局工具环境来绕过问题；优先回移上游/社区已有的编译修复。`dtbo.img` 使用 python3（本地 `0afd230de2ef`）。
- Agent 只修改 `/home/kmzs/DSH`；`/home/kmzs/crDroid` 是用户同步和构建区，Agent 不修改。最终镜像与刷机由用户完成。

## 3. LA.UM.9.1.r1

- 阶段 1 已把 base、audio、fw-api、qcacld 更新到 `LA.UM.9.1.r1-16400-SMxxx0.QSSI14.0`。`qca-wifi-host-cmn` 当前使用同线分支 `wlan-cmn.driver.lnx.2.0.r31-rel` 的 `5aaf9088`（与参考树 16400 host-cmn merge 的第二 parent 相同）；该仓库的 LA.UM tag 对象存在指向 qcacld 提交的异常，以后跟进前要重新核对 tag。
- `data-kernel` 未重新合并但**没有源码缺口**：当前树 11700 合并、参考树 12900 合并与 CodeLinaro 12700–16400 tags 的第二 parent/peel 都是 `1869a32`；`techpack/data` 只构建 `rmnet_perf`/`rmnet_shs` 模块，`CONFIG_EMAC_DWC_EQOS` 未启用。IPA/rmnet_data 属于 base 内核仓库。
- `qca-wifi-host-cmn` 是 WLAN 主机驱动的公共代码，与 `qcacld-3.0` 一起编译；模块/固件兼容性最终要由真机 Wi-Fi 验证，vendor firmware blobs 未随源码更新。
- 阶段 1 每次更新前都要核对各仓库的 tag 指向、基线和本地特性，不能只凭版本名覆盖文件。

## 4. 设备树、DTB 与 VINTF

- 设备树继续使用 Pzqqt 的 `phoenix_defconfig`；不要把 crDroid 的 `vendor/sdmsteppe-perf_defconfig` 加 `vendor/phoenix.config` 组合作为 base，这会替换 Pzqqt 的 Phoenix 配置。
- 刷机时 `boot`、`recovery`、`dtbo` 必须来自同一套内核源码和同一次构建；不要混用旧 crDroid 的 `dtbo.img` 或 Pzqqt `build.sh` 生成的已签名镜像。
- `PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false` 是当前临时覆盖，计划在阶段 6 移除、恢复默认检查并验证；不要把它当作永久方案。

## 5. KernelSU / BakaSU / NoMount

- 旧 KernelSU hooks 已在阶段 0.5 从通用内核路径和 `drivers/staging/{Kconfig,Makefile}` 接入点清理，`drivers/kernelsu` 旧目录暂时保留。
- BakaSU / NoMount 在阶段 4 按用户脚本接入；不要恢复旧 KernelSU hooks。

## 6. 参考、上游与提交规则

- **参考优先级（用户 2026-12-26 明确）**：基线是 Pzqqt；主要参考是 `crdroidandroid/android_kernel_xiaomi_sm6150` 的 `17.0`、`17.0-sweet2`、`16.0-phoenix`；次要参考是社区其他仓库（包括 W1/W2 的直接补丁来源 LineageOS `qcom-sm8150-20`）。
- 查社区修复时使用 `crdroidandroid` 上游，不使用作者为 `kmzs123` 的提交；结合联网搜索/网页获取，再把线索落到具体 commit。不要只看本地 `git` 历史。
- 上游/社区有现成修复时优先 cherry-pick（`git cherry-pick -x -s`，保留原作者和 Signed-off-by）；没有现成提交时才自写，并在提交信息说明原因。
- 一个提交只解决一个问题；撤销用 revert 或改写历史。不要改写已确认的基线历史，不要用“修正上一提交”冒充撤销。
- 分支与仓库角色见 [repositories.md](repositories.md)。当前主参考没有再使用 `17.0-phoenix`（上游当前主参考是 `16.0-phoenix`）。

## 7. 常见坑

- **能编译不等于能启动**：每次启动验证必须看 pstore/recovery 日志，不能用构建 rc=0 代替。
- 不要同时引入多个独立变量（构建、BPF、root、整包、VINTF 分阶段）；否则无法定位失败来源。
- 不要把“关闭功能”当作默认修复；确需配置取舍时说明影响并取得用户同意。当前 BTF/BPF_LSM 关闭是用户明确决定，见 [deferred.md](deferred.md)。
- **状态只写在 [status.md](status.md)**；历史细节写进 [compile-closure-notes.md](archive/stage3-bpf/compile-closure-notes.md) 或 archive，不要继续堆进状态文档。
- **当前工作区与用户构建区不要混淆**：分支、提交以 DSH 的 `git` 状态为准，不凭 crDroid 构建区推断。

## 8. 后续与暂缓

- vmlinux BTF/BPF_LSM（含 pahole 工具升级）、3 个 pre-W1 BPF 稳定修复见 [deferred.md](deferred.md)。
- OpenELA 4.14.357 按用户决定排在阶段 3 真机启动验证之后，再单独合入和验证。
- 5.15+ BPF 与未来 Android QPR 要求在 5.10 目标稳定后再评估。
