# 阶段 3 编译闭环记录（2026-12-25–2026-12-27）

> **已归档**：原阶段计划于 2026-12-27 终止；此文件从工作区 `.stage3-bpf/` 移入 `docs/archive/stage3-bpf/`。原始日志、临时构建物和工具已删除，文中路径仅作历史记录。当前状态见 [../../status.md](../../status.md)。

> Round 41 当前状态：内核 HEAD 为 `d783a7af6d1c`；用户用 `1bd295534d22` 的 #9 已正常启动，并确认把热点安全类型改为 WPA2-Personal 后热点正常。WPA3_SAE_TRANSITION 下 hostapd 发送 `NL80211_ATTR_SAE_PWE`（298），本树原先 `NL80211_ATTR_MAX=284`，导致 `NEW_BEACON` 返回 `-EINVAL`。已回移 `SAE_PWE` 支持并补齐 UAPI 属性编号 285–298，`net/wireless/` 编译 rc=0，已推送 `origin/stage3-bpf`；待用户刷机验证 WPA3 与阶段 3 其余验收。

## Round 41：回移 SAE PWE 支持，修复 Android 17 WPA3 热点启动失败

- 现象：用户用 `1bd295534d22`（#9）正常启动；热点默认安全类型为 `WPA3_SAE_TRANSITION`（`SoftApConfiguration.SecurityType=2`）时无法启动，改为 WPA2-Personal 后可启动。日志在 `logs/hotspot-still-failing-20261227-1233/` 与 `logs/hotspot-verbose-20261227-0448/`。
- 证据：verbose 日志中，Wi-Fi 连接时 5GHz ch36/80MHz 与关闭 Wi-Fi 后 2.4GHz ch11/20MHz 两次尝试都失败，排除 STA+AP 并发和带宽；两次 hostapd 都打印 `nl80211: key_mgmt_suites=0x402`（PSK+SAE）、`nl80211: sae_pwe=0`，随后 `nl80211: Beacon set failed: -22 (Invalid argument)`。hostapd 打印内核最大属性 ID 为 284；`NL80211_ATTR_SAE_PWE` 在 hostapd UAPI 中为 298。hostapd 只在 SAE key management 时调用 `nl80211_put_sae_pwe()`，且不检查该属性是否受内核支持。`Interworking Probe Response` 只是告警。
- 修复：在 `d783a7af6d1c` 中参考 upstream `9f0ffa418483`（Android gs `baa3ea76e480`）回移 SAE PWE 支持；由于本树缺少 285–297 的上游属性，按 hostapd UAPI 补齐这些属性编号并保留 `SAE_PWE=298`，新增 `nl80211_sae_pwe_mechanism`、`cfg80211_crypto_settings.sae_pwe`、`nl80211_crypto_settings()` 的解码与范围为 1–3 的检查，以及 `NL80211_ATTR_SAE_PWE` 的 NLA_U8 policy。未改设备树，未改 hostapd/crDroid。
- 验证：`phoenix_defconfig` + `make net/wireless/` 编译 rc=0（日志 `logs/stage3-build46-sae-pwe-net-wireless.log`）；确认 `NL80211_ATTR_SAE_PWE=298`、`__NL80211_ATTR_AFTER_LAST=299`。已推送 `origin/stage3-bpf`。该树未实现 `SAE_PASSWORD`/SAE offload；qcacld 未声明 `WPA_DRIVER_FLAGS2_SAE_OFFLOAD_AP`，hostapd 走非 offload 路径，因此本次只需要 `SAE_PWE` 以通过 `set_ap`。WPA3 热点/客户端认证尚未真机验证。
- 后续：用户更新到 `d783a7af6d1c`，重建/重刷，先验证 WPA3 热点启动，再用支持 WPA3 的客户端测试认证与上网；若 AP 启动后 SAE 客户端失败，再检查 qcacld 的 SAE/external-auth 支持。阶段 3 其余验收见 `docs/status.md`。

## Round 40：修复 close_range 回移的 fdtable ALIGN 溢出导致的启动失败

- 现象：用户用 `0c56333579e5` 的 #8 内核启动卡在开机动画。日志在 `logs/boot-hang-close-range-20261227-1139/`：system_server 每约 10 秒抛 `java.lang.RuntimeException: Failed to create service com.android.server.webkit.WebViewUpdateService`，根因 `android.util.AndroidRuntimeException: No available by default WebView Provider`；zygote 报 `failed to execute idmap2`，OverlayConfig 报 `'idmap2 create-multiple' failed: no mutable="false" overlays targeting "android" will be loaded`；当前 WebView 包本身存在（PackageManager 能看到 `/data/app/.../com.google.android.webview`），但 provider 配置 overlay 未加载。
- 根因：Round 39 回移了 `b1c5d0c12244`（`fs: fd tables have to be multiples of BITS_PER_LONG`），但漏掉主参考紧接着的 `d711d91fb460`（`fs: fix fd table size alignment properly`）。前者的 `sane_fdtable_size()` 先 `ALIGN(max_fds, BITS_PER_LONG)`；正常 fork 经 `dup_fd(oldf, NR_OPEN_MAX, ...)` 传入 `~0U`，先 ALIGN 溢出为 0，再被夹到 `NR_OPEN_DEFAULT`（64），导致所有子进程只继承前 64 个 fd。`ExecuteBinary()` 在 fork 前创建的 idmap2 管道 fd 位于高位，子进程 `dup2` 失败/被信号杀死，父进程记录 `failed to execute idmap2`；随后 static overlay 失效，WebView provider 配置缺少 Google WebView，system_server 启动到 WebViewUpdateService 即崩溃重启。
- 修复：`git cherry-pick -x -s d711d91fb460`，本地提交 `1bd295534d22`；把 `ALIGN()` 移到 `min(count, max_fds)` 之后，保留正常 fork 的全部 fd。`fs/file.o` 编译 rc=0（日志 `logs/stage3-build45-fdtable-fix-fs.log`），已推送 `origin/stage3-bpf`。该修复是 Round 39 close_range 系列的必需配套；`414a7215eb56` 的 fdtable trimming refactor 仍未纳入。
- 后续：用户更新到 `1bd295534d22`、重建/重刷，确认 system_server 能通过 WebViewUpdateService 并完成启动；启动后再复测热点。用户已安装的 WebView APK 与系统数据未改动，Agent 未修改 crDroid。

## Round 39：修复 Android 17 热点缺失 close_range 导致的 dnsmasq 启动失败

- 现象：用户测试热点时 AP 能建立（`Soft AP is started`），但 `netd` 报 `Failed to send update command to dnsmasq (Broken pipe)`，`Tethering` 随即报 `ERROR setting DNS forwarders failed, ... Remote I/O error (code 121)` 与 `Error in setDnsForwarders`，然后 AP 被关闭并在数秒内反复重开；hostapd 随后报 `Could not set channel for kernel driver` / `Failed to request a scan ... ret=-19` 是 AP 已被拆除后的次生错误。日志在 `logs/hotspot-failure-20261227-0849/`。
- 根因：Android 17 的 bionic `libc/bionic/spawn.cpp` 在 `POSIX_SPAWN_CLOEXEC_DEFAULT` 下调用 `close_range(3, ~0U, CLOSE_RANGE_CLOEXEC)`，失败就会 `_exit(127)`；`system/netd/server/TetherController.cpp` 用 `POSIX_SPAWN_USEVFORK | POSIX_SPAWN_CLOEXEC_DEFAULT` 启动 `/system/bin/dnsmasq`，本内核没有 `close_range` syscall，dnsmasq 在 exec 前退出，DNS 转发设置失败。主参考 `17.0`/`17.0-sweet2` 已回移 close_range 系列，本树此前未回移。
- 修复：从主参考 `17.0` cherry-pick 8 个提交（`fadccc09eeb9`、`56d097260ca3`、`b090c3618289`、`f086d471f1f7`、`4d7f20b787e1`、`6061626a5144`、`462c7e90c33b`、`0c56333579e5`）：close_range 基础、`CLOSE_RANGE_UNSHARE`、syscall wiring、`CLOSE_RANGE_CLOEXEC`、unshare+cloexec 修复、简化与 fdtable 对齐修复。`b1c5d0c` 的上下文冲突按本树旧 `alloc_fdtable(unsigned int nr)` 保留并只合入 `sane_fdtable_size` 的 `BITS_PER_LONG` 对齐；主参考 2024 年的 `414a7215eb56` 因依赖更晚的 fdtable refactor 暂未纳入（bionic 的 CLOEXEC 路径不需要）。
- 验证：`phoenix_defconfig` + 完整 `Image` 构建 rc=0（日志 `logs/stage3-build44-close-range-image.log`），`System.map` 含 `sys_close_range`、`__close_range`。已推送 `origin/stage3-bpf`，未改设备树；需用户重刷复测热点。

## Round 38：post-boot 实机验收

- 用户用 `ea9ae347d6c8`（#7，构建 2026-12-26 17:16:17 UTC）成功启动；ADB 恢复后确认 `sys.boot_completed=1`、`init.svc.bootanim=stopped`、`ro.bpf.kver_override=5.10.239`、SELinux Enforcing，系统稳定运行 35 分钟以上；`IChargingControl`/`IFastCharge` 已注册，Wi-Fi 与 LTE 均 VALIDATED，`8.8.8.8`/`www.google.com` ping 成功。日志保存在 `logs/postboot-ea9ae-20261227/`。
- `bpf.progs_loaded` 被 shell 读取时返回 `Access denied finding property`；间接证据为 `init.svc.bpfloader=stopped`、无 bpfloader 失败/重启、NetBpfLoad 已创建 tethering BPF map、`init.svc.system_suspend=running`。严格确认需接入 root 后复核。
- 剩余项：3 个 pre-W1 修复未回移；主参考还有 `clone3`/`epoll_pwait2` 未回移（系统没有直接使用者）；可选系统 BPF 程序仍缺 BPF atomic/vmlinux BTF（system_server 报 dmabufIter 不存在）；ftrace/cgroup 启动 WARNING 仍在；`com.xiaomi.market` 因缺 MIUI framework 崩溃属应用问题。热点测试由此发现 Round 39 的 close_range 缺口。

## Round 37：修复 Lineage Health 充电节点导致的启动阻塞

- 现象：用户用 `651d927d00ca` 启动，日志在 `logs/boot-failure-651d927-20261227-0106/`（pstore 内核 `#6` 2026-12-26 16:41:07 UTC）。ext4 persist 修复已生效，`EXT4-fs (sdf7)` 正常挂载，无 `no_sehash_xattr` 错误、无 ADSP `SNS_REG_INIT`/SError；系统进入开机动画数分钟后，547.7s 出现 `reboot: Restarting system with command 'zygote-fatal'`。
- 根因：内核 console 反复报 `Could not find 'aidl/vendor.lineage.health.IChargingControl/default'` 达数百秒，并周期性出现 `sysrq: Show Blocked State`。pmsg 显示 `vendor.lineage.health-service.default` 反复 `Failed to access() file /sys/class/power_supply/battery/charging_enabled: No such file or directory`、`battery_charging_enabled`/`input_suspend: Permission denied`、`/sys/class/qcom-battery/input_suspend` 不存在。健康服务构造器在所有候选节点不可访问时无限重试，服务不注册，system_server 一直等待，最终 zygote 进入 critical window 重启。
- 上下文：设备树提交 `d8355ab8` 已将 `ueventd.rc` 的充电节点从 `input_suspend` 改为 `charging_enabled`；主参考 crDroid `17.0`/`17.0-sweet2` 的内核都有 `8801dfc2cac5`（`power: qpnp-smb5: Implement charging_enabled node`），本树缺少该提交，导致该节点不存在。设备树与内核版本不匹配。
- 修复：`git cherry-pick -x -s 8801dfc2cac5`；因 `smb5_batt_props` 与本地 Pzqqt 属性列表有上下文冲突，保留本地 `BATTERY_CHARGING_ENABLED`/`SLOWLY_CHARGING`/`SYSTEM_TEMP_LEVEL`/`TYPEC_MODE` 并加入 `POWER_SUPPLY_PROP_CHARGING_ENABLED`；提交为 `ea9ae347d6c8`，已推送 `origin/stage3-bpf`。`drivers/power/supply` 目标编译（含 `qpnp-smb5.o`）rc=0，日志 `logs/stage3-build43-power-check.log`。设备树规则保留不动。
- 附带核对：用户提到的 `/cache/recovery/last_log`、`last_kmsg` 是较早一次 recovery/内核 #5 的记录，不是本次失败启动（内核 #6）；本次失败应看 `/sys/fs/pstore`（已保存）。
- 后续：用户把内核更新到 `ea9ae347d6c8`、重建并重刷，确认 `IChargingControl` 服务出现、system_server 不再等待、无 `zygote-fatal`，系统完成开机。Agent 未修改 crDroid。

## Round 36：修复完整启动时的 persist 挂载（no_sehash_xattr）

- 现象：用户完整构建 crDroid 成功（之前的 `sched_param` 错误消失），刷入后未能启动。日志保存在 `logs/boot-failure-full-crdroid-20261226-2346/`；内核版本 `4.14.336-Paradox #5`。console 第 1106/1114 行报 `EXT4-fs (sdf7): Unrecognized mount option "no_sehash_xattr" or missing value`；随后 pmsg 中 adsprpcd/tftp_server 访问 `/mnt/vendor/persist/...` 失败，26.066s 报 `Fatal error on adsp!`（`err_qdi.c:1040:EF:sensor_process:0x1:SNS_REG_INIT:0xb6:sns_registry_sensor.c:94:SNS_RC_SUCCESS == rc`），27.155s 在 CPU7 `qcrild` 上发生 `Bad mode in Error handler detected ... SError` 并 `Kernel panic - not syncing: bad mode`。
- 根因：设备树 fstab（`android_device_xiaomi_sm6150-common/rootdir/etc/fstab.default` 与 `fstab.emmc`）的 persist 条目使用 `no_sehash_xattr`；Pzqqt 4.14 没有该 ext4 挂载选项支持。persist 分区内容本身完整（e2fsck clean，且用 debugfs 检查过 sensors/registry/registry 与 rfs 目录存在），失败是挂载选项被内核拒绝。`no_sehash_xattr` 用于忽略异常 SELinux sehash xattr、避免 persist restorecon 提前退出。
- 修复：主参考 `refs/crdroid/17.0` 含 `945e505142b9`（`BACKPORT: ext4: add handling for extended mount options`）和 `712420778484`（`ext4: Add no_sehash_xattr mount option`）；用 `git cherry-pick -x -s` 合入为本地 `ab2e4c25fff2`、`651d927d00ca`，已推送 `origin/stage3-bpf`。设备树 fstab 保持不动。
- 验证：用 `phoenix_defconfig` 生成配置（`CONFIG_EXT4_FS=y`、`CONFIG_EXT4_FS_SECURITY=y`），`make fs/ext4/` 编译 `super.o`、`xattr_security.o` 等全部成功，rc=0（日志 `logs/stage3-build42-ext4-sehash.log`）。本轮未重跑完整内核/整包构建；需用户重刷后验证 persist 挂载、ADSP 与启动。
- 次要观察（不是当前 panic 的直接原因）：本次 pmsg 中 `BpfLoader-rs` 对可选的 `kernelWakelockDuration.bpf` 报 `BPF_STX uses reserved fields`（旧 verifier 不支持较新的 BPF atomic；主参考 17.0 的 verifier 检查相同），`dmabufIter.bpf` 因 vmlinux BTF 关闭而跳过。启动日志还有 ftrace `ftrace_process_locs` 与 cgroup `cgroup_setup_root` 的 WARNING；cgroup 警告在之前版本也存在，ftrace 警告需在启动稳定后复核。以上均记录为后续事项。
- 后续：用户把 crDroid 的 `kernel/xiaomi/sm6150` 更新到 `651d927d00ca`，重建内核/boot 并重刷，抓取新的 pstore 验证 persist 自动挂载、无 ADSP fatal、无 SError，并继续验证 `bpfloader`。Agent 未修改 crDroid。

## Round 35：修复完整 crDroid 构建的 sched_param UAPI 冲突（build41）

- 现象：用户完整 crDroid 构建的 `out/error.log` 在 `hardware/qcom-caf/sm8150/display/libdrmutils` 失败：`bionic/libc/include/sched.h` 与 `out/soong/.intermediates/vendor/lineage/build/soong/generated_kernel_includes/gen/usr/include/linux/sched/types.h` 都定义 `struct sched_param`，报 `redefinition of 'sched_param'`。单独内核构建不受影响；这是“可以单独编译 boot 分区但无法完整编译 crDroid”的已知缺口。
- 根因/来源：旧内核 UAPI `include/uapi/linux/sched/types.h` 仍导出 `struct sched_param`。主参考 crDroid 的 `16.0-phoenix` 分支包含提交 `344f1241`（原 Linux 提交作者 Kir Kolyshkin，标题 `sched/headers: Move 'struct sched_param' out of uapi, to work around glibc/musl breakage`；`17.0`/`17.0-sweet2` 的 UAPI 头也已是修复后状态）。该提交从 UAPI 移除 `struct sched_param`，改在 `include/linux/sched.h` 内部定义。
- 处理：`git cherry-pick -x -s 344f1241` 得到本地提交 `ad611c28ac8e`（2 文件，+4/-5），已推送 `origin/stage3-bpf`；保留原作者、原提交来源和 Signed-off-by。
- 验证：`headers_install` rc=0；导出头 `usr/include/linux/sched/types.h` 不再定义 `struct sched_param`（仅注释提到）；用 crDroid Clang 与 bionic 头做最小化编译：旧导出头复现 `redefinition of 'sched_param'`，新导出头返回 0。build41 重建 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules` rc=0（日志 `logs/stage3-build41-sched-param.log`；Image 49M、Image.gz 20M、Image.gz-dtb 20M、dtbo.img 269K、3 个模块）；配置仍为 BTF/BPF_LSM 关闭、BPF 核心特性保留。
- 后续：用户把 crDroid 的内核 checkout 更新到 `ad611c28ac8e`，重跑完整构建确认 `libdrmutils` 错误消失；若生成头未刷新，清理 `out/soong/.intermediates/vendor/lineage/build/soong/generated_kernel_includes`。然后刷入本内核验证启动和 `bpfloader`。Agent 未修改 crDroid。

## Round 34：按主参考关闭 vmlinux BTF 与 BPF_LSM（build39）

- 用户决定：按主参考 crDroid `17.0`/`17.0-sweet2`/`16.0-phoenix` 关闭 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`；以后需要时再按 `docs/deferred.md` 恢复（保留 pahole v1.32）。
- 提交：`652ea03821b5`（`arm64: configs: phoenix: disable vmlinux BTF and BPF LSM`，仅从 `phoenix_defconfig` 删除两行）；已推送 `origin/stage3-bpf`。
- 配置/构建验证（build39）：重新运行 `phoenix_defconfig` 后确认 `# CONFIG_DEBUG_INFO_BTF is not set`、`# CONFIG_BPF_LSM is not set`，并清理旧的 vmlinux/BTF 中间产物后重建；`Image Image.gz Image.gz-dtb dtbs dtbo.img modules` rc=0（日志 `logs/stage3-build39-btf-lsm-off.log`）。Image 49M、Image.gz 20M、Image.gz-dtb 20M、dtbo.img 269K、3 个模块；构建日志无 BTF/BTFIDS/pahole 调用，最终 vmlinux 无 `.BTF` 段；`kernel/bpf/btf.o` 仍构建（对象 BTF 支持保留），无 `bpf_lsm_*` 符号。
- `CONFIG_LSM` 默认串仍包含 `bpf`（主参考 `sweet_defconfig` 同样如此，`CONFIG_BPF_LSM` 未启用时不构建 LSM）；不额外改配置。
- 后续：用户更新 crDroid `kernel/xiaomi/sm6150` 到 `652ea03821b5`，确保配置重新生成后重跑 `make kernel`、重刷 boot/recovery/dtbo；不需要更新宿主 pahole。当前待真机确认系统启动和 `bpfloader`。

## Round 33：宿主 pahole 生成重复 BTF 变量（build38）

- 现象：用户用 `dadc662de462` 构建并刷入 boot/dtbo/recovery；新 pstore `logs/boot-failure-dadc662-20261226/console-ramoops-0`（kernel `#3 SMP PREEMPT Fri Dec 25 13:38:24 UTC 2026`）第 1285–1288 行报 `BPF:Invalid offset`（`type_id=161147 offset=136 size=4`），第 1348 行 `bpfloader` exit 38，第 1351–1352 行触发 `reboot_on_failure` 并进入 recovery。
- 根因：内核外的主机工具问题。crDroid 预编译 pahole v1.25 在 LTO 下生成的 vmlinux BTF `.data..percpu` DATASEC 有 77 个重复/重叠的 per-CPU 变量 secinfo；例如 `mde_ref_count` 两次出现在 0x88，`kde_ref_count` 实际符号在 0x8c 却未正确编码。内核 `btf_datasec_check_meta()` 按 5.10 逻辑拒绝重叠偏移，因此报 `Invalid offset`。参考优先级为用户 2026-12-26 明确的基线 Pzqqt、主参考 crdroidandroid/android_kernel_xiaomi_sm6150 的 `17.0`/`17.0-sweet2`/`16.0-phoenix`、次要参考其他社区仓库；主参考中 `17.0-sweet2` 的 `sweet_defconfig` 明确关闭 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`，`17.0`/`16.0-phoenix` 的 `vendor/sdmsteppe-perf_defconfig` + `vendor/phoenix.config` 也未启用（Kconfig 默认 n）；Pzqqt 基线和 LineageOS `qcom-sm8150-20` 同样未启用，所以之前没有暴露。
- 修复与验证：没有修改内核分支。用 crDroid 的 cmake/ninja 从 acmel/dwarves tag `v1.32`（libbpf 子模块 `dd92bef7`）构建 pahole v1.32，二进制放在 `.stage3-bpf/tools/pahole-v1.32`。用该工具生成的 BTF 有 163375 个类型、233 个 `.data..percpu` 变量且无重复偏移（`mde_ref_count` 0x88、`kde_ref_count` 0x8c）。build38 在 `.kernel-out-stage3-gki` 强制重链接和 BTF 重新生成（PAHOLE 覆盖为 v1.32），`Image Image.gz Image.gz-dtb dtbo.img modules` rc=0；BTF/BTFIDS 成功（8 个同名警告），vmlinux 无 `UND WEAK`。内核 HEAD 保持 `dadc662de462`。
- 后续：待用户确认两条路径。A) 按主参考关闭 `CONFIG_DEBUG_INFO_BTF`/`CONFIG_BPF_LSM`，无需更新宿主 pahole；B) 保留 BTF/BPF_LSM，把 crDroid 的 `prebuilts/kernel-build-tools/linux-x86/bin/pahole` 从 v1.25 替换为 `.stage3-bpf/tools/pahole-v1.32`，备份旧工具，并清理/强制重新生成内核 BTF（仅重跑 `make kernel` 可能复用旧 vmlinux/BTF），再重刷验证。Agent 未修改 crDroid。`--skip_encoding_btf_vars` 只能作为用户明确同意的临时验证手段，它会移除 vmlinux BTF 的 VAR/DATASEC（类型/函数和 BPF_LSM 仍可用），不完整。

## Round 32：修复 BTF UAPI 上限（build37）

- 现象：用户用 `cbc6de30ff2a` 构建并刷入 boot/dtbo/recovery；新 pstore `logs/boot-failure-cbc6de30-20261225/console-ramoops-0`（kernel `#2 SMP PREEMPT Fri Dec 25 12:37:23 UTC 2026`）第 1281–1284 行 `NetBpfLoad` 检测到 5.10 目标后报 `BPF:Invalid string section`，第 1343 行 `bpfloader` exit 38，第 1346–1347 行 `reboot_on_failure` 并进入 recovery。此前 `BPF:hdr_len not found` 已消失，说明 vmlinux BTF 符号修复已生效。
- 根因：`include/uapi/linux/btf.h` 的 `BTF_MAX_TYPE`/`BTF_MAX_NAME_OFFSET` 仍为 `0xffff`；当前 vmlinux BTF 有 161378 个类型、串表 3849225 字节（总 `.BTF` 8536517 字节），`btf_parse_str_sec()` 的 `hdr->str_len - 1 > BTF_MAX_NAME_OFFSET` 必然触发。Linux v5.10 通过上游 `a0791f0df7d212c245761538b17a9ea93607b667`（`bpf: fix BTF limits`）提高到 `0x000fffff`/`0x00ffffff`。
- 漏检原因：Round 31 审计主要对比参考分支 `qcom-sm8150-20`，而参考分支自身也没有 `a0791f0`；上一轮只检查符号、kind 1–15 和名称，没有把 UAPI 上限与 BTF 类型数/串表长度对照。
- 修复与验证：回移上游 `a0791f0` 为本地 `dadc662de462`（仅 `include/uapi/linux/btf.h` 2+/2-，保留原作者、`cherry picked from` 与 `Signed-off-by`）；对照 v5.10 复核 `include/uapi/linux/btf.h`、`include/linux/btf.h`、`kernel/bpf/btf.c`、`kernel/bpf/sysfs_btf.c`，除 `BTF_VAR_GLOBAL_EXTERN`（内核 BTF 校验不使用）和 `BTF_INT_OFFSET` 等价括号外无其他功能缺口。build37 增量 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules` rc=0（日志 `logs/stage3-build37-btf-limits.log`）；BTF/BTFIDS 成功（8 个同名警告），BTF 类型 161378、max kind 15、串表边界校验通过，clang 静态断言新上限 rc=0，vmlinux 无 `UND WEAK`。本轮未执行 `modules_install`/`headers_install`，但 3 个模块已编出。
- 后续：用户需把 crDroid `kernel/xiaomi/sm6150` 更新到 `dadc662de462`，重跑 `make kernel`，重刷 boot/recovery/dtbo 并确认系统启动、bpfloader 成功；Round 29 GKI 配置与 Round 30 修复保持有效。

## Round 30：修复 vmlinux BTF 运行时符号引用（build36）

- 现象：用户用 `5baeee706146` 在 crDroid 构建并刷入 boot/dtbo/recovery；内核启动成功并到达 init second stage、apexd，随后 `/apex/com.android.tethering/bin/netbpfload` 报告 `BPF:hdr_len not found`，`bpfloader` 20 秒后以 status 38 退出；init 因 `reboot_on_failure` 触发 `reboot,bpfloader-failed`，重启卡住后在约 338 秒 sysrq 触发 crash，设备回到 recovery。pstore 证据：`logs/boot-failure-20261225/console-ramoops-0`（1202-1205、1266-1270、1411-1438 行），recovery 日志：`logs/boot-failure-20261225/recovery.log`。
- 根因：`btf_parse_vmlinux()` 仍引用 `_binary__btf_vmlinux_bin_start/end`，但当前 `scripts/link-vmlinux.sh`、`kernel/bpf/sysfs_btf.c`、`include/asm-generic/vmlinux.lds.h` 已使用链接脚本生成的 `__start_BTF`/`__stop_BTF`。vmlinux 符号表确认 `_binary__btf_vmlinux_bin_*` 为 `UND WEAK`、`__start_BTF`/`__stop_BTF` 已定义；因此运行时 `btf->data=NULL`、`data_size=0`，首次解析 vmlinux BTF 就报 `BPF:hdr_len not found`，所有依赖 vmlinux BTF 的 BPF 加载失败，bpfloader 退出。
- 修复：回移上游 `90ceddcb495008ac8ba7a3dce297841efcd7d584`（Fangrui Song，`bpf: Support llvm-objcopy for vmlinux BTF`），本地为 `cbc6de30ff2a`（在 `5baeee706146` 之上）。该提交的 vmlinux.lds.h/link-vmlinux.sh/sysfs_btf.c/arch 修改在本树已存在，cherry-pick 冲突时保留本树内容；最终只保留缺失的 `kernel/bpf/btf.c` hunk（4 行增、5 行删），把弱符号改为 `__start_BTF`/`__stop_BTF`。提交保留原作者、`cherry picked from` 与 `Signed-off-by`。
- 构建验证（build36）：在 build35 的 `.kernel-out-stage3-gki` 上增量执行 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules`，不传 `USERCFLAGS`/`USERLDFLAGS`，rc=0；日志 `logs/stage3-build36-btf-fix.log`。Image 57M、Image.gz 23M、Image.gz-dtb 23M、dtbo.img 269K；3 个模块；BTF/BTFIDS 成功（8 个同名多类型警告）；`System.map` 仍有 205 个 `bpf_lsm_*` 符号（202 个函数、3 个数据）。最终 vmlinux 符号表不再有 `_binary__btf_vmlinux_bin_*` 引用，`__start_BTF`/`__stop_BTF` 已定义，`btf_parse_vmlinux` 反汇编可见其引用 BTF 段。`modules_install` rc=0（3 个模块）、`headers_install` rc=0（1071 个文件，需传 `INSTALL_HDR_PATH=...` 参数）。日志：`logs/stage3-build36-btf-fix-modules-install.log`、`logs/stage3-build36-btf-fix-headers-install.log`。
- 后续：用户需把 crDroid `kernel/xiaomi/sm6150` 更新到 `cbc6de30ff2a`（配置无需改动），重跑 `make kernel`，重刷 boot/recovery/dtbo 并确认系统启动、bpfloader 成功；若仍失败，继续取 pstore/logcat。此前 Round 29 的 GKI 5.10 配置收窄仍然有效。

以下为 Round 36 及更早历史记录（其中“当前”均指当时状态）。

## Round 29：按 GKI 5.10 关闭 BPF_PRELOAD/bpfilter（build35）

- 触发：用户第二次在 crDroid 执行 `make kernel` 时，`out/error.log` 显示 `libelf: [ OFF ]`、`No libelf found`，随后 `kernel/bpf/preload/Makefile:14` 的 `libbpf.a`/`elfdep` 失败；`net/Makefile` 也提示 `CC cannot link executables. Skipping bpfilter.`。这是 `CONFIG_BPF_PRELOAD_UMD`/`CONFIG_BPFILTER_UMH` 需要目标 userprogs（目标 libc，BPF_PRELOAD 还需 libelf）所致，不是内核源码编译错误；crDroid 的 Clang-only kernel build 不提供目标用户态工具链。
- 社区参照：[AOSP GKI 5.10 android12-5.10 `gki_defconfig`](https://android.googlesource.com/kernel/common/+/refs/heads/android12-5.10/arch/arm64/configs/gki_defconfig) 启用了 `BPF_SYSCALL`、`BPF_JIT_ALWAYS_ON`、`XDP_SOCKETS`、`BPF_LIRC_MODE2`，不启用 `BPF_PRELOAD`/`BPFILTER`；[Linux v5.10 preload Kconfig](https://raw.githubusercontent.com/torvalds/linux/v5.10/kernel/bpf/preload/Kconfig) 原有 `CC_CAN_LINK`/`CC_CAN_LINK_STATIC` 守卫，但本树 4.14 回移 `e42d5d1ae300` 因 4.14 无 Kconfig-time `CC_CAN_LINK` 而显式丢弃。Linux 5.18 的 light-skeleton 系列（结束于 [`e96f2d64c812`](https://github.com/torvalds/linux/commit/e96f2d64c812d9c20adea38a9b5e08feaa21fcf5)）虽去掉 libelf，但 `bpf_preload_umd` 仍是需要目标 libc 的 userprog，且其 loader 依赖 5.15 引入的 `BPF_PROG_TYPE_SYSCALL`；更晚的 [`cb80ddc67152`](https://github.com/torvalds/linux/commit/cb80ddc67152e72f28ff6ea8517acdf875d7381d) 才把 light skeleton 搬进 `bpf_preload.ko` 并移除 UMD，仍依赖同样的新版 BPF 核心。当前树 UAPI 没有 `BPF_PROG_TYPE_SYSCALL`、`map_extra`、`fd_array` 等，无法只回移几个文件就采用 light skeleton。
- 用户决定（2026-12-25）：选择方案 A，参考 GKI 5.10 关闭 `BPF_PRELOAD`、`BPF_PRELOAD_UMD`、`BPFILTER`、`BPFILTER_UMH`；保留 BTF/BPF_LSM/kTLS/BPF_STREAM_PARSER/XDP_SOCKETS/BPF_LIRC_MODE2 与 ftrace direct-call。`phoenix_defconfig` 删除四项，提交 `5baeee706146`（在 `8fbb1faba235` 之上），已推送 `origin/stage3-bpf`。
- 构建与安装（build35）：`.kernel-out-stage3-gki` 从 `phoenix_defconfig` 重新生成；不传 `USERCFLAGS`/`USERLDFLAGS` 完成 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules`，rc=0。结果：Image 57M、Image.gz 23M、Image.gz-dtb 23M、dtbo.img 269K、sdmmagpie.dtb 339K、phoenix-sdmmagpie-overlay.dtbo 269K；3 个模块（mmc_test、rmnet_perf、rmnet_shs）；BTF/BTFIDS 成功（8 个同名多类型警告，`.BTF` 0x8241c5）；`System.map` 共 205 个 `bpf_lsm_*` 符号（202 个函数、3 个数据），离线解析确认 BTF 中 202 个 `bpf_lsm_*` FUNC 均指向有效 FUNC_PROTO（BTF 161378 个类型）。`modules_install` rc=0（3 个模块安装到 `.stage3-bpf/final-modules-gki`，仅有 4.14 不生成 `modules.builtin.modinfo` 的非致命 depmod 警告）；`headers_install` rc=0（1071 文件安装到 `.stage3-bpf/final-headers-gki`，需给 make 传 `INSTALL_HDR_PATH=...` 参数）。日志：`logs/stage3-build35-gki-final.log`、`logs/stage3-build35-gki-modules-install.log`、`logs/stage3-build35-gki-headers-install.log`。
- 构建基础设施处理：首次尝试因根文件系统写满在最终 `LD vmlinux` 报 SIGBUS（无源码错误）；核对无进程使用后删除过期输出目录 `.kernel-out-stage3`（34G）释放空间。第二次尝试因本地 `.stage3-bpf/resolve-btfids-wrapper.sh` 仍硬编码已删除的 `.kernel-out-stage3/tools/bpf/resolve_btfids/resolve_btfids` 而在 BTFIDS 步骤失败；已改为从当前输出目录/传入的 vmlinux 路径解析。第三次（最终）通过。`.kernel-stage3-build.sh` 已移除 `MUSL_SYSROOT`/`LIBELF_DIR`/`USERCFLAGS`/`USERLDFLAGS` 并显式 unset 两个 USER 变量。
- 保留的提示：`net/Makefile:25` 仍会打印 `CC cannot link executables. Skipping bpfilter.`，该检查在 `net/Makefile` 中无条件执行；当前 `CONFIG_BPFILTER` 已关闭，不会构建 bpfilter 目录/userprogs，告警非致命。
- 后续：用户需把 crDroid `kernel/xiaomi/sm6150` 更新到 `5baeee706146`，确认 kernel `.config` 已随 `phoenix_defconfig` 重新生成（若仍有 `CONFIG_BPF_PRELOAD=y`/`CONFIG_BPFILTER=y`，删除 `.config` 或清理 KERNEL_OBJ 后重跑），再执行 `make kernel` 并刷机真机验证。本阶段尚未真机验证。

---

以下为 Round 28 及更早历史摘要与记录（其中“当前”均指当时状态）：

- 仓库：`/home/kmzs/DSH/android_kernel_xiaomi_sm6150`，分支 `stage3-bpf`，当前 HEAD `8fbb1faba235`，`f90ec57..HEAD` 累计 2388 个提交；Round 27 的 arm64 ftrace-with-regs、ftrace direct call 与 arm64 BPF trampoline 源码已回移：build33 rc=0（BPF_LSM 关闭），build34 rc=0（BPF_LSM=y，Image 59M，BTF 正常，System.map 有 205 个 bpf_lsm_* 符号）；`phoenix_defconfig` 已同步全部 A 项配置（`661c7ce6a3d1`），并回移 DTBO Python3 构建修复（`0afd230de2ef`）；最终干净构建、modules_install 与 headers_install 均完成（见下），尚未真机验证。Round 28 修复 crDroid `make kernel` 的 host ld 依赖（上游 `c8a950d0d3b9`，本地 `8fbb1faba235`），fake-ld 验证通过；`stage3-bpf` 已推送到 `origin/stage3-bpf`（`8fbb1faba235`），尚未合并。
- 构建命令：`OUT=/home/kmzs/DSH/.kernel-out-stage3-final bash /home/kmzs/DSH/.kernel-stage3-build.sh -j16 Image Image.gz Image.gz-dtb dtbs dtbo.img modules > logs/stage3-final-build.log 2>&1`（最终干净构建 rc=0；第一次尝试因 dtbo.img 缺 python2 失败，日志 `logs/stage3-final-build-attempt1.log`；Round 27 验证构建为 build33/34，失败轮次 build30/31/32 见下）。
- 配置：已执行 `olddefconfig`；`CONFIG_TASKS_TRACE_RCU=y` 由 `BPF_SYSCALL` select 启用。Round 25 已启用并验证 `CONFIG_DEBUG_INFO_BTF=y`、`CONFIG_DEBUG_INFO_DWARF4=y`（build19）、`CONFIG_TLS=y`、`CONFIG_BPF_STREAM_PARSER=y`（build21；配置备份 `.stage3-bpf/config-before-tls-round25`）、`CONFIG_XDP_SOCKETS=y`（build24；`XDP_SOCKETS_DIAG` 仍 n，配置备份 `.stage3-bpf/config-before-xdp-round25`）、`CONFIG_BPF_LIRC_MODE2=y`（build25；`RC_CORE`/`LIRC` 已为 y，配置备份 `.stage3-bpf/config-before-lirc-round25`）。Round 26 启用 `CONFIG_BPF_PRELOAD=y`、`CONFIG_BPF_PRELOAD_UMD=y`（build28 已验证；配置备份 `.stage3-bpf/config-before-preload-round26`），并启用 `CONFIG_BPFILTER=y`、`CONFIG_BPFILTER_UMH=y`（build29 已验证；配置备份 `.stage3-bpf/config-before-bpfilter-round26`）；`BPF_LSM` 仍为 n，待 arm64 trampoline 完成后启用。 Round 27 已启用 `CONFIG_FUNCTION_TRACER=y`、`CONFIG_FUNCTION_GRAPH_TRACER=y`、`CONFIG_DYNAMIC_FTRACE=y`、`CONFIG_DYNAMIC_FTRACE_WITH_REGS=y`、`CONFIG_DYNAMIC_FTRACE_WITH_DIRECT_CALLS=y`、`CONFIG_FTRACE_MCOUNT_RECORD=y`（配置备份 `.stage3-bpf/config-before-direct-call-33`）；`CONFIG_BPF_LSM` 仍未启用。

## Round 28：crDroid make kernel 的 host ld 构建修复（2026-12-25）

- 现象：用户执行 crDroid `make kernel` 失败，`/home/kmzs/crDroid/out/error.log` 显示 `Building dtbo.img` 的第二步（`dtbs`/prepare）在 `phoenix_defconfig` 后构建 host `resolve_btfids` 时失败：`/bin/sh: 1: ld: not found`，位置 `tools/build/Makefile.build:145` 的 `.../tools/bpf/resolve_btfids/fixdep-in.o`。根因是 Stage 3 启用 `CONFIG_DEBUG_INFO_BTF=y` 后需要构建 host `tools/bpf/resolve_btfids`，而 `tools/build/Makefile` 的 `HOSTLD ?= ld` 依赖系统 `ld`，crDroid siso 构建 PATH 中没有系统 binutils `ld`；不是 `USERCFLAGS`/`USERLDFLAGS` 问题。
- 修复：回移上游 `c8a950d0d3b926a02c7b2e713850d38217cec3d1`（Jean-Philippe Brucker，`tools: Factor HOSTCC, HOSTLD, HOSTAR definitions`）为本地 `8fbb1faba235`：在 `tools/scripts/Makefile.include` 中当 `LLVM` 非空时定义 `HOSTAR=llvm-ar`、`HOSTCC=clang`、`HOSTLD=ld.lld`，并移除 `tools/bpf/resolve_btfids/Makefile`、`tools/build/Makefile`、`tools/objtool/Makefile`、`tools/perf/Makefile.perf`、`tools/power/acpi/Makefile.config` 中的重复定义。已推送 `origin/stage3-bpf`。
- 验证：在 DSH 新输出目录 `.kernel-out-stage3-ldtest1`，把 fake `ld`（执行即 exit 127）放到 PATH 最前，分别执行 `phoenix_defconfig` 与 `dtbs` 均 rc=0，无 `FAKE_LD_CALLED`；`.../tools/bpf/resolve_btfids/.fixdep-in.o.cmd` 使用 `ld.lld -r`。日志 `logs/stage3-hostld-test.log`、`logs/stage3-hostld-dtbs-test.log`。
- 后续注意：crDroid 当前 kernel checkout 仍为 detached `0afd230de2ef`，需更新到 `8fbb1faba235` 后重跑 `make kernel`。主内核 `Image.gz` 会构建 `bpfilter_umh`/`bpf_preload_umd` 的 userprogs；这些仍依赖 `USERCFLAGS`/`USERLDFLAGS`（`--sysroot` 指向 crDroid 的 aarch64 musl sysroot，`-I/-L` 指向 `.stage3-bpf/musl-aarch64` 的 libelf），crDroid kernel.mk 目前未传；DSH 模拟不传 USER 参数执行 `net/bpfilter/` 时 `CC [U] net/bpfilter/main.o` 误用 host `/usr/include` 并报 `__float128 is not supported on this target`（rc=2，日志 `logs/stage3-userprogs-nouserflags2.log`），确认主内核 `Image.gz` 必须传入这些参数，可在 crDroid 设备 BoardConfig 中通过 `TARGET_KERNEL_ADDITIONAL_FLAGS` 传入。对同一 `net/bpfilter/` target 带上 `.kernel-stage3-build.sh` 的 USER 参数时构建成功（rc=0，生成 127K aarch64 静态 `bpfilter_umh`，日志 `logs/stage3-userprogs-userflags.log`）。
- Round 28 结束时 HEAD `8fbb1faba235`，`f90ec57..HEAD` 累计 2388 个提交，尚未真机验证。Round 29 更新：以上 crDroid 的 USER 参数建议已作废；BPF_PRELOAD/BFILTER 已按 GKI 5.10 关闭，构建不再需要这些参数，当前 HEAD 与 build35 状态见文首。

## Round 27：arm64 ftrace-with-regs、BPF trampoline 与 ftrace direct call（build33/34 与最终干净构建已验证）

- 路线：按 `.stage3-bpf/arm64-trampoline-research.md` 采用 OpenEuler OLK-5.10 legacy direct-call（`register_ftrace_direct` + `orig_x0` + `-fpatchable-function-entry=7,5` literal 长跳），并回移 OLK PR #6065 的 arm64 BPF JIT poke/trampoline 实现。实际基线比调研假设更旧（旧 module PLT API、无 BTI、旧 half-page BPF trampoline 泛型 API、ftrace 通用层缺失），因此逐项做了本树适配。
- 已合入 38 个 BPF/ftrace 提交（`5e9bee0d294b..187e75aaca70`），随后又合入 phoenix_defconfig 同步 `661c7ce6a3d1` 与 DTBO Python3 构建修复 `0afd230de2ef`；当前 `f90ec57..HEAD` 累计 2387 个提交：
  - 通用/arm64 ftrace-with-regs：`fc4a18d19ca4`（ftrace_replace_code schedulable）、`928a01433e81`、`53ebb9327797`、`6674beeea822`（MOV reg encoder）、`8fd1c0626ccd`、`ac6b6afdb8b1`、`bb5b8b93d6ac`（arm64 ftrace-with-regs）、`7c5605cc858d`、`05e94cd67383`、`7434267759e0`、`ded204eee448`（GLOBAL）、`24025260ac7b`（return_regs 内联）、`82d3da803af4`（S_FP）；另有 `78f4b1a3aaab`（perf/ftrace per-CPU API 前置）与 `72550fe1006f`（asm EXPORT_SYMBOL，删除 arm64ksyms 的 `_mcount` 导出）。
  - 通用 direct-call/ftrace_location 前置：`48be02cb627d`、`6d74f19c1950`（direct 计数器；适配到本地 direct_functions hash）、`e338a86adb54`（function_graph direct-call 保护；适配到 arm64 `prepare_ftrace_return`，未引入 fgraph.c）、`f42603eae18e`（ftrace_location 语义；适配旧 direct API）、`eea601e99ef0`（dup_hash）、`8b28a216dd36`（lookup_rec）、`187e75aaca70`（lookup_rec 返回首个匹配）。
  - OLK PR #6065 应用：`f6272a1eaa13`（9f9e9bb2）、`b88ba07afa0f`（62b93c29）、`b2c859013cfc`（2e8db84f）、`495628ff1334`（28e046ad，bpf_arch_text_poke）、`54f3f86b0d36`（2a5ab77a，arm64 trampoline）、`aca7472e66a8`（ab86f085）、`24cc782b0cac`（978ffc1c）、`bd86d519ceb6`（43be0c05）、`5466c9d3564a`（c22822ca）、`0e496654f0e8`（5f63a133，长跳）、`7cc7a24e59fa`（d7a6aa35，direct call）、`ca821deb2143`（a5cd1177，无 literal 模块函数）。
  - 本树适配/自写：`f864bb5dae91`（4.14 Kconfig 不支持 `select ... if $(cc-option,...)`）、`54c0d8beccec`（删除重复 `S_ORIG_X0`）、`d13b1d8cd363`（arm64 trampoline 改用本地旧 half-page 泛型 API，移除 `bpf_tramp_image`、`__bpf_tramp_enter/exit`、`ip_after_call/ip_epilogue`）、`5cba903a6556`（恢复 `bpf2a64_offset` 声明）。
  - 配置与构建兼容：`661c7ce6a3d1`（phoenix_defconfig 新增 18 项 A 项/ftrace 配置），`0afd230de2ef`（回移 crdroidandroid/android_kernel_xiaomi_sm6150 上游 `235071fe99b3`，chiteroman，`mkdtboimg: update script to python3`，使 `dtbo.img` 改用 python3 构建）。
- 有意未应用的 OLK 提交：`d70b0d370b19`（与上游 `aebfd125` 重复，已用上游提交）；`4112a12ebb44`（负偏移正数化/JIT 多 pass 优化，依赖本地缺失的 fpb_offset、PROBE_MEM、extra-pass 基座，仅保留 9f9e/62b9 的安全立即数优化、负偏移回退）；`153fcdb79909`、`b4c0731c6046`（BTI 专用修复，本树无 BTI 且已移除 BTI 发射）；`2840dcf3da28`（配置，自己维护）；上游 PLT 修复 `5a3a`/`4e69`/`b614`/`dd8a`/`f1a5` 与 `69d113b5`/`d2ccbcc` 因本树旧 PLT API、无 BTI、旧 ENTRY 宏/无 fgraph.c 而未应用；`bb5b8b9` 采用在 `module_finalize` 用旧一参数 `get_plt_entry()` 初始化两个 ftrace PLT 的等价实现（模块加载器随后统一刷 I-cache）。
- BPF trampoline 适配：本树 `kernel/bpf/trampoline.c` 仍是半页双镜像、`arch_prepare_bpf_trampoline(void *image, ...)` 旧签名，且没有 `struct bpf_tramp_image` 与 `__bpf_tramp_enter/exit`；因此 arm64 trampoline 生成代码移除这些新接口调用并沿用旧签名，保留 fentry/fexit/fmod_ret 的寄存器保存、原始函数调用与返回路径。`bpf_arch_text_poke` 的 BPF prog 长跳 PLT、`ftrace_dummy_tramp`、prologue 的 `mov x9,lr; nop` 及 `POKE_OFFSET=1`、`PROLOGUE_OFFSET=9` 保留。
- 构建记录：
  - build30 rc=2：`arch/arm64/kernel/entry-ftrace.S` 缺 `S_FP`、`GLOBAL`、`save_return_regs` 可见性；补 `ded204e`、`2402526`、`82d3da8`。
  - build31 rc=2：`kernel/trace/trace_event_perf.c` 缺 `FTRACE_OPS_FL_PER_CPU`/`ftrace_function_local_enable`；回填 `78f4b1a`（perf/ftrace Fix function trace events）。
  - build32 rc=2：链接 `_mcount` 未定义（`arm64ksyms.c` 仍导出，而 ftrace-with-regs 不生成 `_mcount`）；回填 `72550fe`（上游 `dbd3196299fe`）把导出移入 entry-ftrace.S 对应分支。
  - 目标文件检查：check33a rc=2（`bpf2a64_offset` 声明丢失，`5cba903`）；check33b rc=2（`ftrace.c` 缺 `lookup_rec`/`dup_hash`，回填 `eea601e`/`8b28a21`/`187e75a`）；check33c rc=0（`ftrace.o`、`asm-offsets.s` 及此前关键对象通过）。
  - build33 rc=0：启用 `DYNAMIC_FTRACE_WITH_DIRECT_CALLS` 后全量 Image 构建成功，Image 59M，`.BTF` 存在且 BTFIDS 成功（仅 7 个同名多类型警告）；`BPF_LSM` 仍关闭。
  - build34 rc=0：启用 `CONFIG_BPF_LSM=y` 后全量 Image 构建成功，Image 59M，`.BTF` 存在且 BTFIDS 成功（加入 BPF_LSM 后同名多类型警告增加 inode，共 8 个，仍属既有 resolve_btfids 警告）；`System.map` 中 205 个 `bpf_lsm_*` 符号，`CONFIG_LSM` 包含 `bpf`。
  - 配置同步：`phoenix_defconfig` 新增 18 项 A 项/ftrace 配置并提交 `661c7ce6a3d1`；用该 defconfig 重新生成 `.kernel-out-stage3-final/.config`，整个 `.config` 与 build34 验证配置无任何项差异，所有 A 项/ftrace 选项均为 y，`CONFIG_LSM` 含 `bpf`。
  - 最终干净构建第一次尝试（`logs/stage3-final-build-attempt1.log`/`.rc`，rc=2）在 `arch/arm64/boot/dtbo.img` 失败：`/bin/sh: 1: python2: not found`；已回移 crdroidandroid/android_kernel_xiaomi_sm6150 上游 `235071fe99b3`（chiteroman，`mkdtboimg: update script to python3`，本地 `0afd230de2ef`），将 `scripts/Makefile.lib` 和 `scripts/dtc/libfdt/mkdtboimg.py` 改为 python3。
  - 修复后使用同一干净输出目录 `.kernel-out-stage3-final` 重跑 `Image Image.gz Image.gz-dtb dtbs dtbo.img modules`，rc=0：Image 59M、Image.gz 23M、Image.gz-dtb 24M、dtbo.img 269K、sdmmagpie.dtb 339K、phoenix-sdmmagpie-overlay.dtbo 269K、3 个模块（mmc_test、rmnet_perf、rmnet_shs）；BTF/BTFIDS 成功（8 个同名多类型警告）。
  - 安装：modules_install rc=0（3 个模块安装到 `.stage3-bpf/final-modules/lib/modules/4.14.336-Paradox`；depmod 仅报 `modules.builtin.modinfo` 缺失的非致命警告，本树 4.14 不生成该文件）；headers_install rc=0（1071 个文件安装到 `.stage3-bpf/final-headers`）。
  - 离线运行前校验（最终 vmlinux）：`__mcount_loc` 共 59627 条记录；202 个 `bpf_lsm_*` 函数（`System.map` 共 205 个 `bpf_lsm_*` 符号，另 3 个为数据符号）均在 symbol-20 处有 mcount 记录，入口为 5 个 label 前 NOP + 2 个 label 后 NOP，符合 ftrace_call_adjust 的 7-NOP/direct-call 布局；BTF 中 202 个 `bpf_lsm_*` FUNC 记录均有合法 FUNC_PROTO，且与 System.map 函数集合完全一致。
- 当前下一步：Agent 侧的阶段 3 代码回移、配置同步、最终干净构建与安装验证已完成；下一步由用户用 crDroid 构建最终 boot.img/镜像并在真机验证 fentry/fexit/struct_ops、普通 direct call、BPF_LSM 与 function_graph；`stage3-bpf` 分支已推送到 `origin/stage3-bpf`（`0afd230de2ef`），尚未合并。


## Round 25：A 项 BTF 工具链（已验证）

- 当前 HEAD `5e9bee0d294b`（累计 2347 个提交），工作树干净；`.kernel-out-stage3/.config` 已启用 `DEBUG_INFO_BTF`、`TLS`/`BPF_STREAM_PARSER`、`XDP_SOCKETS`、`BPF_LIRC_MODE2`、`BPF_PRELOAD`/`BPF_PRELOAD_UMD`、`BPF_FILTER`/`BPFILTER_UMH`（build28/29 通过）；当前构建日志 `logs/stage3-baseline-build29.log`。
- 本轮 BTF 工具链提交：`1fb3e79c27a2`（DEBUG_INFO_BTF Kconfig）、`9b5bb4f9ed80`（v5.10 libbpf 全量同步）、`7c985ac782e9`（tools 头/helper）、`a422673ca7d3`（resolve_btfids 导入）、`c7c402b67fa9`（tools BPF UAPI 同步）、`a432cf31a95b`（bpf_helpers_doc 更新）、`f5f4d488b1c5`（tools 头更新）、`a784475089c9`（resolve_btfids host flags）、`729b8928204b`（tools/Makefile bpf 目标）、`8b9dc8464555`（top Makefile prepare-resolve_btfids）、`3f3a6e1aec3f`（pahole BTF kind 过滤）、`2e3755c1ccd4`（11bb2f7a 的 STT_OBJECT hunk，真 cherry-pick）；`3eb2013d8e74`（上游 `65c204398928` 的 `KEEP(*(.BTF))`，真 cherry-pick）；`2d2b25f8913b`（上游 `67208692802c` 的 resolve_btfids 同名多类型修复，真 cherry-pick）；`8a4eef82b367`（故障注入 BTF ID 条件编译保护，自写）；`0b12dd1c60a7`（security_inode_getattr/security_file_open 在 CONFIG_LTO 下 noinline，自写）
- 构建过程与结果：`tools/bpf/resolve_btfids` 已通过内核构建入口成功编译（`logs/stage3-tools-resolve.log`，rc=0）。build14/15 在 `BTFIDS vmlinux` 报 `Unknown error -22`，定位为 `.BTF` 段被 LTO/`--gc-sections` 丢弃（`.BTF` 大小为 0），cherry-pick 上游 `65c204398928`（KEEP(*(.BTF))）；build16 能加载 BTF，但报 `FAILED unresolved symbol udp6_sock`，由 BTF 同名多类型触发旧 resolve_btfids 计数错误，cherry-pick 上游 `67208692802c`；build17 打印 7 个同名多类型警告后卡在 `should_failslab`（`CONFIG_FAULT_INJECTION=n` 下 `should_failslab`/`should_fail_alloc_page` 不存在），在 `kernel/bpf/verifier.c` 为二者加 `CONFIG_FAILSLAB`/`CONFIG_FAIL_PAGE_ALLOC` 保护；build18 卡在 `security_inode_getattr`，扫描 vmlinux `.BTF_ids` 的 34 个 ID 仅发现 `security_inode_getattr`/`security_file_open` 缺失（Clang 22 ThinLTO 已内联并从 vmlinux 删除），在 `security/security.c` 的 `CONFIG_LTO` 下给二者加 `noinline`；build19 rc=0：Image 55M，vmlinux `.BTF` 0x81b4ad（约 8.5MB，160464 个类型，无非 5.10 kind），`.BTF_ids` 0x98 且补丁成功，仅 7 个同名多类型警告。v5.10 libbpf/resolve_btfids 及工具头为目录快照同步，没有单一上游提交对应。


## Round 25：kTLS/TLS 与 BPF_STREAM_PARSER（build21 已验证）

- 配置：在 build19 基础上启用 `CONFIG_TLS=y`、`CONFIG_BPF_STREAM_PARSER=y`（olddefconfig 同时选择 `STREAM_PARSER`、`NET_SOCK_MSG`），配置备份 `.stage3-bpf/config-before-tls-round25`。
- build20（`logs/stage3-baseline-build20.log`，rc=2）在新增编译的 BPF_STREAM_PARSER 代码中暴露两个编译错误：`net/core/skmsg.c:493: use of undeclared identifier 'prot'`（2022 年 `saved_destroy` backport 依赖 5.10 `sk_psock_init` 中已有的 `prot` 局部变量）；`net/ipv4/tcp_bpf.c:397: use of undeclared identifier 'MSG_NO_SHARED_FRAGS'`（缺少 `312fc2b4` 的前置定义及 tcp.c 处理；同时 `tls_sw_sendpage_locked` 缺少 `d4ffb02d` 的原型、ops 注册与 flag）。
- 修复：cherry-pick `312fc2b4c82e`（John Fastabend，`net: do_tcp_sendpages flag to avoid SKBTX_SHARED_FRAG`）；cherry-pick `d4ffb02dee2f`（Willem de Bruijn，`net/tls: enable sk_msg redirect to tls socket egress`，解决 tls_sw.c 冲突，并按 v5.10 将 tls_main.c 赋值行逗号改为分号）；自写 `7489b3806f66`（`net: skmsg: add missing prot local for saved_destroy`）。当前 HEAD `7489b3806f66`（累计 2331），build21 已通过。
- build21（`logs/stage3-baseline-build21.log`，rc=0，HEAD `7489b3806f66`）验证通过：Image 55M，`.BTF` 0x81d96f（约 8.5MB），仍只有 7 个同名多类型警告；`net/tls/tls_main.o`、`net/tls/tls_sw.o` 和 BPF_STREAM_PARSER 相关代码全部编译链接通过。运行时待真机验证。

## Round 25：XDP_SOCKETS（build24 已验证）

- 配置：在 build21 基础上启用 `CONFIG_XDP_SOCKETS=y`（`CONFIG_XDP_SOCKETS_DIAG` 仍为 n，配置备份 `.stage3-bpf/config-before-xdp-round25`）。
- build22（`logs/stage3-baseline-build22.log`，rc=2）报 `net/xdp/xsk.c:288: implicit declaration of function 'dev_direct_xmit'`（`-Werror,-Wimplicit-function-declaration`）。这是 AF_XDP 早期前置提交未回填；当前树及所有本地 refs 都缺少该函数。
- 修复：cherry-pick 上游 `865b03f21162`（Magnus Karlsson，`dev: packet: make packet_direct_xmit a common function`），将 `packet_direct_xmit` 抽成公共 `dev_direct_xmit`；解决 `af_packet.c` 冲突，并按本地 2 参数 `validate_xmit_skb_list(skb, dev)` 适配（去掉上游 `again` 参数）。随后 build23（`logs/stage3-baseline-build23.log`，rc=2）报 `net/xdp/xdp_umem.c` 中 `struct netdev_rx_queue`/`struct netdev_queue` 无 `umem` 成员，这是 AF_XDP 早期前置 `661b8d1` 未回填；已 cherry-pick 上游 `661b8d1b0e3a`（Magnus Karlsson，`net: add umem reference in netdev{_rx}_queue`），解决 `netdev_queue` 的 `sb_dev` 上下文冲突（只加 `umem` 字段，不引入无关的 `sb_dev`）。当前 HEAD `267af19cc39e`（累计 2333），build24 通过。
- build24（`logs/stage3-baseline-build24.log`，rc=0，HEAD `267af19cc39e`）验证通过：Image 55M，`.BTF` 0x81e6c1（约 8.5MB），仍只有 7 个同名多类型警告；`net/xdp` 的 `xsk.o`、`xdp_umem.o`、`xsk_queue.o`、`xskmap.o` 全部编译链接通过。运行时待真机验证。

## Round 25：BPF_LIRC_MODE2（build25 已验证）

- 配置：在 build24 基础上启用 `CONFIG_BPF_LIRC_MODE2=y`（`CONFIG_RC_CORE=y`、`CONFIG_LIRC=y` 已满足；配置备份 `.stage3-bpf/config-before-lirc-round25`）。
- build25（`logs/stage3-baseline-build25.log`，rc=0，HEAD `267af19cc39e`）验证通过：Image 55M，`.BTF` 0x81e94a（约 8.5MB），仍只有 7 个同名多类型警告；`drivers/media/rc/bpf-lirc.o`、`lirc_dev.o` 编译链接通过。运行时待真机验证。

## Round 26：BPF_PRELOAD/bpfilter（build28/29 已验证）

- 调研见 `.stage3-bpf/preload-umh-research.md`；源码已入树，kbuild `userprogs` 基础设施缺失，目标 UMD 需要 aarch64 静态 libelf。
- 已用 crDroid 的 aarch64 musl sysroot（`/home/kmzs/crDroid/prebuilts/build-tools/sysroots/aarch64-unknown-linux-musl`，含 libc.a/libz.a/crt 对象）和 `external/elfutils` 0.193 源码构建 musl 静态 libelf：复制并修改 config.h 禁用 `USE_ZSTD`/`USE_ZSTD_COMPRESS`（sysroot 无 libzstd），用 Clang `--target=aarch64-unknown-linux-musl --sysroot=...` 编译 `libelf/*.c` 与除 color/printversion/crc32/dynamicsizehash 外的 `lib/*.c`，合并进 `.stage3-bpf/musl-aarch64/lib/libelf.a`，头文件在 `.stage3-bpf/musl-aarch64/include/`；静态链接测试通过（`.stage3-bpf/test-libelf-musl`）。
- 使用 `--target=aarch64-linux-gnu --sysroot=<musl> --rtlib=compiler-rt -fuse-ld=lld -unwindlib=none -static` 可静态链接；`--target=aarch64-linux-gnu` 与 musl sysroot 兼容。
- tools/lib/bpf 目标构建验证：`make -C tools/lib/bpf ... CC="clang --target=aarch64-linux-gnu" LD=ld.lld AR=llvm-ar EXTRA_CFLAGS="--target=aarch64-linux-gnu --sysroot=... -O2 -g -I.libelf" LDFLAGS="--target=aarch64-linux-gnu --sysroot=... --rtlib=compiler-rt -fuse-ld=lld -unwindlib=none -L.libelf"` 成功生成 `.stage3-bpf/libbpf-aarch64/libbpf.a`；`FEATURE-DUMP.libbpf` 为 libelf/zlib/bpf=1；日志 `.stage3-bpf/libbpf-aarch64-build2.log`。
- 观察：4.14 缺 `scripts/Makefile.userprogs` 与 `target-stem`（只有 `basetarget`）；top Makefile 的 `CC_CAN_LINK` 仅用 `scripts/cc-can-link.sh $(CC)`，未含 target/sysroot/linker flags，故 build 日志中 bpfilter 被跳过，需要适配；`USERCFLAGS`/`USERLDFLAGS` 也需按 `f67695c9` 回移。
- 实施（Round 26，进行中）：已合并 14 个提交（HEAD `5e9bee0d294b`，累计 2347）：
  - `3d44167ef6a7`/`bae83ae74038`：cherry-pick `7f3a59db`/`7f58b487`（kbuild userprogs + Clang 目标架构）。
  - `c957a13a7c04`/`46f765bf5270`：自写适配，补 `target-stem` 和 userprogs 对象目录创建。
  - `f40fe84b39c0`/`8016ecffedf3`：自写适配（参考 `f67695c9`/`9371f86e`），增加 `USERCFLAGS`/`USERLDFLAGS`，并让 `CC_CAN_LINK` 使用目标 userprogs flags + `-static`。
  - `298c7c7bfbe9`/`6f1cc3b3aad3`/`54a90b7ec039`：cherry-pick `8a2cc050`/`303a339f`/`619775c3`（bpfilter userprogs 与头文件路径、iterators `<argp.h>` 修正；303a 的 Makefile hunk 冲突时保留 userccflags，仅应用 main.c hunk）。
  - `de6ad5668e5e`：自写，`exit_umh()` guard 改为 `CONFIG_USERMODE_DRIVER`。
  - `521d874ce55e`：自写，preload Makefile 传目标 CC/LD/EXTRA_CFLAGS/LDFLAGS 并静态链接 UMD。
  - `2ff8a80b048e`：自写，CC_CAN_LINK 改用 `$(shell)`（4.14 无 `shell-cached`；原检查静默为空导致 bpfilter 总被跳过）。
  - `8523952a0315`：cherry-pick `38fd525a4c61`（Eric W. Biederman，`exit: Factor thread_group_exited out of pidfd_poll`）；解决本地 `kernel/fork.c` 冲突（保留本地 `unsigned int`/`POLLIN` poll 类型，丢弃上游重复 pidfd 代码块，并在本地 `pidfd_poll` 调用新助手）。
  - `5e9bee0d294b`：自写，userprogs 目录改为解析时 mkdir，绕开 VPATH 命中源树目录导致 objtree 目录未创建的问题（build27 直接原因）。
- 配置：build29 在 `.stage3-bpf/config-before-bpfilter-round26` 基础上启用 `CONFIG_BPFILTER=y`/`CONFIG_BPFILTER_UMH=y`（`CONFIG_BPF_PRELOAD`/`BPF_PRELOAD_UMD` 保持 y），build29 验证通过；`BPF_LSM` 仍为 n。
- build26（`logs/stage3-baseline-build26.log`，rc=2，HEAD `521d874ce55e`）在 `kernel/bpf/preload/bpf_preload_kern.c` 报 `thread_group_exited` 隐式声明（2 处）；同时 `net/Makefile` 仍报 bpfilter 被跳过，根因是 4.14 未定义 `shell-cached`、原 CC_CAN_LINK 检查恒为空。
- build27（`logs/stage3-baseline-build27.log`，rc=2，HEAD `8523952a0315`）已在 libbpf 目标构建与 `bpf_preload_kern.o` 编译上推进，但 `CC [U] kernel/bpf/preload/iterators/iterators.o` 报 `unable to open output file: No such file or directory`。根因：Kbuild 导出 `VPATH=$(srctree)`，`46f765bf5270` 用目录规则创建 objtree 目录时，make 因源树已有 `kernel/bpf/preload/iterators` 而认为目标已存在，未创建 objtree 目录。`5e9bee0d294b` 改为解析时 `mkdir -p`（与 Makefile.build 的 obj-dirs 处理一致）。
- build28（`logs/stage3-baseline-build28.log`，rc=0，HEAD `5e9bee0d294b`）验证 BPF_PRELOAD 通过：userprogs 编译 `kernel/bpf/preload/iterators/iterators.o`，链接 `bpf_preload_umd`（1.7M，aarch64 静态 ELF，无 INTERP），嵌入 `bpf_preload_umd_blob.o`；目标 libbpf.a 1.1M；BPF_PRELOAD/UMD 内核侧、BTF 和 Image 均通过，Image 57M，仍只有 7 个同名多类型 BTF 警告。
- build29（`logs/stage3-baseline-build29.log`，rc=0，HEAD `5e9bee0d294b`）验证 BPFILTER 通过：`net/bpfilter/bpfilter_kern.o`、`main.o`、`bpfilter_umh`、`bpfilter_umh_blob.o`、`bpfilter.o` 与 `net/ipv4/bpfilter/sockopt.o` 均编译/链接；`bpfilter_umh` 为 127K aarch64 静态 ELF（无 INTERP）；无 `CC cannot link executables` 告警；Image 57M，`.BTF` 0x81eefd（约 8.5MB），仍只有 7 个同名多类型警告。
- 下一步：进入 arm64 BPF trampoline/ftrace-direct + BPF_LSM 回移（OLK-5.10 legacy direct-call 路线）。
- 最终 crDroid 构建提醒：userprogs 目标需要 aarch64 musl sysroot（crDroid prebuilts）与 `.stage3-bpf/musl-aarch64` 静态 libelf；构建时需传入 `USERCFLAGS`/`USERLDFLAGS`（见 `.kernel-stage3-build.sh`）。

## Round 24 进展

- build6（HEAD `5493b49495df`，`logs/stage3-baseline-build6.log`，rc=2）已越过 Round 23 的 API 缺口，暴露以下新缺口；已按下列批次回填，待 build7 验证：
  - `kernel/bpf/inode.c`：`struct super_operations` 缺 `free_inode`。
  - `include/linux/skmsg.h`：缺 `static_assert`、`sg_init_marker`。
  - `net/core/filter.c`：缺 `sock_bindtoindex`、`sock_valbool_flag`、`tcp_sock_set_keepidle_locked`、`__in6_dev_get_safely`，以及 `dsack_dups` 等 TCP 统计字段。
  - `net/ipv4/metrics.c`：`tcp_ca_get_key_by_name()` 需要 `struct net *` 参数。
- build7（HEAD `5bbf3021dd66`，`logs/stage3-baseline-build7.log`，rc=2）进一步暴露：
  - `kernel/bpf/helpers.c`：缺 `ns_match`。
  - `net/core/filter.c`：`sock_bindtoindex` 需要 3 参数（`bool lock_sk`）；缺 `sizeof_field`、`NO_QUEUE_MAPPING` 和 `struct sock.sk_rx_queue_mapping`。
- build8（HEAD `ac25517d6557`，`logs/stage3-baseline-build8.log`，rc=2）进一步暴露：
  - `kernel/bpf/task_iter.c`：4.14 头文件不传递提供 `put_task_struct()`；自写 `a08e1df509b9` 直接 include `<linux/sched/task.h>`。
  - `net/core/sock_reuseport.c`：缺 `ida_alloc`/`ida_free`；回填源分支 `f7c32665a7bc`（移除 simple_ida_lock）和 `4654bcb8c420`（ida new API）。
- build9（HEAD `a08e1df509b9`，`logs/stage3-baseline-build9.log`，rc=2）进一步暴露：
  - `kernel/bpf/trampoline.c`：缺 `synchronize_rcu_mult`；参考树保留该宏，Pzqqt 基线的 `af189499fb08`（rcu: Squash backport from v5.4）删除了它；自写 `9ea0d0b3402c` 恢复宏。
  - `net/sctp/sm_make_chunk.c`：`fallthrough` 标签与新导入的 `fallthrough` 宏冲突；回填 `cec6c333250a` 把标签改名为 `unhandled`。
- build10（HEAD `9ea0d0b3402c`，`logs/stage3-baseline-build10.log`，rc=2）进一步暴露：
  - `kernel/bpf/cpumap.c`：缺 `build_skb_around`；回填 `b4be853c9259`。
  - `kernel/bpf/net_namespace.c`：`struct pernet_operations` 缺 `pre_exit`；回填 `9541fb132b07`。
  - `kernel/bpf/stackmap.c`：缺 `get_callchain_entry`/`put_callchain_entry` 与 `stack_trace_save_tsk`；回填 `57c5d7086c33`、`cd209e646e44`。
- build11（HEAD `b418e79e8668`，`logs/stage3-baseline-build11.log`，rc=2）进一步暴露：
  - `kernel/trace/bpf_trace.c`：缺 `nmi_uaccess_okay`；回填 `b61ba1dfb6fb`（本地 tlb.h 缺少源树的 CONFIG_MMU 包装，仅加入默认 nmi_uaccess_okay 宏）。
  - `kernel/trace/bpf_trace.c`：`group_send_sig_info` 需要 4 参数且缺 `PIDTYPE_TGID`；上游 `a63b73073756`/`174dfec36fd8` 依赖本地 4.14 基线没有的 `signal_struct.pids`/`task_pid_ptr` PID 布局，回填冲突过多而放弃，改由自写 `16d305179270` 用本地 `group_send_sig_info`/`send_sig_info` 兼容 `bpf_send_signal` 与 `bpf_send_signal_thread`。
- build12（HEAD `16d305179270`，`logs/stage3-baseline-build12.log`，rc=0）阶段性成功：在当前临时配置（A 项仍关闭）下生成 `Image`（约 47M）；此后自写 `8b26c9a1ea9c` 清理 `fs/incfs/vfs.c` 的重复 `__poll_t` typedef（只删除本地 typedef），build13 增量验证运行中。
- build13（HEAD `8b26c9a1ea9c`，`logs/stage3-baseline-build13.log`，rc=0）：清理 incfs 重复 `__poll_t` typedef 后增量构建成功，生成 `Image`（约 47M）；A 项仍关闭，bpfilter 被跳过（CC cannot link executables）。
- 本轮已应用（均来自参考分支且作者非 kmzs123；冲突适配记录在对应 apply log）：
  - `compile-api-closure2-list.txt`：6 个（fallthrough、saw_unknown、synflood 2 个、flow ICMP 2 个）。
  - `compile-tcp-stats-list.txt`：W1 1578–1587 的 10 个 TCP 统计前置（含 `dsack_dups` 字段与 TCP_NLA 系列）。
  - `compile-api-closure3-list.txt`：9 个（static_assert、sg_init_marker、free_inode、sock_valbool_flag、sock_bindtoindex、tcp_sock_set_keepidle_locked、IPv6 ingress 统计 + `__in6_dev_get_safely`、`tcp_ca_get_key_by_name` netns 化）；其中 `dsack_dups` 已由 TCP stats 批次应用。
  - `compile-build7-prereq-list.txt`：5 个（28962370 tx_queue_mapping 改 unsigned short/NO_QUEUE_MAPPING、ccbfa5ac rx queue mapping、cf87dcc sock_bindtoindex 可选锁、f91f011 sizeof_field、d58ff4d ns_match）。
  - `compile-build8-prereq-list.txt`：2 个 IDA 前置（f7c32665a7bc、4654bcb8c420）；另自写 a08e1df509b9 补 `task_iter.c` 对 `sched/task.h` 的直接包含。
- build9 修复：回填 `cec6c333250a`（SCTP 标签改名）；自写 `9ea0d0b3402c`（恢复 `synchronize_rcu_mult`）。
- build10 修复：回填 `compile-build10-prereq-list.txt`（b4be853c9259、9541fb132b07、57c5d7086c33、cd209e646e44）。
- build11 修复：回填 `b61ba1dfb6fb`（nmi_uaccess_okay 默认值）；`a63b73073756`/`174dfec36fd8` 因 PID 布局依赖放弃；自写 `16d305179270` 适配 bpf_send_signal。
- build12 结果：核心临时配置 Image 构建成功（rc=0）。
- build13 结果：增量 Image 构建成功（rc=0），当前树干净；A 项仍关闭。
- 本地适配/省略说明：
  - `ed163e6d`（sock_bindtoindex）：只保留 BPF 所需的 helper 与 `sock_setbindtodevice` 调用；基线没有 SO_TXTIME、SO_BINDTOIFINDEX、UDP tunnel `bind_ifindex`，这些 hunk 未加入。
  - `e8983b32`（tcp CA netns）：只加入 per-net `tcp_congestion_control`，未加入基线缺失的 per-net fastopen 字段；保留 `bpf_try_module_get`/`bpf_module_put` 语义。
  - flow ICMP 回填只取上游新增 helper，避免重复加入本地已移动到 `kernel/bpf/net_namespace.c` 的函数。
- Round 24 结束时 HEAD `8b26c9a1ea9c`，累计 2312 个提交，build12/build13 Image 构建均 rc=0（临时配置，A 项仍关闭，bpfilter 被跳过）。
- 非致命遗留：`fs/incfs/vfs.c` 的局部 `__poll_t` typedef 与新增全局定义重复，待清理。

## Round 23 已解决

- `olddefconfig`：首次编译因新的 Kconfig 选项（`BPF_LSM` 等）需要交互输入而中止，已非交互迁移配置。
- `47e3d03101e0`（源提交）`UPSTREAM: define __poll_t, annotate constants`：回填后为 `f9e719190cd3`。`kernel/bpf/ringbuf.c`、`kernel/bpf/syscall.c`、`net/xdp/xsk.c` 使用 `__poll_t`，Pzqqt 4.14 仅在 `fs/incfs/vfs.c` 有局部 typedef；该提交定义全局类型并标注 poll 常量。
- 自写 `eea86aeb2f7e` `kallsyms: declare struct cred before kallsyms_show_value()`：4.14 的 `include/linux/kallsyms.h` 在函数原型之后才声明 `struct cred`，参考树由 `linux/mm.h`/`linux/module.h` 间接提供；未找到局部适用的上游修复，移动前向声明以修复 `bpf_dump_raw_ok()` 的类型检查。
- 自写 `b26b298fd8b9` `media: rc: ir-spi: include linux/uaccess.h`：本地 Pzqqt `ir-spi.c` 的 Xiaomi 变体依赖已删除的 `lirc_dev.h` 传递包含 `copy_from_user`；改为直接包含通用 uaccess 头。
- 自写 `62f539faa4d0` `tracing: skip BPF probes for trace events with >12 arguments`：W1/W2 导入的 `include/trace/bpf_probe.h` 只支持 12 参数（上游 raw tracepoint ABI）；Pzqqt 的 SDE rotator trace 有 18 参数事件，IWLWIFI trace 有 17 参数事件。增加 `TRACE_BPF_PROBE_PASS` 标记，只在 `bpf_probe.h` 再包含 trace header 时跳过这些超限事件的 BPF raw tracepoint 钩子；普通 tracepoint 和 perf 事件格式保留。上游未提高 12 参数上限（2026 年 bpf-next 讨论仍复用 `MAX_BPF_FUNC_ARGS`）。

## 历史：Round 23 build3 错误（已解决）

- `net/bpf/test_run.c`：`__diag_push`/`__diag_ignore`/`__diag_pop` 未定义；`ALLOW_ERROR_INJECTION` 当前只有单参数宏。
- `kernel/events/core.c`：`__PERF_SAMPLE_CALLCHAIN_EARLY` 未定义；`kernel/bpf/stackmap.c` 也引用它。
- `kernel/bpf/syscall.c`：`check_zeroed_user` 未声明；`EPOLLERR` 未定义；`atomic64_fetch_add_unless` 未声明；`AUDIT_OFF`/`audit_context()` 未声明；`perf_get_event` 未声明。

## 历史：Round 23 定位的上游前置（均已处理，映射见 apply 日志）

按待回填顺序/依赖记录，完整 hash 如下：

- `671c9ff2e3dfa206618f8f777f8e64dd03bb07c8` `UPSTREAM: kbuild: add macro for controlling warnings to linux/compiler.h`（`__diag_*`）。
- `078e9619486f2fddac0f67f116c313997f02106c` `BACKPORT: error-injection: Add injectable error types`（两参数 `ALLOW_ERROR_INJECTION`；`6bb554d5907e6471d1648250f285c123cfa2db02` 和 `49e57b79e7a99d7e88693ec1fc4362f2437756b2` 已在当前历史）。
- `f626e3200791a7d6bbf54fbfc624588b127c8071` `BACKPORT: perf/UAPI: Clearly mark __PERF_SAMPLE_CALLCHAIN_EARLY as internal use`（`dedc195033601ff7cfb9d388e9032fa12f283427` 已在当前历史）。
- `847a149ae7dee117124b7981cc726951ff3063e3` `UPSTREAM: perf/core: add perf_get_event() to return perf_event given a struct file`。
- `9afc27eca18cdef20edf9fd6183fd8f4288cee6f` `BACKPORT: lib: introduce copy_struct_from_user() helper`（提供 `check_zeroed_user()`/`copy_struct_from_user()`）。
- audit 链（源分支有 `AUDIT_OFF` 与 `audit_context()`；待确认 954 与 24144 的先后）：
  - `9321d526dd731588f09508af48de50041785a26a` `audit.h: replace defines with C stubs`（已确认是下列两项的祖先）；
  - `954f8f20119fa0e3c79fd04125de10e459b66ea0` `BACKPORT: audit: use inline function to get audit context`；
  - `24144d4030af1789caa0f69dbc94fbe987798f61` `UPSTREAM: audit: eliminate audit_enabled magic number comparison`。
- `3fe440096aa90bc22b12dd768b5f8ac9fd09744e` `UPSTREAM: preparation to switching ->poll() to returning EPOLL...`（仅改 `include/linux/poll.h`，加入 `uapi/linux/eventpoll.h`；可先评估该提交与 `__poll_t` 的关系）。也可在 `kernel/bpf/syscall.c` 局部补 `<uapi/linux/eventpoll.h>`，但优先回填上游。
- atomic64 链：`11ecbe02bff5a37c940d7b0efc84366c45baf424`（`atomics: Prepare for atomic64_fetch_add_unless()`）、`43d75dbdf89f692b291b743f4b898ed8b6d4f24f`（`atomics/generic: Define atomic64_fetch_add_unless()`）、`a9402443c82b4c916ec8f323885b4b9013544672`（`atomics/treewide: Make atomic64_fetch_add_unless() optional`）。当前树已有 `include/asm-generic/atomic-instrumented.h`，但未定义 `atomic64_fetch_add_unless`；需核对上述提交是否可直接回填，或做最小 4.14 原子 API 适配/fallback。

## 已知后续风险

- 参考分支较新的通用 API 依赖可能还有更多（编译会继续暴露）；优先在源分支历史查找上游提交并 `git cherry-pick -x -s`，只有确实无适配时才自写并在提交信息说明。
- 当前 `.config` 没有启用 A 项，编译通过也不能作为 A 项验收；A 项实现完成后需启用 `BPF_LSM`、`DEBUG_INFO_BTF`、`TLS`/`BPF_STREAM_PARSER`、`BPF_PRELOAD`/`BPFILTER` 等并重新做干净编译。
- 三项 A 项只读调研均已完成，报告见 `.stage3-bpf/btf-toolchain-research.md`、`.stage3-bpf/arm64-trampoline-research.md`、`.stage3-bpf/preload-umh-research.md`。
