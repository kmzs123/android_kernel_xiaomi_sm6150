# 阶段 3 可选特性只读分析：AF_XDP/XSKMAP 与 XDP 驱动支持

> 分析对象：`/home/kmzs/DSH/android_kernel_xiaomi_sm6150`（内核仓库），当前分支 `stage3-bpf`，HEAD `eb99854408e8`（基于 `f90ec5738ea6`）。
> 源 ref：`refs/lineage/qcom-sm8150-20`（head `4a6b6ab5a1e4`）。W1=`66beaaa3..1adbb9f8`（first-parent 非 merge 1662 个），W2=`f86aafff..9be6616473e5`（first-parent 非 merge 1062 个，不含末尾 OpenELA merge）。
> 本分析只读；未修改内核仓库源码，未执行 cherry-pick/checkout/apply_patch。所有产物在 `/home/kmzs/DSH/.stage3-bpf/`。

## 0. 结论摘要

- **W1 第 231 个候选（c5fb75ee, `BPF_MAP_TYPE_XSKMAP`）之前必须补入五个 net/xdp 核心提交**，源序连续为：`eccf940814c5` → `1e725c77f471` → `02ff66ec6868` → `aa274b9f216a` → `9cf5f955568e`（W1 源序 286–290）。它们是 AF_XDP 的第一批提交，之间没有其它更早的 xsk 提交需要回填。五者之间是严格前置关系；`c5fb75ee` 需要 290 导出的 `xsk_rcv/xsk_flush/xsk_generic_rcv`，`9941ba07`/`5175d8b7` 需要 `c5fb75ee` 和 290。
- **新增候选总数：W1 79 个、W2 16 个**（当前 HEAD 未应用且不在原 `w1-candidates.txt`/`w2-candidates.txt` 中；全量范围内候选为 W1 176、W2 61，含 APPLIED/CAND#，见第 6 节与 `-all.txt`）。
  - W1 79 个按组：AF_XDP core 64、XDP core API 13、必需通用依赖 2（`9127d94e`、`9e1d4588`）。
  - W2 16 个按组：AF_XDP core 2（`a8c0aefb`、`3b28ce08`）、XDP core API 12、XDP 驱动 2（`93ce2310`、`d4e4cbfb`）。
- **特别发现（编译/配置门）：W1 源树没有定义 `net_device_ops.ndo_xsk_async_xmit`**，但 `net/xdp/xdp_umem.c` 和 `net/xdp/xsk.c` 在 W1 中引用了它（由 `ed540051` 等引入），`git grep` 在整个 W1 源树找不到该成员定义。因此 `CONFIG_XDP_SOCKETS=y` 在 W1 阶段无法编译通过。W2 的 `3b28ce0839b0` 把引用改为 `ndo_xsk_wakeup` 并在 `include/linux/netdevice.h` 加入该成员后，才具备启用 `CONFIG_XDP_SOCKETS=y` 的编译条件。**建议在 W2 `3b28ce08` 应用之前保持 `CONFIG_XDP_SOCKETS=n`**（或明确决定把 `3b28ce08` 提前乱序应用，不推荐作为默认）。
- **`PF_XDP`/`AF_XDP`/`SOL_XDP` 直到 `d10ee6a0`（W1 源序 1169）才定义**；五个核心提交和 `c5fb75ee` 在源序 286–291 已引用这些符号。因此同样不能在 `d10ee6a0` 之前启用 `CONFIG_XDP_SOCKETS=y`。由于 `c5fb75ee` 只把 `xskmap.o` 放在 `CONFIG_XDP_SOCKETS=y` 下编译，保持 config=n 时不会产生未定义符号，但 AF_XDP 核心代码也不会被编译验证。
- **`b011465d`（W1 源序 192，generic XDP 的 xdp_rxq_info）必须作为乱序回填补入**：它引入 `netif_get_rxqueue()` 和 `netdev_rx_queue.xdp_rxq`，而现有候选 **CAND#233 `60e85ad8`（generic XDP + bpf_xdp_adjust_tail）** 和 **CAND#235 `5175d8b7`（XDP_SKB 侧 AF_XDP 接线）** 的 context/代码直接使用它们；当前 HEAD 没有这些符号。它源序在已应用批次 CAND#150 之后、CAND#151 之前，现已越过 #151–#230，需在继续 #231 之前（最迟在 #233 之前）单独回填，并处理 `net/core/dev.c`/`include/linux/netdevice.h` 的上下文冲突。五个 net/xdp 核心提交本身不依赖它，但原候选 #233/#235 依赖它。
- **`229a9fab`（W2 源序 548）顺带扩展了 `include/net/netlink.h` 的 `struct nla_policy`**（`validation_type`、`netlink_range_validation`、`strict_start_type` 等），而当前 Pzqqt 4.14 的 `lib/nlattr.c` 并不支持这些校验字段；该 netlink 布局变更**不是 XDP 功能/编译所必需**。建议 cherry-pick 时丢弃 `include/net/netlink.h` hunk，并去掉 `ifla_xdp_policy` 中的 `[IFLA_XDP_UNSPEC] = { .strict_start_type = ... }` 行，保留 `IFLA_XDP_EXPECTED_FD`、`XDP_FLAGS_REPLACE`、`dev_change_xdp_fd(..., expected_fd, ...)` 等 XDP 部分（W2 550–555 的 XDP link 代码依赖这些 XDP 部分）。
- **必需通用（非 BPF）前置：`9127d94e0d00`（RCU helper）是 W1 CAND#848 `583c0ece`（cpumap kthread 报告 RCU QS）的必需前置**；它只新增 `rcu_softirq_qs_periodic` 宏（当前树已有 `rcu_softirq_qs`），源序 1413，需插在 CAND#847 后、#848 前。另 `9e1d458898a5`（mm: add dma_addr_t）用于 `338adf1fc28d`（`page_pool_get_dma_addr`），但 `338adf1f` 本树无调用者，二者对 AF_XDP/XSKMAP 编译不是必需，且 `9e1d4588` 的 context 依赖 W1 里一串 mm struct page 重排，建议成对跳过。若保留 229a9fab 的 netlink hunk，还会需要 W2 547 的 `5c7494b1`（见 3.2），建议丢弃该 hunk 以避免。
- **相邻发现（非本报告 AF_XDP/XDP 主候选集）**：W1 CAND#908 `f6afe072`（`bpf_tcp_gen_syncookie` helper，可从 XDP 调用）依赖 W1 源序 8 的 `0d323b382dd2`（`tcp: add skb-less helpers to retrieve SYN cookie`），当前 HEAD 未应用且不在原候选清单。若本次要导入该 BPF helper，需在 #908 前补入 `0d323b`；它已单独列在 `optional-af-xdp-w1-adjacent.txt` 和 3.1 表中，不计入 AF_XDP/XDP 主清单的数量。
- **作者检查**：W1/W2 两个 first-parent 非 merge 范围中没有作者为 kmzs123 的提交；本次新增 95 个候选的作者也均为上游/社区作者，不含 kmzs123。详见第 8 节。
- 排除项：纯 tools/selftests、纯 SPDX/treewide 机械提交（如 `1690e74b` CAND#266、`1cecdb565289` CAND#738、`543ff330a58f` CAND#737）未放入本范围候选清单；`1690e74b` 虽为 xsk SPDX 清理，也按范围排除。AF_XDP 示例/文档 `eaa94bcf` 作为可选 AF_XDP 内容保留在新增清单中并标注非必需。

## 1. 方法与状态口径

- 对 W1/W2 的 first-parent 非 merge 提交逐一建立源序索引；按以下条件筛选本范围候选：
  - 主题/改动涉及 `xdp`、`xsk`、`AF_XDP`、`XSKMAP`、`page_pool`、`cpumap`/`devmap` 等 XDP 核心路径；
  - 或改动 `net/xdp/`、`include/net/xdp_sock.h`、`include/uapi/linux/if_xdp.h`、`include/uapi/linux/xdp_diag.h`、`include/net/netns/xdp.h`、`kernel/bpf/xskmap.c`；
  - 额外纳入 `8e82f811`（cpumap 类型）、`02417dfe`（XDP map redirect 修复）、`cfffabe2`（XDP attach 修复）、`9127d94e`（RCU helper）和 `9e1d4588`（mm dma_addr_t）作为 XDP/通用前置；`0d323b` 作为相邻 BPF/XDP helper 前置单列（不计入主清单）。
- 状态定义：
  - **APPLIED**：当前 `stage3-bpf` 已通过 cherry-pick 应用（按 `cherry picked from commit <hash>` 核对）；
  - **CAND#n**：在原始 `w1-candidates.txt` / `w2-candidates.txt` 第 n 个（当前 HEAD 未应用，除非同时标 APPLIED）；
  - **NEW**：当前 HEAD 未应用且不在原候选清单，需本报告新增。
- 范围候选按组/状态的矩阵如下（含 APPLIED/CAND#/NEW）：

| 波次 | 组 | APPLIED | CAND# | NEW |
| --- | --- | --- | --- | --- |
| W1 | AF_XDP core | 0 | 12 | 64 |
| W1 | XDP core API | 31 | 53 | 13 |
| W1 | XDP 驱动 | 1 | 0 | 0 |
| W1 | 必需通用依赖 | 0 | 0 | 2 |
| W2 | AF_XDP core | 0 | 5 | 2 |
| W2 | XDP core API | 0 | 40 | 12 |
| W2 | XDP 驱动 | 0 | 0 | 2 |

- 本树是 4.14：`struct net_device` / `net_device_ops` 位于 `include/linux/netdevice.h`，不存在 `include/net/netdevice.h`；本报告所说 netdevice 前置均指 `include/linux/netdevice.h`。XDP 核心 API 的前置文件还包括 `net/core/dev.c`、`net/core/xdp.c`、`include/net/xdp.h`、`net/core/page_pool.c`、`include/net/page_pool.h`、`net/core/filter.c`、`kernel/bpf/{devmap,cpumap,xskmap}.c`、`include/trace/events/xdp.h`。
- 新增候选文件（可直接插入现有 W1/W2 应用流，按源 first-parent 顺序）：
  - `optional-af-xdp-w1.txt`（79 行）
  - `optional-af-xdp-w2.txt`（16 行）
- **最小必需集提示**：若只应用必需的 AF_XDP/XDP 依赖，可从 `optional-af-xdp-w1.txt` 跳过 `eaa94bcf`（示例/文档）以及 `9e1d4588`+`338adf1f`（可选 page_pool dma helper 对；`9e1d4588` 还与 W1 mm struct page 重排冲突）；其余 W1 新增项均对应 AF_XDP/XDP 核心、XDP 驱动支持，或既有原候选（#233/#235、#848 等）的编译/功能前置。W2 新增项除 `a8c0aefb` 需要 `CONFIG_XDP_SOCKETS_DIAG` 才编译外均为 XDP 核心/驱动/AF_XDP 必需项。
- 全量范围候选（含 APPLIED/CAND#/NEW）：
  - `optional-af-xdp-w1-all.txt`（176 行）
  - `optional-af-xdp-w2-all.txt`（60 行）
- 插入位置中的 CAND#n 为原始候选编号；W1 的 CAND#737/#738（`543ff330`、`1cecdb`）是纯 SPDX treewide，按范围应跳过，因此 W1 源序 1169–1194 的块实际插在 CAND#736 之后、CAND#739 之前（源序 1166 与 1195 之间，跳过 #737/#738）。

## 2. 五个 net/xdp 核心提交（W1 源序 286–290）与依赖

| 顺序 | 完整 hash | 主题 | 直接依赖 | 说明 |
| --- | --- | --- | --- | --- |
| 286 | `eccf940814c57772b4be3164503d2e527d7b2191` | xsk: add user memory registration support sockopt | 无更早 xsk 提交；使用已存在的 socket/mm 基础 API | 新建 `net/xdp/xsk.c`、`xdp_umem.c/h`、`xdp_umem_props.h`、`include/net/xdp_sock.h`、`include/uapi/linux/if_xdp.h`、`net/xdp/Makefile`、`net/Makefile`（`CONFIG_XDP_SOCKETS`）。引用 `PF_XDP`/`SOL_XDP`（在 1169 定义）。 |
| 287 | `1e725c77f47158bd6e73c71cb16575116089774e` | xsk: add umem fill queue support and mmap | 286 | 新增 `xsk_queue.c/h` 与 fill queue/mmap。 |
| 288 | `02ff66ec686888524b24bed44086e1f4eb7399f3` | xsk: add Rx queue setup and mmap support | 287 | Rx 队列与 mmap。 |
| 289 | `aa274b9f216a2aa85ebd513e0048744542bdaaba` | xsk: add support for bind for Rx | 288 | bind；引用 `AF_XDP`/`PF_XDP`。 |
| 290 | `9cf5f955568e206433f3d607e85fa23abc97420b` | xsk: add Rx receive functions and poll support | 289；已应用的 xdp_rxq_info/xdp_frame/page_pool/xdp allocator 状态 | 修改 `net/core/xdp.c`/`include/net/xdp.h`，新增并导出 `xdp_return_buff`，导出 `xsk_rcv/xsk_flush/xsk_generic_rcv`；`c5fb75ee` 的 xskmap 直接使用这些符号。 |

**对补充问题 3 的明确回答：**

1. **顺序**：五个提交在源 first-parent 顺序中连续（286–290），必须按上述顺序应用；287 依赖 286、288 依赖 287、289 依赖 288、290 依赖 289。
2. **是否依赖已应用批次之后的提交**：
   - 不依赖源序 291 之后的任何 **xsk 功能提交**；它们是第一批 xsk 提交，之前没有更早的 xsk 提交需要回填。
   - 但存在两个“符号/配置”层面的后置依赖：
     - `PF_XDP`/`SOL_XDP`/`AF_XDP` 由源序 1169 的 `d10ee6a0` 定义；在这之前只能保持 `CONFIG_XDP_SOCKETS=n`（此时 `net/xdp` 不参与编译）。
     - 整个 W1 源树缺少 `ndo_xsk_async_xmit` 定义（见第 3.3 节），因此即使 `d10ee6a0` 之后，只要 `CONFIG_XDP_SOCKETS=y`，在 W1 阶段仍会因 `net/xdp/xdp_umem.c`/`xsk.c` 引用不存在的 `net_device_ops` 成员而编译失败；必须等到 W2 `3b28ce08` 或提前乱序引入它。
   - `c5fb75ee`（#231）依赖 290 的导出和 `xsk_is_setup_for_bpf_map`（由它自己添加）；`9941ba07`（#232）和 `5175d8b7`（#235）依赖 `c5fb75ee` 与 290。因此五个提交补入后，原 #231–#232 可按原计划继续。
   - **但原候选 #233 `60e85ad8` 与 #235 `5175d8b7` 还依赖另一个当前缺失的源序更早提交 `b011465d`**（它引入 `netif_get_rxqueue()` 与 `xdp.rxq = &rxqueue->xdp_rxq`；两者 diff 的 context/代码均出现这些符号）。这五个 net/xdp 核心提交本身不依赖 `b011465d`，但若继续原 W1 候选流到 #233/#235，必须在它们之前回填 `b011465d`；建议放在 #231 之前以保持源序。当前 HEAD 没有 `netif_get_rxqueue`/`xdp_rxq`。
3. **是否需要先补源序更早的 xsk 提交**：不需要。`eccf9408` 之前 W1 源序 66beaaa3.. 范围内没有 net/xdp 相关提交；已应用的 `ea3c170c`、`5982012c`、`e39e494c`、`d24bb47c`、`62ad9d55`、`c77b9577` 等 XDP 核心前置已经具备。
4. **乱序回填**：这五个提交不需要乱序；它们正好位于已应用 CAND#230（源序 285）之后、CAND#231（源序 291）之前。真正需要乱序回填的是 `b011465d`（源序 192）；它**不是**这五个提交的依赖，但却是原候选 #233/#235 的依赖，见第 4 节与第 7 节。

## 3. 必需前置、通用依赖与配置门

### 3.1 必需的通用（非 BPF）前置

| 完整 hash | 源序 | 说明 |
| --- | --- | --- |
| `9127d94e0d009da28a6a83be193e442acc7a74c8` | W1 1413 | `rcu: add a helper to report consolidated flavor QS`；新增 `rcu_softirq_qs_periodic` 宏，供 W1 CAND#848 `583c0ece`（cpumap kthread 报告 RCU QS）使用。**必需**；当前树已有 `rcu_softirq_qs`，仅缺该宏；源序插入 CAND#847 后、CAND#848 前。 |
| `9e1d458898a556b5c25fd8b642bf2132bd2f42b2` | W1 1263 | `mm: add dma_addr_t to struct page`；为紧随其后的 `338adf1f` 提供 `page->dma_addr`。这是可选的非 XDP 通用前置（与 `338adf1f` 成对）；本范围必需的通用前置是 `9127d94e`。注意：其源 parent 位于 W1 源序 1238–1262 的一串 mm `struct page` 重排（`e74a47ab`、`1b0f179b` 等，均非本范围/非原候选）之后，当前 4.14 的 `struct page` 布局不同，直接 cherry-pick 预计冲突，需手工适配或连同这些 mm 前置一起引入；因此更建议跳过这对。 |
| `338adf1fc28db1bcd2c673026ce4016f5b2be439` | W1 1264 | `page_pool_get_dma_addr`，定义在 `include/net/page_pool.h`，本树 `git grep` 无调用者；需与 `9e1d4588` 成对。二者对 AF_XDP/XSKMAP 编译非必需。 |
| `5c7494b1f43630bb67e8f8d27d731bcbe594e2d3` | W2 547 | `netlink: make validation_data const`；**仅当保留 229a9fab 的 `include/net/netlink.h` hunk 时才需要**（229a9fab 的 parent context 已是 `const void *validation_data`）。当前 HEAD 未应用、也不在 w2-candidates；按 3.2 建议丢弃 netlink hunk 时不需要它。 |
| `0d323b382dd226c2abfc97d7414f5144b8eb1b9e` | W1 8 | `tcp: add skb-less helpers to retrieve SYN cookie`；**相邻 BPF/XDP 候选的外部前置**：W1 CAND#908 `f6afe072`（`bpf: add bpf_tcp_gen_syncookie helper`，该 helper 可从 XDP 调用）使用 `tcp_v4_get_syncookie()`/`tcp_v6_get_syncookie()`；当前 HEAD 没有这些符号。它不在 w1-candidates，也不在 AF_XDP/XDP 主候选集里（放在单独 `optional-af-xdp-w1-adjacent.txt`）；若本次不导入该 BPF helper 可忽略。若导入，需在 CAND#908 之前补入；因源序 8 已远早于当前进度，属乱序回填，且触及 TCP 代码，预期与 Pzqqt/LA.UM TCP 改动产生冲突。 |

没有发现其它强制性的非 XDP 前置（netlink 重构、新 API 等）；`229a9fab` 的 netlink 布局扩展是可选/建议丢弃的，不属于必需前置；若保留它，则需额外引入 W2 547 `5c7494b1`（见 3.2）。

### 3.2 `229a9fab` 的 netlink 变更拆分评估

- `229a9fab` 的 XDP 功能部分：`IFLA_XDP_EXPECTED_FD`（`include/uapi/linux/if_link.h`）、`XDP_FLAGS_REPLACE`、`dev_change_xdp_fd(..., int expected_fd, ...)` 签名及 rtnetlink 处理；W2 的 `550 08f1de02` 等 XDP link 代码直接使用该签名与 `XDP_FLAGS_REPLACE`，因此 **XDP 部分是必需的**。
- 其 `include/net/netlink.h` hunk 新增 `struct netlink_range_validation`、`struct netlink_range_validation_signed`、`struct nla_policy` 的 `validation_type` 与 union（含 `strict_start_type`），并在 `ifla_xdp_policy` 使用 `.strict_start_type`。当前 `lib/nlattr.c` 不识别 `validation_type`/`strict_start_type`，且源 W2 的 `lib/nlattr.c` 也没有对应实现；XDP 的 EXPECTED_FD 检查不依赖这些字段。
- **建议**：cherry-pick `229a9fab` 时丢弃 `include/net/netlink.h` hunk，并删除 `ifla_xdp_policy` 的 `[IFLA_XDP_UNSPEC] = { .strict_start_type = IFLA_XDP_EXPECTED_FD }` 一行；其余 XDP 部分按原样应用。这样可避免把不必要的新 netlink 依赖和 `struct nla_policy` 布局变化带入本树。若坚持原样 cherry-pick，也不会造成 XDP 编译错误，但会引入未使用/不被 `lib/nlattr.c` 执行的字段，并增加与其它 netlink 回移的冲突面。另：源 W2 在 229a9fab 前一行（源序 547）有 `5c7494b1f436`（netlink: make validation_data const），它把 `struct nla_policy.validation_data` 改为 `const void *`，是保留 netlink.h hunk 时的上下文前提；该提交不在 w2-candidates，若丢弃 netlink hunk 就不需要引入。
- 依赖：`229a9fab` 依赖 W1 源序 1213 的 `b2e02285`（`IFLA_XDP_DRV/SKB/HW_PROG_ID`）和 W1 `babc2c1f`/`40f64c85` 的 XDP 查询接口；源序已保证。

### 3.3 配置/编译门：`CONFIG_XDP_SOCKETS` 与 `ndo_xsk_async_xmit`

- `CONFIG_XDP_SOCKETS` 在没有 `d10ee6a0` 的 Kconfig 之前并不存在（`net/xdp/` 也不被编译）；因此 286–290 的 `PF_XDP`/`SOL_XDP`/`AF_XDP` 引用在 `CONFIG_XDP_SOCKETS=n` 时不会触发编译。
- **关键**：W1 源树 `include/linux/netdevice.h` 的 `struct net_device_ops` 没有 `ndo_xsk_async_xmit` 成员；`net/xdp/xdp_umem.c:108` 和 `net/xdp/xsk.c:193` 在 W1 中引用它。`git grep ndo_xsk_async_xmit` 在整个 W1 头（`1adbb9f8`）只找到这两处使用，没有定义。因此 W1 状态下开启 `CONFIG_XDP_SOCKETS=y` 会报 `struct net_device_ops has no member named 'ndo_xsk_async_xmit'`。W2 源序 805 的 `3b28ce0839b0` 改成 `ndo_xsk_wakeup` 并在 netdevice.h 定义该成员后，才可编译。
- 结论/建议：
  - 默认保持 `CONFIG_XDP_SOCKETS=n`，直到 W2 `3b28ce08` 应用完毕；这与源序一致，但意味着 W1/W2 前期 AF_XDP 代码没有内核编译覆盖，最终一次性启用验证。
  - 如果必须在 W2 之前做 AF_XDP 编译验证，可考虑把 `3b28ce08` 提前乱序应用（它只改 netdevice.h、xdp_umem.c、xsk.c，依赖 W1 的 xsk 状态）；这会偏离源 first-parent 顺序，需单独记录并注意与后续 W2 xskmap/xsk 补丁的上下文。
  - 最终 `d10ee6a0` 之后方可新增 `CONFIG_XDP_SOCKETS=y`（`CONFIG_XDP_SOCKETS_DIAG=y` 可选，供 `a8c0aefb` sock_diag 使用）。`phoenix_defconfig` 当前没有 `CONFIG_XDP_SOCKETS`/`CONFIG_PAGE_POOL` 设置；`CONFIG_BPF_SYSCALL=y` 已存在。`CONFIG_XDP_SOCKETS` 的 Kconfig 依赖 `BPF_SYSCALL`。
  - 内核目标（phoenix）当前 defconfig 只启用 `CONFIG_TUN=y`、`CONFIG_VETH=y`，未启用 ixgbe/nfp/qede/bnxt/mlx/virtio_net；XDP 驱动提交中这些驱动的改动在默认配置下不会编译验证。若需验证，需要额外配置或 allyesconfig 类编译。
  - **源 W1/W2 不包含 AF_XDP 驱动零拷贝支持**：在 W2 头（`9be6616473e5`）`git grep ndo_xsk_wakeup / XDP_SETUP_XSK_UMEM / xdp_umem_get / xsk_buff -- drivers/net` 无结果，W1/W2 也没有为 ixgbe/i40e/mlx5 等实现 `XDP_SETUP_XSK_UMEM`/xsk wakeup 的提交。源分支的 XDP“驱动支持”在本范围主要是共享核心 API（ndo_bpf/ndo_xdp_xmit/xdp_frame/page_pool/xsk wakeup 接口等）加少量驱动修正/清理（nfp 查询、teardown、virtio_net、ixgbe ndo_xdp_flush 清理）。因此完整回移后，本树可用的 AF_XDP 数据路径是 **generic/SKB copy 模式**；驱动零拷贝需要 W1/W2 之外的额外来源（或自行实现驱动回调），不在本清单内。

### 3.4 已由 BPF 核心候选覆盖、但 XSKMAP/XDP 相关的依赖（不新增，仅提示）

以下提交不在本报告新增清单中（它们是通用 BPF 核心，已在 `w1-candidates.txt`/`w2-candidates.txt` 中），但 XSKMAP/AF_XDP/XDP 代码会用到其 API，应用时必须保持源序先于相关 XSKMAP 提交：

- W1：`f13ca2b0ba54`（map lookup 不支持返回 EOPNOTSUPP，CAND#535）、`931193c1c150`、`f2d4363b7c8a`、`734cff0f050c`、`27cddacb873b`（BPF map 内存记账，CAND#733–736）、`2819daae8271`（BTF/map dump，CAND#383）、`e3e9e56dd442`（ndo_bpf/offload 清理，CAND#565）。
- W2：`9fa2de5f75b0`（XSKMAP xdp_sock 数组，CAND#19）、`5b6d652db321`（XSKMAP map_gen_lookup，CAND#20）、`c672e3f74f81`（XSKMAP 重构，CAND#21）、`16b5eaff1377`（bpf_map refcnt atomic64，CAND#55）、`02b61fecb367`（xskmap flush_list，CAND#88）、`c4f231ea23f5`（move xskmap.c，CAND#287）、`f205a28512dc`（map_meta_equal，CAND#451）、`15ac8565f864`（map_btf name/id，CAND#327）、`46267cf41cbd`/`e75f065f9c6d` 等 BPF link 基础设施（CAND#156/#398）为 W2 XDP link（550–555）提供 bpf_link 支撑。
- 这些候选不需要在 `optional-af-xdp-*` 中重复；若它们尚未应用，按原 W1/W2 候选流应用即可。

### 3.5 主要新增块之间的依赖链

- **XDP 查询/attach 链（W1）**：`15fa1c4a`（prog_flags）→ `a1c2f396`（xdp_attachment helper）→ `40f64c85`（__dev_xdp_query）→ `68e25294`（teardown，使用 prog_flags）→ `54b7782e`（去掉 prog_attached）→ `b2e02285`（per-mode attrs）→ `babc2c1f`（同时 driver/hw，改 `__dev_xdp_query` 签名）。`b011465d` 独立于该链（generic rxq），不阻塞上述提交。
- **XDP teardown/query 与 W2 XDP link**：`550 08f1de02`（CAND#389）依赖 `229a9fab` 的 `expected_fd` 签名、`XDP_FLAGS_REPLACE`、`b2e02285` 的 per-mode attrs 和 `babc2c1f`/`54b7782e` 的查询接口；`552 55daf22d` 之后依赖 `550`；`553 6006ad01` 依赖 BPF link 核心候选；源序 551 的 `cfffabe2` 是 546 `1867543a` 的后续修复（orphaned device-bound prog，避免 dev_change_xdp_fd 误判），应与 544–549 一起插入。
- **frame_sz 链（W2）**：`382 f1d1c731` 与 `386 15738627` 先于 `383 4c7ef1cd`（CAND#276）、`384 7199e35d`（CAND#277）、`385 16f10978`（CAND#278）、`387 a45b091c`（CAND#279）；`506 3cdde4ca` 先于 W2 `005a2d59`（CAND#361），`507 5b529627` 依赖 `425 6fd39b09`（CAND#303）与 frame_sz。
- **AF_XDP 核心链（W1）**：`286→287→288→289→290`；`1169 d10ee6a0`（AF_XDP family）→ `1170–1207`（Tx/统计/零拷贝/修正）→ `1208`（CAND#740 XDP_SETUP_XSK_UMEM）→ `1215–1231`；`1263→1264` 是 page_pool dma 辅助链（独立、可选）；`1338–1343` 依赖前述 xsk 核心；`1342 095045f6` 是 W2 `a8c0aefb` sock_diag 的前置。
- **W2 驱动/核心链**：`93ce2310`（virtio_net）依赖既有 virtio_net XDP 状态；`803 d4e4cbfb`/`804 f380f523` 依赖 W2 `58179434`（CAND#114）和 `9d49308f`（CAND#115）清理 `ndo_xdp_flush` 使用；`805 3b28ce08` 是 AF_XDP 可编译门（见 3.3），并依赖 W1 xsk 核心。**cpumap RCU QS 链（W1）**：CAND#848 `583c0ece`（bpf: report RCU QS in cpumap kthread）依赖 `9127d94e0d00` 的 `rcu_softirq_qs_periodic` 宏；该宏不是 BPF 候选，必须作为通用前置插入。

## 4. 建议插入顺序

### 4.1 必须放在 W1 第 231 个候选（c5fb75ee）之前

1. **`eccf940814c5`、`1e725c77f471`、`02ff66ec6868`、`aa274b9f216a`、`9cf5f955568e`**（源序 286–290，严格按此顺序）。这是恢复 #231 的直接前提。
2. **`b011465d8332`**（源序 192，源序本应在 CAND#150 与 #151 之间）：**必须回填**，因为原候选 #233 `60e85ad8` 和 #235 `5175d8b7` 的代码/context 依赖它引入的 `netif_get_rxqueue()`/`netdev_rx_queue.xdp_rxq`。五个 net/xdp 核心提交本身不依赖它；建议在继续 #231 前单独 cherry-pick，并检查 `net/core/dev.c`/`include/linux/netdevice.h` 冲突。

### 4.2 W1 余下新增块（按源序插入现有候选流）

| 源序范围 | 新增块 | 插入位置 | 备注 |
| --- | --- | --- | --- |
| 286–290 | 五个 net/xdp 核心（上述） | CAND#230 后 / CAND#231 前 | 必须 |
| 799–800 | `15fa1c4a`、`a1c2f396` | CAND#389 后 / CAND#390 前 | prog_flags / xdp_attachment |
| 855 | `b5f74e3d` | CAND#443 后 / CAND#444 前 | xdp_scrub_frame，CAND#444 依赖 |
| 1169–1194 | `d10ee6a0` … `920bee95`（26 个，含 `eaa94bcf` 示例） | CAND#736 后 / CAND#739 前（跳过 #737/#738） | AF_XDP family + Tx/零拷贝；先 1169 |
| 1196–1207 | 12 个 xsk 修正（`fec78de4`…`efeba9ed`） | CAND#739 后 / CAND#740 前 | AF_XDP core |
| 1209–1231 | 23 个 XDP attach + xsk 修正（`40f64c85`…`74fe64fe`） | CAND#740 后 / CAND#741 前 | 含 1209–1214 XDP attach、1215–1231 xsk |
| 1263–1264 | `9e1d4588`、`338adf1f` | CAND#745 后 / CAND#747 前（CAND#746 是 SPDX rule 451，跳过） | 通用 mm + page_pool 辅助（可选成对） |
| 1338–1343 | `9ac79521`…`b37fd9b2`（6 个） | CAND#779 后 / CAND#780 前 | AF_XDP 核心/驱动暴露/per-netns |
| 1413 | `9127d94e` | CAND#847 后 / CAND#848 前 | 必需通用 RCU helper；CAND#848 `583c0ece` 依赖 |

> 注：1169–1194 块实际包含 `d10ee6a0`、`44f42d29`、`721913c2`、`22505a2c`、`31a8b0af`、`e027bf0f`、`53eba021`、`2d81b968`、`7fa04cc1`、`414fbe87`、`02892f54`、`5153e220`、`b2338959`、`f4794ae7`、`cbec2ee4`、`a5e4f900`、`a24d722e`、`4e378b94`、`eaa94bcf`、`2e5982a3`、`40921d6d`、`c5bf1ff4`、`9927eabb`、`03a1db27`、`ed540051`、`920bee95`（源序连续，其中 33ce9195 是 CAND#739，位于 1195）。实际应用时按源序逐个 cherry-pick 即可。

### 4.3 W2 新增块

| 源序 | 新提交 | 插入位置 | 说明 |
| --- | --- | --- | --- |
| 112 | `93ce2310` | CAND#55 后 / CAND#56 前 | virtio_net 修复 |
| 382 | `f1d1c731` | CAND#275 后 / CAND#276 前 | frame_sz，先于 383+ |
| 386 | `15738627` | CAND#278 后 / CAND#279 前 | xdp_buff frame_sz，先于 384/385/387 |
| 396 | `a8c0aefb` | CAND#286 后 / CAND#287 前 | xsk sock_diag；依赖 1342 |
| 413 | `a16a7e3b` | CAND#298 后 / CAND#299 前 | device-bound 程序限制 |
| 506–507 | `3cdde4ca`、`5b529627` | CAND#360 后 / CAND#361 前 | xdp_convert_frame_to_buff；#361 依赖 |
| 544–549 | `f1d5f514`、`67382d52`、`1867543a`、`229a9fab`、`48cf9734`（源序 547 是 `5c7494b1`，非本范围、不在 w2-candidates） | CAND#388 后 / CAND#389 前 | XDP attach 前置；**229a9fab 建议丢弃 netlink.h hunk** |
| 551 | `cfffabe2` | CAND#389 后 / CAND#390 前 | XDP attach 修复：orphaned device-bound prog；依赖 546/550 |
| 803–805 | `d4e4cbfb`、`f380f523`、`3b28ce08` | CAND#539 后 / CAND#540 前 | ixgbe/ndo_xdp_flush 清理 + xsk wakeup；805 是启用 CONFIG_XDP_SOCKETS 的编译门 |

> 注：W2 源序 547 是 `5c7494b1f436`（netlink: make validation_data const），它不在 w2-candidates，也不是 AF_XDP/XDP 必需；只有保留 229a9fab 的 netlink.h hunk 时才需要它（见 3.2）。实际按源序插入 `f1d5f514`(544)、`67382d52`(545)、`1867543a`(546)、`229a9fab`(548)、`48cf9734`(549)。

## 5. 新增候选详表（W1 79 个、W2 16 个）

### 5.1 W1 新增候选（按源 first-parent 顺序）
| 源序 | 完整 hash | 组 | 作者 | 建议插入位置 | 说明/依赖 |
| --- | --- | --- | --- | --- | --- |
| 192 | `b011465d8332b228e8ecc0d2b6e3268f21a1f6a6` | XDP core API | Jesper Dangaard Brouer | CAND#150 后 / CAND#151 前（源序已越过，乱序回填） | XDP 核心；generic XDP 的 xdp_rxq_info 支持，引入 netif_get_rxqueue()/netdev_rx_queue.xdp_rxq。**必需回填**：原候选 #233 60e85ad8 与 #235 5175d8b7 的 context/代码依赖这些符号（五个 net/xdp 核心提交本身不依赖）。源序在已应用 CAND#150 后、#151 前，现已越过 #151-#230；应用时注意 net/core/dev.c、include/linux/netdevice.h 与后续已应用 XDP 改动的上下文漂移。 |
| 286 | `eccf940814c57772b4be3164503d2e527d7b2191` | AF_XDP core | Björn Töpel | CAND#230 后 / CAND#231 前 | AF_XDP 核心起点；新建 include/net/xdp_sock.h、include/uapi/linux/if_xdp.h、net/xdp/*、net/Makefile、net/xdp/Makefile。引用 PF_XDP/SOL_XDP（由源序 1169 d10ee6a0 才定义）；CONFIG_XDP_SOCKETS 必须保持 n。 |
| 287 | `1e725c77f47158bd6e73c71cb16575116089774e` | AF_XDP core | Magnus Karlsson | CAND#230 后 / CAND#231 前 | 依赖 286 eccf9408；新增 xsk_queue.c/h 与 fill queue。 |
| 288 | `02ff66ec686888524b24bed44086e1f4eb7399f3` | AF_XDP core | Björn Töpel | CAND#230 后 / CAND#231 前 | 依赖 287 1e725c77；Rx 队列/mmap。 |
| 289 | `aa274b9f216a2aa85ebd513e0048744542bdaaba` | AF_XDP core | Magnus Karlsson | CAND#230 后 / CAND#231 前 | 依赖 288 02ff66ec；bind；引用 AF_XDP/PF_XDP（需 d10ee6a0；config 保持 n）。 |
| 290 | `9cf5f955568e206433f3d607e85fa23abc97420b` | AF_XDP core | Björn Töpel | CAND#230 后 / CAND#231 前 | 依赖 289 aa274b9f；修改 net/core/xdp.c/include/net/xdp.h，导出 xsk_rcv/xsk_flush/xsk_generic_rcv。要求已应用 xdp_rxq_info、xdp_frame、page_pool、xdp allocator 相关提交（ea3c170c/5982012c/e39e494c/d24bb47c/62ad9d55/c77b9577 均已应用）；导出函数被 CAND#231 c5fb75ee 及 CAND#232/235 使用。 |
| 799 | `15fa1c4ab934b63bdbbf5043869339605e01ab7d` | XDP core API | Jakub Kicinski | CAND#389 后 / CAND#390 前 | XDP 核心/驱动查询接口；增加 netdev_bpf.prog_flags（注意源实现 nfp 写的是 xdp->flags，而结构新增成员是 prog_flags；xdp->flags 是 union 首字段，与 prog_attached/prog_id 重叠，是源分支自带问题）。后续 800/68e25294/54b7782e 依赖。 |
| 800 | `a1c2f396ab115c23bd8fd5f866b71c8f037baa77` | XDP core API | Jakub Kicinski | CAND#389 后 / CAND#390 前 | XDP 核心；基于 799 的 prog_flags 引入 xdp_attachment_info/query/flags_ok/setup；本树未发现调用者（驱动侧未回移），功能上是 API 完整性提交。 |
| 855 | `b5f74e3d7d61959b145c368201fdc8f09f4f6a2d` | XDP core API | Toshiaki Makita | CAND#443 后 / CAND#444 前 | XDP 核心；xdp_scrub_frame 被 CAND#444 058d52a8 使用（源序 856），必须在其前插入。 |
| 1169 | `d10ee6a07dc37ed98373ddf10358fff44f473407` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP family/skeleton；加 AF_XDP/PF_XDP/SOL_XDP、net/xdp/Kconfig、net/core/sock.c、security/selinux 的 xdp_socket 类；依赖 286-290 文件。应用后 PF_XDP 才存在；但 CONFIG_XDP_SOCKETS=y 仍需等 W2 3b28ce08（见风险）。可能与 W2 SELinux/LSM 候选冲突，需保留 xdp_socket 类。 |
| 1170 | `44f42d29a258ae77148fe1fec2efb2326fb48232` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | 依赖 1169 d10ee6a0；umem completion queue/mmap。 |
| 1171 | `721913c217d95f28814bdbe66619c6a5266088c6` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | 依赖前述 xsk；Tx queue setup/mmap。 |
| 1172 | `22505a2c80286555707cd957e391e4ff0b18a1b3` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | 依赖 721913c2；xsk Tx。 |
| 1173 | `31a8b0afea2f2f06cfb1980b822736a266698420` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | 依赖 22505a2c；statistics。 |
| 1174 | `e027bf0fc71b904b2ee3e16136769c172ffb98e6` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | xsk 64 位除法修正。 |
| 1175 | `53eba021b598be4f35609c99735b54916518aa4e` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1176 | `2d81b968207c7dc76b73a40437fef53166114063` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1177 | `7fa04cc1d05e588b4caa1114cfc0a2230e633080` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1178 | `414fbe8704dbdd605a5d7293c9d72c2968364d08` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1179 | `02892f54b2a923be517cd3134f76eba987adbdf1` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1180 | `5153e22026c7685a80e4cf8b7c56e7f515f6e751` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1181 | `b2338959512ef5c6f6bc57cb8bb002bcc552dc4b` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1182 | `f4794ae7414b1deccd31fcbdd2a74bf4b0833654` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1183 | `cbec2ee4bf7a1da18acd33b62d2f31d064fe7c64` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1184 | `a5e4f9004216f3185f4df80ffebe37d3b30196ea` | XDP core API | Jesper Dangaard Brouer | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | XDP 核心；删除无调用者的 XDP_XMIT_FLAGS_NONE，低风险。 |
| 1185 | `a24d722efc99926d303755f04839935af6e08cb2` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1186 | `4e378b940f6c41c324d9fc8a92a849090c45adcc` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1187 | `eaa94bcf5d13ea150305480fc2490dd91b474409` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 示例/文档（samples/bpf、Documentation/networking/af_xdp.rst）；对内核编译非必需，源原筛选曾按 samples/Documentation 排除；按“尽量完整”纳入，可按需跳过。 |
| 1188 | `2e5982a3fbacdc24fe2ae0a3f0e410beaab30f37` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1189 | `40921d6d26a895d37974b3cb53d7815ec316f47c` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1190 | `c5bf1ff487a7a02b254a66224576a2bc5a5768fc` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1191 | `9927eabbf17ec0fdabcb5912f4a0c78b9e2e7b82` | XDP core API | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | XDP 核心；新增 MEM_TYPE_ZERO_COPY，供后续 xsk Rx/Tx 零拷贝使用；依赖已应用 page_pool/xdp allocator 状态。 |
| 1192 | `03a1db273987a15164a849dff042997fdebd8e01` | AF_XDP core | Björn Töpel | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1193 | `ed540051628961bab58109dce685eef4b8edc4a2` | AF_XDP core | Magnus Karlsson | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1194 | `920bee957e577437c7020f1ec5c23f4bb003f3ef` | AF_XDP core | Geert Uytterhoeven | CAND#736 后 / CAND#739 前（跳过 CAND#737/#738） | xsk 32 位 mmap 修正。 |
| 1196 | `fec78de442c92a71d2fc3690fe9bc9730500804b` | AF_XDP core | Björn Töpel | CAND#739 后 / CAND#740 前 | xsk 内存分配告警修正。 |
| 1197 | `76f5cce4d505520d95c6fc15ce8971e4d93702c9` | AF_XDP core | Björn Töpel | CAND#739 后 / CAND#740 前 | xsk XDP_SKB 队列检查修正。 |
| 1198 | `d4e8f0d358cbb1b57e070922d59208a36f6454b7` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1199 | `70d408d6fa65c8b22ccfab26fb434b14b6ef6ab2` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1200 | `4cb17a7611822a8e5fe12ed7c410ea5207001ce8` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1201 | `056b22733b38028e03ea811649e333cad6e15caa` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1202 | `792d9006bed7e5b7b4b309916ab0b2da79d2056f` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1203 | `196037d2e689384d4751fc2dddb402242e865a92` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1204 | `ed951bc1d5f587130fa1cbf7cfc1ed927383f895` | AF_XDP core | Magnus Karlsson | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1205 | `a9155af56a45f964efc9d0a0e7294cf0ae5a9d2a` | AF_XDP core | Björn Töpel | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1206 | `ba94f24777f72d49666a1cc621cfb8e72768473b` | AF_XDP core | Jakub Kicinski | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1207 | `efeba9ed0ec475c8216c7f849e7634654cc9a21b` | AF_XDP core | Jakub Kicinski | CAND#739 后 / CAND#740 前 | AF_XDP 核心；依赖此前 xsk 提交（源序），无额外非 XDP 前置。 |
| 1209 | `40f64c85b0680ba2195a84d411c82477fdf84f01` | XDP core API | Jakub Kicinski | CAND#740 后 / CAND#741 前 | XDP 核心；把 __dev_xdp_attached 改为 __dev_xdp_query 输出参数；依赖已应用 XDP attach 状态，后续 68e25294/54b7782e/babc2c1f 及 W2 550+ 依赖。 |
| 1210 | `0bcf9e122425bd12a9023db11db6cc1d7030d89e` | XDP core API | Davidlohr Bueso | CAND#740 后 / CAND#741 前 | XDP 核心；generic_xdp_needed 改用 DEFINE_STATIC_KEY_FALSE；非必需，低风险。 |
| 1211 | `68e252942c9c31320aee90bab750b0a3af3de917` | XDP core API | Jakub Kicinski | CAND#740 后 / CAND#741 前 | XDP 核心；设备注销时由栈负责 XDP teardown，driver 去掉 bpf_prog_put；依赖 1209 和 799 的 prog_flags；后续 1212/1214 与 W2 550+ 依赖。 |
| 1212 | `54b7782e5ff78fbe415a0d7284691572c5f46fcf` | XDP core API | Jakub Kicinski | CAND#740 后 / CAND#741 前 | XDP 核心；驱动不再上报 prog_attached，删除 netdev_bpf 该字段；依赖 1211；W2 XDP link 重构依赖。 |
| 1213 | `b2e0228567b4eae627781904442c7195214ec184` | XDP core API | Jakub Kicinski | CAND#740 后 / CAND#741 前 | XDP 核心；新增 IFLA_XDP_DRV/SKB/HW_PROG_ID；被 W2 229a9fab/550 系列依赖。 |
| 1214 | `babc2c1f80ef477ca485acc293640465b3590e3f` | XDP core API | Jakub Kicinski | CAND#740 后 / CAND#741 前 | XDP 核心；支持 driver 与 hw XDP 同时附着；改变 __dev_xdp_query 签名；后续 1215+ 与 W2 依赖。 |
| 1215 | `b35444d81e1b05de0611747544db4d88467b4af9` | AF_XDP core | Jakub Kicinski | CAND#740 后 / CAND#741 前 | xsk；禁止 stack 层替换 umem；依赖 1208 CAND#740 XDP_SETUP_XSK_UMEM 命令。 |
| 1216 | `f6a43e8a143d417550cdeb412090bafe6e44b793` | AF_XDP core | Prashant Bhole | CAND#740 后 / CAND#741 前 | xsk umem_assign_dev 返回值修正。 |
| 1217 | `b3d730c134fd87556342b7cb9414f0f2df14fa84` | AF_XDP core | Björn Töpel | CAND#740 后 / CAND#741 前 | xsk umem 清理泄漏修正。 |
| 1218 | `7cd4ca21087545b7a22a5623426d240f7c23c3d7` | AF_XDP core | Nathan Chancellor | CAND#740 后 / CAND#741 前 | xskq_produce_flush_desc 赋值修正。 |
| 1219 | `b9279de67f2d59ed66b3cb1b02788e5a4a7053f4` | AF_XDP core | Ivan Khoronzhuk | CAND#740 后 / CAND#741 前 | xdp umem unpin 错误路径修正。 |
| 1220 | `dfd7181b084d82a5a26d1c433a3986675833983d` | AF_XDP core | Björn Töpel | CAND#740 后 / CAND#741 前 | AF_XDP socket teardown 顺序修正。 |
| 1221 | `600b712e7c42d7b8238f759a90e562e3047f4964` | AF_XDP core | Magnus Karlsson | CAND#740 后 / CAND#741 前 | xsk mmap smp_rmb。 |
| 1222 | `c998fab37145188202cd985b7191a10a7005ac12` | AF_XDP core | Ilya Maximets | CAND#740 后 / CAND#741 前 | xsk cq entry leak 修正。 |
| 1223 | `32a2ff6452c8a281c969386172e697039eb14ad1` | AF_XDP core | Björn Töpel | CAND#740 后 / CAND#741 前 | xsk queue store-tearing 修正。 |
| 1224 | `59216de3fa1a89168449e915d96ef4e907ab2b13` | AF_XDP core | Björn Töpel | CAND#740 后 / CAND#741 前 | xsk umem store-tearing 修正。 |
| 1225 | `7c8cecfa7d8c52c85a942f7ee9aa962f0f204d6c` | AF_XDP core | Magnus Karlsson | CAND#740 后 / CAND#741 前 | xsk Rx-only 注册修正。 |
| 1226 | `527397bf7d92d7f32239fd85dbe029ed35be2e6a` | AF_XDP core | Magnus Karlsson | CAND#740 后 / CAND#741 前 | xsk headroom 校验。 |
| 1227 | `634d748063bbe7345507565a2ad4904cb847056d` | AF_XDP core | Björn Töpel | CAND#740 后 / CAND#741 前 | xsk u64 除法溢出校验。 |
| 1228 | `88a04b935cd3d778e87049bc3d4ff1d6b6041147` | AF_XDP core | Li RongQing | CAND#740 后 / CAND#741 前 | xsk_generic_xmit errno 修正。 |
| 1229 | `68e3724f6158950d99efc9515f1536f695ca75e7` | AF_XDP core | Luc Van Oostenryck | CAND#740 后 / CAND#741 前 | xsk_poll 返回类型修正。 |
| 1230 | `983cb5ce78f2536d7ef08e2ef93e82fd703e8588` | AF_XDP core | Magnus Karlsson | CAND#740 后 / CAND#741 前 | xsk ring 空/满判断简化。 |
| 1231 | `74fe64fe5fa76627a006842e03fb92756ccb43b1` | AF_XDP core | Eric Dumazet | CAND#740 后 / CAND#741 前 | xsk 用户输入校验（2024 修正）。 |
| 1263 | `9e1d458898a556b5c25fd8b642bf2132bd2f42b2` | 必需通用依赖 | Jesper Dangaard Brouer | CAND#745 后 / CAND#747 前（跳过 CAND#746） | 必需通用依赖（mm）；为 1264 338adf1f 提供 page->dma_addr。仅当同时纳入 338adf1f 时必需；二者对 AF_XDP/XSKMAP 编译均非必需。 |
| 1264 | `338adf1fc28db1bcd2c673026ce4016f5b2be439` | XDP core API | Ilias Apalodimas | CAND#745 后 / CAND#747 前（跳过 CAND#746） | XDP/page_pool 核心 API；page_pool_get_dma_addr；本树无调用者（无驱动使用），非 AF_XDP 编译必需；需与 9e1d4588 成对。 |
| 1338 | `9ac79521a6dd5e55b461a4f9dbbb06167b6cbee1` | AF_XDP core | Björn Töpel | CAND#779 后 / CAND#780 前 | xsk 向驱动暴露 xdp_umem_get_{data,dma}；AF_XDP 核心/驱动接口。 |
| 1339 | `23e026432555ca70d6c78ccfdb5f01e30853f16d` | AF_XDP core | Jakub Kicinski | CAND#779 后 / CAND#780 前 | xsk fill queue 复用队列。 |
| 1340 | `140a6f2ec226c765f5817f0cd32e2f6ed75c6dc5` | AF_XDP core | Magnus Karlsson | CAND#779 后 / CAND#780 前 | xsk copy/zero-copy 同队列冲突修正；引用 ndo_xsk_async_xmit（W1 源树未定义该 netdevice_ops 成员，见风险）。 |
| 1341 | `a26c294af2d1ab3f4e675bf90e9e5ae524607639` | AF_XDP core | Ilya Maximets | CAND#779 后 / CAND#780 前 | xdp_umem 清理空设备指针。 |
| 1342 | `095045f67f4c5c39e154757c8245ab0e9785955c` | AF_XDP core | Björn Töpel | CAND#779 后 / CAND#780 前 | xsk per-netns list；新增 netns/xdp.h 与 net->xdp；被 W2 a8c0aefb sock_diag 依赖。 |
| 1343 | `b37fd9b208702bc42e70f7b924263b3e0645948e` | AF_XDP core | Ilya Maximets | CAND#779 后 / CAND#780 前 | xsk/设备注销 hang 修正；注册 netdevice notifier。 |
| 1413 | `9127d94e0d009da28a6a83be193e442acc7a74c8` | 必需通用依赖 | Yan Zhai | CAND#847 后 / CAND#848 前 | 必需通用依赖（RCU）；新增 rcu_softirq_qs_periodic 宏，供 W1 CAND#848 583c0ece（cpumap kthread 报告 RCU QS）使用；当前树已有 rcu_softirq_qs。源序 1413，插在 CAND#847 后、CAND#848 前。 |

### 5.2 W2 新增候选（按源 first-parent 顺序）
| 源序 | 完整 hash | 组 | 作者 | 建议插入位置 | 说明/依赖 |
| --- | --- | --- | --- | --- | --- |
| 112 | `93ce2310c883b6dca47846605bb4ee9b280b4bc5` | XDP 驱动 | Toshiaki Makita | CAND#55 后 / CAND#56 前 | XDP 驱动；virtio_net 修复（XDP 关闭时不再处理重定向帧）；依赖既有 virtio_net XDP 状态；插在 CAND#55/#56 之间。 |
| 382 | `f1d1c731356f65b2c64d4277c753ddcedbd22244` | XDP core API | Jesper Dangaard Brouer | CAND#275 后 / CAND#276 前 | XDP 核心；xdp_frame 增加 frame_sz；后续 W2 383-387 依赖。 |
| 386 | `15738627c6a6f0c06f009f5eb55ed3e64198d295` | XDP core API | Jesper Dangaard Brouer | CAND#278 后 / CAND#279 前 | XDP 核心；xdp_buff 增加 frame_sz；后续 W2 383-387/506 依赖。 |
| 396 | `a8c0aefbcec5a0f9971e03fd6c56191d7bf0e97d` | AF_XDP core | Björn Töpel | CAND#286 后 / CAND#287 前 | AF_XDP core；sock_diag 查询接口；依赖 W1 1342 095045f6 的 per-netns list 和 xsk core；需 CONFIG_XDP_SOCKETS_DIAG。 |
| 413 | `a16a7e3b6996bb3fc9b0f5503581047772968ba0` | XDP core API | Jakub Kicinski | CAND#298 后 / CAND#299 前 | XDP 核心；driver mode 下禁止 device-bound 程序；W2 XDP attach 依赖。 |
| 506 | `3cdde4ca31e30eee7700badd7b226ab55429e929` | XDP core API | Lorenzo Bianconi | CAND#360 后 / CAND#361 前 | XDP 核心；xdp_convert_frame_to_buff；被 W2 CAND#361 005a2d59 使用。 |
| 507 | `5b5296273bce64f8fa195d1766faf89df91d3cd9` | XDP core API | David Ahern | CAND#360 后 / CAND#361 前 | XDP 核心；xdp_convert_buff_to_frame 重构；依赖 W2 CAND#303 425 与 frame_sz。 |
| 544 | `f1d5f514b14360d2dfc76c704aa0e2a9c16be02d` | XDP core API | Maciej Fijalkowski | CAND#388 后 / CAND#389 前 | XDP 核心 attach；extack 错误信息；为 W2 550+ XDP link 铺垫。 |
| 545 | `67382d52941c27a0520b706d1e1916c4c5245bad` | XDP core API | Jakub Kicinski | CAND#388 后 / CAND#389 前 | XDP 核心 attach；允许 generic 与 driver XDP 共存；与 1214 babc2c1f 协同。 |
| 546 | `1867543a0820d18d5b4512e91388738cf40fddb1` | XDP core API | Maxim Mikityanskiy | CAND#388 后 / CAND#389 前 | XDP 核心 attach；无变化时不调用 XDP_SETUP_PROG。 |
| 548 | `229a9fabec8288a9357b1919f2a761326152df18` | XDP core API | Toke Høiland-Jørgensen | CAND#388 后 / CAND#389 前 | XDP 核心 attach；新增 IFLA_XDP_EXPECTED_FD/XDP_FLAGS_REPLACE 与 dev_change_xdp_fd(expected_fd)；W2 550+ 依赖该签名。注意：其 include/net/netlink.h 的 nla_policy 布局扩展（validation_type/strict_start_type）当前 lib/nlattr.c 不支持、纯 XDP 不需要，建议 cherry-pick 时丢弃该 hunk 及 ifla_xdp_policy 的 strict_start_type 行。 |
| 549 | `48cf9734f33b32c76042b0cc4e775cb3a2c24c21` | XDP core API | David Ahern | CAND#388 后 / CAND#389 前 | XDP 核心；fd<0 时重置 prog；配合 548。 |
| 551 | `cfffabe2f6d8c7abaf3071b6ed6ee870e720811d` | XDP core API | Jakub Kicinski | CAND#389 后 / CAND#390 前 | XDP 核心 attach 修复（源序 551）；修复 W2 546 1867543a 之后 orphaned device-bound prog 的 id==0 被误当“无程序”，避免 dev_change_xdp_fd 误返回成功；依赖 546/550，插在 CAND#389 后、CAND#390 前。 |
| 803 | `d4e4cbfb78380f3d6c107a029c2d88a3149d2064` | XDP 驱动 | Jesper Dangaard Brouer | CAND#539 后 / CAND#540 前 | XDP 驱动；ixgbe 去掉 ndo_xdp_flush；依赖 W2 CAND#115 9d49308f 已清理 filter.c 调用。 |
| 804 | `f380f523c99a67d59174e82ce20266e978720812` | XDP core API | Jesper Dangaard Brouer | CAND#539 后 / CAND#540 前 | XDP 核心；删除 net_device_ops.ndo_xdp_flush；依赖 803 与 CAND#115；当前树仅 ixgbe 与 net/core/filter.c 使用。 |
| 805 | `3b28ce0839b0c7180e43c6ad6b366b96f75cdfec` | AF_XDP core | Magnus Karlsson | CAND#539 后 / CAND#540 前 | AF_XDP core；ndo_xsk_wakeup 替换 ndo_xsk_async_xmit；本提交使 CONFIG_XDP_SOCKETS=y 具备可编译条件（W1 源树缺 ndo_xsk_async_xmit 定义）。应在启用 CONFIG_XDP_SOCKETS 之前应用。 |

## 6. 范围内全量候选（APPLIED / CAND# / NEW）

> 全量清单只包含本报告定义的 AF_XDP/XSKMAP + XDP 核心/驱动范围；原 BPF 核心候选（map-in-map、bpf_link、map memory 等）不重复列出，见 3.4。源序为 W1/W2 的 first-parent 非 merge 序号。

### 6.1 W1 全量（176 个）
| 源序 | 完整 hash | 组 | 状态 | 作者 | 主题 |
| --- | --- | --- | --- | --- | --- |
| 60 | `8e82f81104a6bbefb6b0f73d58cb67d82dfd8f5c` | XDP core API | APPLIED/CAND#22 | Jesper Dangaard Brouer | BACKPORT: bpf: introduce new bpf cpu map type BPF_MAP_TYPE_CPUMAP |
| 61 | `4b17cb3ffbc6f4e4f5c036e7349acbe10af4ed57` | XDP core API | APPLIED/CAND#23 | Jesper Dangaard Brouer | BACKPORT: bpf: XDP_REDIRECT enable use of cpumap |
| 62 | `98a4f8bc51700c8dc8bdd8c47fe4329b73e256e6` | XDP core API | APPLIED/CAND#24 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap xdp_buff to skb conversion and allocation |
| 63 | `a4295d53210ae35a47f6b830221f273deaa132d3` | XDP core API | APPLIED/CAND#25 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap add tracepoints |
| 70 | `d12d201cc4424b747438fce60c208035536a7b7c` | XDP core API | APPLIED/CAND#32 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap fix potential lost wake-up problem |
| 73 | `f1645821d1cc829c94865e1eaa2ef3b8a5b93dd6` | XDP core API | APPLIED/CAND#35 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap micro-optimization in cpu_map_enqueue |
| 78 | `c5d512942c3a69269a9610fe59c315c3f2a07e26` | XDP core API | APPLIED/CAND#40 | Jakub Kicinski | BACKPORT: net: bpf: rename ndo_xdp to ndo_bpf |
| 81 | `4959f6f6aac47ae0f2f729edbc9fa582f18ee797` | XDP core API | APPLIED/CAND#43 | Jakub Kicinski | UPSTREAM: xdp: allow attaching programs loaded for specific device |
| 90 | `12bf62c7f1a5e580eeaf979a0d1f8d230bbe45dc` | XDP core API | APPLIED/CAND#52 | Jakub Kicinski | UPSTREAM: bpf: offload: limit offload to cls_bpf and xdp programs only |
| 126 | `2fff4e9732e8fff486f0549f074df78d69157f73` | XDP core API | APPLIED/CAND#88 | Xiongwei Song | UPSTREAM: bpf: make function xdp_do_generic_redirect_map() static |
| 142 | `ea3c170ccadec9589930772c8e44acd12cd05780` | XDP core API | APPLIED/CAND#104 | Jesper Dangaard Brouer | UPSTREAM: xdp: base API for new XDP rx-queue info concept |
| 143 | `79d7a0ff4f223a55acf729f03331605d857c148c` | XDP core API | APPLIED/CAND#105 | Jesper Dangaard Brouer | UPSTREAM: bpf: finally expose xdp_rxq_info to XDP bpf-programs |
| 148 | `6169b3456abd9d272dc036d452cc0c68cbd615db` | XDP core API | APPLIED/CAND#110 | Jesper Dangaard Brouer | UPSTREAM: bpf: simplify xdp_convert_ctx_access for xdp_rxq_info |
| 157 | `c4481d13087970f789c5f3f995008e50c5c648b7` | XDP core API | APPLIED/CAND#119 | Wei Yongjun | UPSTREAM: bpf: cpumap: make some functions static |
| 169 | `89e84ff0bf9fbf06d64b0998737c09b21b5ea789` | XDP core API | APPLIED/CAND#130 | Daniel Borkmann | UPSTREAM: bpf: add csum_diff helper to xdp as well |
| 171 | `ce33475ae7669ab8ceef9f544be4d6a01669e201` | XDP core API | APPLIED/CAND#132 | Daniel Borkmann | UPSTREAM: bpf: move event_output to const_size_or_zero for xdp/skb as well |
| 192 | `b011465d8332b228e8ecc0d2b6e3268f21a1f6a6` | XDP core API | NEW | Jesper Dangaard Brouer | BACKPORT: xdp: generic XDP handling of xdp_rxq_info |
| 193 | `399e04ed61f62ca015a8366dd92d04c5bdd296a1` | XDP core API | APPLIED/CAND#151 | Daniel Borkmann | BACKPORT: bpf: fix null pointer deref in bpf_prog_test_run_xdp |
| 197 | `40ca89468961bdea0c9f6b714c28d4eaa4452b5e` | XDP core API | APPLIED/CAND#155 | Jason Wang | UPSTREAM: bpf: cpumap: use GFP_KERNEL instead of GFP_ATOMIC in __cpu_map_entry_alloc() |
| 236 | `5982012c2b0e663647a7472e42b2d8cabd7dda85` | XDP 驱动 | APPLIED | Jesper Dangaard Brouer | UPSTREAM: xdp/qede: setup xdp_rxq_info and intro xdp_rxq_info_is_reg |
| 237 | `f9cd8c25960f6e9fe194fdfe2c239a696cf534c2` | XDP core API | APPLIED/CAND#186 | Jesper Dangaard Brouer | UPSTREAM: xdp: introduce xdp_return_frame API and use in cpumap |
| 238 | `68b2bd3bb7af7337f1bd404484b766ae21fd7d82` | XDP core API | APPLIED/CAND#187 | Jesper Dangaard Brouer | UPSTREAM: net: avoid including xdp.h in filter.h |
| 239 | `30a1e5349b5dde22fb6bb0f5f633dce8014e2d96` | XDP core API | APPLIED/CAND#188 | Jesper Dangaard Brouer | UPSTREAM: xdp: move struct xdp_buff from filter.h to xdp.h |
| 240 | `e39e494ca4e739966bf38d4f5bd0dbad732e715e` | XDP core API | APPLIED | Jesper Dangaard Brouer | UPSTREAM: xdp: introduce a new xdp_frame type |
| 241 | `f98ed27e3d3b23bf33fe780d88a3f547624a39fc` | XDP core API | APPLIED/CAND#189 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap convert to use generic xdp_frame |
| 242 | `d24bb47c782e907700521d4780f7dca7d3a369ea` | XDP core API | APPLIED | Jesper Dangaard Brouer | BACKPORT: xdp: rhashtable with allocator ID to pointer mapping |
| 243 | `62ad9d552acffc3a58ef3702a9dc10ec5dfd3160` | XDP core API | APPLIED | Jesper Dangaard Brouer | BACKPORT: page_pool: refurbish version of page_pool code |
| 244 | `c77b95770e87ff119dad1ab10568561286302ae9` | XDP core API | APPLIED | Jesper Dangaard Brouer | UPSTREAM: xdp: allow page_pool as an allocator type in xdp_return_frame |
| 245 | `1918bbb0ba5b8622eacd011dd6c88b553e392c77` | XDP core API | APPLIED/CAND#190 | Jesper Dangaard Brouer | BACKPORT: xdp: transition into using xdp_frame for return API |
| 246 | `70ebb1e0ee93caa12d3c927d6b11f60d93dccd63` | XDP core API | APPLIED/CAND#191 | Jesper Dangaard Brouer | BACKPORT: xdp: transition into using xdp_frame for ndo_xdp_xmit |
| 247 | `bf78215425e0ab72b717c75b2fbb581ca690df45` | XDP core API | APPLIED/CAND#192 | Jesper Dangaard Brouer | UPSTREAM: xdp: avoid leaking info stored in frame data on page reuse |
| 248 | `6154f77d73a2afd8cade2b5b04b5ab2c53927f24` | XDP core API | APPLIED/CAND#193 | Nikita V. Shirokov | BACKPORT: bpf: adding bpf_xdp_adjust_tail helper |
| 250 | `cf16b464060d4a21268c5ac72dc4a25d8296701f` | XDP core API | APPLIED/CAND#195 | Jesper Dangaard Brouer | UPSTREAM: bpf: reserve xdp_frame size in xdp headroom |
| 286 | `eccf940814c57772b4be3164503d2e527d7b2191` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add user memory registration support sockopt |
| 287 | `1e725c77f47158bd6e73c71cb16575116089774e` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: add umem fill queue support and mmap |
| 288 | `02ff66ec686888524b24bed44086e1f4eb7399f3` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add Rx queue setup and mmap support |
| 289 | `aa274b9f216a2aa85ebd513e0048744542bdaaba` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: add support for bind for Rx |
| 290 | `9cf5f955568e206433f3d607e85fa23abc97420b` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add Rx receive functions and poll support |
| 291 | `c5fb75ee797ce28d6d6d4feb3823a6f1e0962274` | AF_XDP core | CAND#231 | Björn Töpel | UPSTREAM: bpf: introduce new bpf AF_XDP map type BPF_MAP_TYPE_XSKMAP |
| 292 | `9941ba073d928b0d3c4e2ff07a01dbf71c104936` | AF_XDP core | CAND#232 | Björn Töpel | UPSTREAM: xsk: wire up XDP_DRV side of AF_XDP |
| 293 | `60e85ad807afa7e9a83dc5dfa5a6b584f12ea141` | XDP core API | CAND#233 | Nikita V. Shirokov | UPSTREAM: bpf: make generic xdp compatible w/ bpf_xdp_adjust_tail |
| 294 | `45d159072b25f3c9ec9dd648a8de69f53122dbae` | XDP core API | CAND#234 | Nikita V. Shirokov | UPSTREAM: bpf: fix xdp_generic for bpf_adjust_tail usecase |
| 295 | `5175d8b777bac885b1248502b54a2685879aed27` | AF_XDP core | CAND#235 | Björn Töpel | UPSTREAM: xsk: wire up XDP_SKB side of AF_XDP |
| 309 | `8f9fd7efb93bca13fad6ee81d1ee3c6e3cf2efd5` | AF_XDP core | CAND#249 | Daniel Borkmann | UPSTREAM: bpf, xskmap: fix crash in xsk_map_alloc error path handling |
| 313 | `789e877d1c1070e033025a8dab5d85aefda165e2` | XDP core API | CAND#253 | Jakub Kicinski | UPSTREAM: bpf: xdp: allow offloads to store into rx_queue_index |
| 480 | `88cf8f890c71aeb40ef8f7413fe199fff31831cf` | XDP core API | CAND#284 | Jesper Dangaard Brouer | BACKPORT: bpf: devmap introduce dev_map_enqueue |
| 481 | `d4670730a8a58b7cbbb2308c8655a0c21bae27a4` | XDP core API | CAND#285 | Jesper Dangaard Brouer | UPSTREAM: bpf: devmap prepare xdp frames for bulking |
| 482 | `c6242734053acd4d7b2314d1e64b2121681c8f46` | XDP core API | CAND#286 | Jesper Dangaard Brouer | UPSTREAM: xdp: add tracepoint for devmap like cpumap have |
| 483 | `5ef5079915cd45c0987314b1bc5ef1687b46d55f` | XDP core API | CAND#287 | Jesper Dangaard Brouer | UPSTREAM: xdp: introduce xdp_return_frame_rx_napi |
| 484 | `a691c9a5a6523351d68477aa01d35acf1789e47f` | XDP core API | CAND#288 | Jesper Dangaard Brouer | BACKPORT: xdp: change ndo_xdp_xmit API to support bulking |
| 485 | `41257c287998faade0eb0b3cbfffd6fd3e6c36ce` | XDP core API | CAND#289 | Jesper Dangaard Brouer | UPSTREAM: xdp/trace: extend tracepoint in devmap with an err |
| 699 | `7fbd66d2216f8c7c06286fb2e1fe30987ac79c4d` | XDP core API | CAND#301 | Colin Ian King | UPSTREAM: bpf: devmap: remove redundant assignment of dev = dev |
| 710 | `f1ec9002f8ad925c1d9ae0eb71a551b2678cce9f` | XDP core API | CAND#312 | Jesper Dangaard Brouer | BACKPORT: xdp: add flags argument to ndo_xdp_xmit API |
| 711 | `7244b0066ddb9273127d458e050e166715d2fd84` | XDP core API | CAND#313 | Jesper Dangaard Brouer | UPSTREAM: bpf/xdp: non-map redirect can avoid calling ndo_xdp_flush |
| 712 | `86e8a44df21154f2c5fa0c57dc61b41002d308be` | XDP core API | CAND#314 | Jesper Dangaard Brouer | UPSTREAM: bpf/xdp: devmap can avoid calling ndo_xdp_flush |
| 724 | `96510839e35daebbda18048ceda98f620f19de59` | XDP core API | CAND#324 | Toshiaki Makita | BACKPORT: xdp: Fix handling of devmap in generic XDP |
| 743 | `64192aeec7a3ddf7f9804f95011f43381fb00dd4` | XDP core API | CAND#341 | Toshiaki Makita | UPSTREAM: xdp: XDP_REDIRECT should check IFF_UP and MTU |
| 776 | `982fa231972406932b6c9a69d8c501370a5a7777` | XDP core API | CAND#373 | Jesper Dangaard Brouer | UPSTREAM: xdp: fix bug in cpumap teardown code path |
| 777 | `3266457aef39e9a7621f0d59d16f6b9d8e3b3f63` | XDP core API | CAND#374 | Jesper Dangaard Brouer | UPSTREAM: xdp: fix bug in devmap teardown code path |
| 799 | `15fa1c4ab934b63bdbbf5043869339605e01ab7d` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: net: xdp: report flags program was installed with on query |
| 800 | `a1c2f396ab115c23bd8fd5f866b71c8f037baa77` | XDP core API | NEW | Jakub Kicinski | BACKPORT: xdp: factor out common program/flags handling from drivers |
| 801 | `f334d50a767e6b8b583f38a9af4ebeed8b20b12f` | XDP core API | CAND#390 | Toshiaki Makita | UPSTREAM: xdp: Helpers for disabling napi_direct of xdp_return_frame |
| 802 | `02417dfec85490476fe0904ecbdd00129d602fab` | XDP core API | CAND#391 | Daniel Borkmann | UPSTREAM: bpf: fix redirect to map under tail calls |
| 822 | `793f862999dcd9b4f98f9450155038c4c72513a2` | AF_XDP core | CAND#411 | Björn Töpel | UPSTREAM: xsk: do not call synchronize_net() under RCU read lock |
| 847 | `752fcc3894c1a76e0d7bae50100ef1feb084e215` | XDP core API | CAND#436 | Toshiaki Makita | UPSTREAM: bpf, devmap: Fix premature entry free on destroying map |
| 848 | `b4c11bd12841376c848aa70efc9af3288d09b5f1` | XDP core API | CAND#437 | Toshiaki Makita | UPSTREAM: bpf, devmap: Add missing bulk queue free |
| 849 | `78434e285b26dae1c57cdb27279a089e9d1f2c48` | XDP core API | CAND#438 | Toshiaki Makita | UPSTREAM: bpf, devmap: Add missing RCU read lock on flush |
| 854 | `a9fb4d3d2085f43b74ac139203f3bae13a80441f` | XDP core API | CAND#443 | Jesper Dangaard Brouer | UPSTREAM: bpf/cpumap: make sure frame_size for build_skb is aligned if headroom isn't |
| 855 | `b5f74e3d7d61959b145c368201fdc8f09f4f6a2d` | XDP core API | NEW | Toshiaki Makita | UPSTREAM: xdp: Helper function to clear kernel pointers in xdp_frame |
| 856 | `058d52a8d0ce417e89914f7627d502b27186d24f` | XDP core API | CAND#444 | Jesper Dangaard Brouer | UPSTREAM: xdp: fix cpumap redirect SKB creation bug |
| 865 | `34a7458254fe03809092bbc8cca023a6fec1db5e` | XDP core API | CAND#453 | Li RongQing | UPSTREAM: bpf: Return -EBADRQC for invalid map type in __bpf_tx_xdp_map |
| 874 | `2ad5d9dc7f7b4ebd2947a4e031931a17a8244234` | XDP core API | CAND#462 | Toke Høiland-Jørgensen | UPSTREAM: cpumap: Avoid warning when CONFIG_DEBUG_PER_CPU_MAPS is enabled |
| 1067 | `76402c5e1cd92cbd0ff0e7c8f94468c16a247f8a` | XDP core API | CAND#642 | Nitin Hande | UPSTREAM: bpf: Extend the sk_lookup() helper to XDP hookpoint. |
| 1126 | `a6d79647d43f6923dc527460512f412d1b305434` | XDP core API | CAND#701 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap use ptr_ring_consume_batched |
| 1128 | `52c0ebaefe082438a3cdc34691847d6bd49e6d82` | XDP core API | CAND#702 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap do bulk allocation of SKBs |
| 1129 | `a64a0dbbb0bd87b0ae0389e987a1ddc224c96f9d` | XDP core API | CAND#703 | Jesper Dangaard Brouer | UPSTREAM: bpf: cpumap memory prefetchw optimizations for struct page |
| 1169 | `d10ee6a07dc37ed98373ddf10358fff44f473407` | AF_XDP core | NEW | Björn Töpel | BACKPORT: net: initial AF_XDP skeleton |
| 1170 | `44f42d29a258ae77148fe1fec2efb2326fb48232` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: add umem completion queue support and mmap |
| 1171 | `721913c217d95f28814bdbe66619c6a5266088c6` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: add Tx queue setup and mmap support |
| 1172 | `22505a2c80286555707cd957e391e4ff0b18a1b3` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: support for Tx |
| 1173 | `31a8b0afea2f2f06cfb1980b822736a266698420` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: statistics support |
| 1174 | `e027bf0fc71b904b2ee3e16136769c172ffb98e6` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: fix 64-bit division |
| 1175 | `53eba021b598be4f35609c99735b54916518aa4e` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: remove newline at end of file |
| 1176 | `2d81b968207c7dc76b73a40437fef53166114063` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: fixed some cases of unnecessary parentheses |
| 1177 | `7fa04cc1d05e588b4caa1114cfc0a2230e633080` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: proper '=' alignment |
| 1178 | `414fbe8704dbdd605a5d7293c9d72c2968364d08` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: remove rebind support |
| 1179 | `02892f54b2a923be517cd3134f76eba987adbdf1` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: proper queue id check at bind |
| 1180 | `5153e22026c7685a80e4cf8b7c56e7f515f6e751` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: remove explicit ring structure from uapi |
| 1181 | `b2338959512ef5c6f6bc57cb8bb002bcc552dc4b` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add missing write- and data-dependency barrier |
| 1182 | `f4794ae7414b1deccd31fcbdd2a74bf4b0833654` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: simplified umem setup |
| 1183 | `cbec2ee4bf7a1da18acd33b62d2f31d064fe7c64` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: convert atomic_t to refcount_t |
| 1184 | `a5e4f9004216f3185f4df80ffebe37d3b30196ea` | XDP core API | NEW | Jesper Dangaard Brouer | UPSTREAM: xdp: done implementing ndo_xdp_xmit flush flag for all drivers |
| 1185 | `a24d722efc99926d303755f04839935af6e08cb2` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: proper fill queue descriptor validation |
| 1186 | `4e378b940f6c41c324d9fc8a92a849090c45adcc` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: proper Rx drop statistics update |
| 1187 | `eaa94bcf5d13ea150305480fc2490dd91b474409` | AF_XDP core | NEW | Magnus Karlsson | BACKPORT: samples/bpf: sample application and documentation for AF_XDP sockets |
| 1188 | `2e5982a3fbacdc24fe2ae0a3f0e410beaab30f37` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: new descriptor addressing scheme |
| 1189 | `40921d6d26a895d37974b3cb53d7815ec316f47c` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: moved struct xdp_umem definition |
| 1190 | `c5bf1ff487a7a02b254a66224576a2bc5a5768fc` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: introduce xdp_umem_page |
| 1191 | `9927eabbf17ec0fdabcb5912f4a0c78b9e2e7b82` | XDP core API | NEW | Björn Töpel | UPSTREAM: xdp: add MEM_TYPE_ZERO_COPY |
| 1192 | `03a1db273987a15164a849dff042997fdebd8e01` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add zero-copy support for Rx |
| 1193 | `ed540051628961bab58109dce685eef4b8edc4a2` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: wire upp Tx zero-copy functions |
| 1194 | `920bee957e577437c7020f1ec5c23f4bb003f3ef` | AF_XDP core | NEW | Geert Uytterhoeven | UPSTREAM: xsk: Fix umem fill/completion queue mmap on 32-bit |
| 1195 | `33ce91955c06dce8d6be8515b2163919a979ba0c` | AF_XDP core | CAND#739 | Daniel Borkmann | UPSTREAM: bpf, xdp: fix crash in xdp_umem_unaccount_pages |
| 1196 | `fec78de442c92a71d2fc3690fe9bc9730500804b` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: silence warning on memory allocation failure |
| 1197 | `76f5cce4d505520d95c6fc15ce8971e4d93702c9` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: re-add queue id check for XDP_SKB path |
| 1198 | `d4e8f0d358cbb1b57e070922d59208a36f6454b7` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: fix potential lost completion message in SKB path |
| 1199 | `70d408d6fa65c8b22ccfab26fb434b14b6ef6ab2` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: frame could be completed more than once in SKB path |
| 1200 | `4cb17a7611822a8e5fe12ed7c410ea5207001ce8` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: fix potential race in SKB TX completion code |
| 1201 | `056b22733b38028e03ea811649e333cad6e15caa` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: do not return ENXIO from TX copy mode |
| 1202 | `792d9006bed7e5b7b4b309916ab0b2da79d2056f` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: do not return EAGAIN from sendmsg when completion queue is full |
| 1203 | `196037d2e689384d4751fc2dddb402242e865a92` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: always return ENOBUFS from sendmsg if there is no TX queue |
| 1204 | `ed951bc1d5f587130fa1cbf7cfc1ed927383f895` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: do not return EMSGSIZE in copy mode for packets larger than MTU |
| 1205 | `a9155af56a45f964efc9d0a0e7294cf0ae5a9d2a` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: fix poll/POLLIN premature returns |
| 1206 | `ba94f24777f72d49666a1cc621cfb8e72768473b` | AF_XDP core | NEW | Jakub Kicinski | UPSTREAM: net: xsk: don't return frames via the allocator on error |
| 1207 | `efeba9ed0ec475c8216c7f849e7634654cc9a21b` | AF_XDP core | NEW | Jakub Kicinski | UPSTREAM: xsk: refactor xdp_umem_assign_dev() |
| 1208 | `11dff313b5bc1723fe35b0cbbd037d49e4158996` | AF_XDP core | CAND#740 | Björn Töpel | UPSTREAM: net: xdp: added bpf_netdev_command XDP_{QUERY, SETUP}_XSK_UMEM |
| 1209 | `40f64c85b0680ba2195a84d411c82477fdf84f01` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: net: xdp: avoid output parameters when querying XDP prog |
| 1210 | `0bcf9e122425bd12a9023db11db6cc1d7030d89e` | XDP core API | NEW | Davidlohr Bueso | UPSTREAM: net: Update generic_xdp_needed static key to modern api |
| 1211 | `68e252942c9c31320aee90bab750b0a3af3de917` | XDP core API | NEW | Jakub Kicinski | BACKPORT: net: xdp: make the stack take care of the tear down |
| 1212 | `54b7782e5ff78fbe415a0d7284691572c5f46fcf` | XDP core API | NEW | Jakub Kicinski | BACKPORT: xdp: don't make drivers report attachment mode |
| 1213 | `b2e0228567b4eae627781904442c7195214ec184` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: xdp: add per mode attributes for attached programs |
| 1214 | `babc2c1f80ef477ca485acc293640465b3590e3f` | XDP core API | NEW | Jakub Kicinski | BACKPORT: xdp: support simultaneous driver and hw XDP attachment |
| 1215 | `b35444d81e1b05de0611747544db4d88467b4af9` | AF_XDP core | NEW | Jakub Kicinski | UPSTREAM: xsk: don't allow umem replace at stack level |
| 1216 | `f6a43e8a143d417550cdeb412090bafe6e44b793` | AF_XDP core | NEW | Prashant Bhole | UPSTREAM: xsk: fix return value of xdp_umem_assign_dev() |
| 1217 | `b3d730c134fd87556342b7cb9414f0f2df14fa84` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: fix umem memory leak on cleanup |
| 1218 | `7cd4ca21087545b7a22a5623426d240f7c23c3d7` | AF_XDP core | NEW | Nathan Chancellor | UPSTREAM: xsk: Properly terminate assignment in xskq_produce_flush_desc |
| 1219 | `b9279de67f2d59ed66b3cb1b02788e5a4a7053f4` | AF_XDP core | NEW | Ivan Khoronzhuk | UPSTREAM: xdp: unpin xdp umem pages in error path |
| 1220 | `dfd7181b084d82a5a26d1c433a3986675833983d` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: proper AF_XDP socket teardown ordering |
| 1221 | `600b712e7c42d7b8238f759a90e562e3047f4964` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: add missing smp_rmb() in xsk_mmap |
| 1222 | `c998fab37145188202cd985b7191a10a7005ac12` | AF_XDP core | NEW | Ilya Maximets | UPSTREAM: xdp: fix possible cq entry leak |
| 1223 | `32a2ff6452c8a281c969386172e697039eb14ad1` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: avoid store-tearing when assigning queues |
| 1224 | `59216de3fa1a89168449e915d96ef4e907ab2b13` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: avoid store-tearing when assigning umem |
| 1225 | `7c8cecfa7d8c52c85a942f7ee9aa962f0f204d6c` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: Fix registration of Rx-only sockets |
| 1226 | `527397bf7d92d7f32239fd85dbe029ed35be2e6a` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: Add missing check on user supplied headroom size |
| 1227 | `634d748063bbe7345507565a2ad4904cb847056d` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: Add overflow check for u64 division, stored into u32 |
| 1228 | `88a04b935cd3d778e87049bc3d4ff1d6b6041147` | AF_XDP core | NEW | Li RongQing | UPSTREAM: xdp: Fix xsk_generic_xmit errno |
| 1229 | `68e3724f6158950d99efc9515f1536f695ca75e7` | AF_XDP core | NEW | Luc Van Oostenryck | UPSTREAM: xsk: Fix xsk_poll()'s return type |
| 1230 | `983cb5ce78f2536d7ef08e2ef93e82fd703e8588` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: Simplify detection of empty and full rings |
| 1231 | `74fe64fe5fa76627a006842e03fb92756ccb43b1` | AF_XDP core | NEW | Eric Dumazet | UPSTREAM: xsk: validate user input for XDP_{UMEM\|COMPLETION}_FILL_RING |
| 1232 | `cca2058884d9fe392ef497bd5af3f0c4cf4069fc` | AF_XDP core | CAND#741 | Jonathan Lemon | UPSTREAM: bpf: Allow bpf_map_lookup_elem() on an xskmap |
| 1263 | `9e1d458898a556b5c25fd8b642bf2132bd2f42b2` | 必需通用依赖 | NEW | Jesper Dangaard Brouer | UPSTREAM: mm: add dma_addr_t to struct page |
| 1264 | `338adf1fc28db1bcd2c673026ce4016f5b2be439` | XDP core API | NEW | Ilias Apalodimas | UPSTREAM: net: page_pool: add helper function to retrieve dma addresses |
| 1265 | `fad90bf3a24aa4b2a736bd6a26639f6b2659a491` | XDP core API | CAND#747 | Jesper Dangaard Brouer | UPSTREAM: xdp: page_pool related fix to cpumap |
| 1304 | `890f6069243c83c0df4f062d2de227b7b15e6c5e` | XDP core API | CAND#750 | Toshiaki Makita | UPSTREAM: xdp: Add tracepoint for bulk XDP_TX |
| 1308 | `1e45fcf3dec830ad1f2a43c1c3dbd0aba87029e7` | AF_XDP core | CAND#754 | Toke Høiland-Jørgensen | UPSTREAM: xskmap: Move non-standard list manipulation to helper |
| 1309 | `9a9c685abb7c8ebd2b370f8e8f9e61e8f1826cd9` | XDP core API | CAND#755 | Toke Høiland-Jørgensen | UPSTREAM: devmap/cpumap: Use flush list instead of bitmap |
| 1310 | `70c1e89a6d75cfab33ab3a5aa0756a4e36d46d36` | XDP core API | CAND#756 | Toke Høiland-Jørgensen | UPSTREAM: devmap: Allow map lookups from eBPF |
| 1322 | `12d7b20cbd4a3e7aea5797abcd81a06d306de5d0` | XDP core API | CAND#767 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Refactor devmap allocation code for reuse |
| 1324 | `a080cd4198471822b75a732af9ad2dde43a5175c` | XDP core API | CAND#769 | Jesper Dangaard Brouer | UPSTREAM: xdp: explicit inline __xdp_map_lookup_elem |
| 1325 | `20df8c96c5d57a26a9cfaaa5cd3536add220804f` | XDP core API | CAND#770 | Jesper Dangaard Brouer | UPSTREAM: xdp: split code for map vs non-map redirect |
| 1326 | `1851380168e27dd3ea42a3d4a7aa89b593b1aef9` | XDP core API | CAND#771 | Toke Høiland-Jørgensen | UPSTREAM: devmap: Rename ifindex member in bpf_redirect_info |
| 1327 | `c387d453bcf2c8e7d1777c18a1a6c9db46d799d0` | XDP core API | CAND#772 | Jesper Dangaard Brouer | UPSTREAM: xdp: unlikely instrumentation for xdp map redirect |
| 1328 | `f0270d9b9182ccdf20a9c1aa12eb917ebd9fa0b4` | XDP core API | CAND#773 | Toke Høiland-Jørgensen | UPSTREAM: bpf_xdp_redirect_map: Perform map lookup in eBPF helper |
| 1329 | `91d2d01e6855d8db95e4b564fa8fd42d35481a90` | XDP core API | CAND#774 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Add devmap_hash map type for looking up devices by hashed index |
| 1338 | `9ac79521a6dd5e55b461a4f9dbbb06167b6cbee1` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: expose xdp_umem_get_{data,dma} to drivers |
| 1339 | `23e026432555ca70d6c78ccfdb5f01e30853f16d` | AF_XDP core | NEW | Jakub Kicinski | UPSTREAM: net: xsk: add a simple buffer reuse queue |
| 1340 | `140a6f2ec226c765f5817f0cd32e2f6ed75c6dc5` | AF_XDP core | NEW | Magnus Karlsson | UPSTREAM: xsk: fix bug when trying to use both copy and zero-copy on one queue id |
| 1341 | `a26c294af2d1ab3f4e675bf90e9e5ae524607639` | AF_XDP core | NEW | Ilya Maximets | UPSTREAM: xdp: check device pointer before clearing |
| 1342 | `095045f67f4c5c39e154757c8245ab0e9785955c` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: net: xsk: track AF_XDP sockets on a per-netns list |
| 1343 | `b37fd9b208702bc42e70f7b924263b3e0645948e` | AF_XDP core | NEW | Ilya Maximets | UPSTREAM: xdp: fix hang while unregistering device bound to xdp socket |
| 1344 | `552a6f5da74344b6c208227950bbf7ac2cb4a5af` | AF_XDP core | CAND#780 | Björn Töpel | UPSTREAM: xsk: remove AF_XDP socket from map when the socket is released |
| 1345 | `b64e894ca0e89a809f39d77b1f8abcee3520656c` | AF_XDP core | CAND#781 | Björn Töpel | UPSTREAM: xsk: support BPF_EXIST and BPF_NOEXIST flags in XSKMAP |
| 1346 | `14f5bab9c68fcde3e10a3902c939cf12065e0a5e` | AF_XDP core | CAND#782 | YueHaibing | UPSTREAM: bpf: Use PTR_ERR_OR_ZERO in xsk_map_inc() |
| 1353 | `c43fcab82b2c1621d5042c662b123af2c168432d` | XDP core API | CAND#789 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Fix race in dev_map_hash_update_elem() when replacing element |
| 1356 | `3fefe83a5cf7ec0afe1bc60c3f09b99c99647cf8` | AF_XDP core | CAND#792 | Jonathan Lemon | UPSTREAM: bpf/xskmap: Return ERR_PTR for failure case instead of NULL. |
| 1358 | `33a46a04e788d9be7f8a100d9a751f47f4ecd41d` | XDP core API | CAND#794 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Prevent overflow in devmap_hash cost calculation for 32-bit builds |
| 1359 | `a167ee561ddc73fdbbfa3e51aa1b6912c618e096` | XDP core API | CAND#795 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Handle device unregister for devmap_hash map type |
| 1368 | `c0a688fdd4c4d7de1af8b42f31be6d5a7074b981` | XDP core API | CAND#804 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Fix cleanup on map free for devmap_hash map type |
| 1370 | `526eadce06a5a06922b0c72273f2ce17065976a4` | XDP core API | CAND#805 | Amol Grover | UPSTREAM: bpf, devmap: Pass lockdep expression to RCU lists |
| 1379 | `e7387b07f5ec9a0f29369942999d77048945e7b6` | XDP core API | CAND#814 | Toke Høiland-Jørgensen | UPSTREAM: devmap: Use bpf_map_area_alloc() for allocating hash buckets |
| 1413 | `9127d94e0d009da28a6a83be193e442acc7a74c8` | 必需通用依赖 | NEW | Yan Zhai | UPSTREAM: rcu: add a helper to report consolidated flavor QS |
| 1416 | `583c0ece156405ce3f0eca70bd509d7e6ea48647` | XDP core API | CAND#848 | Yan Zhai | UPSTREAM: bpf: report RCU QS in cpumap kthread |
| 1417 | `11035714c279c2051da4ce86bc9b9f40082eff8a` | XDP core API | CAND#849 | Toke Høiland-Jørgensen | UPSTREAM: bpf: Fix DEVMAP_HASH overflow check on 32-bit arches |
| 1421 | `65fa08a3c2c40ec547ca6c26e5213bbf20a4f3a4` | XDP core API | CAND#853 | Björn Töpel | UPSTREAM: xdp: Simplify devmap cleanup |
| 1422 | `d3f501c902c17defda6db7b434a0d393804ea183` | XDP core API | CAND#854 | Maciej Fijalkowski | UPSTREAM: bpf: fix OOB devmap writes when deleting elements |
| 1423 | `bf8463dfc9bfab39d0e69d3294a551d25edf6988` | XDP core API | CAND#855 | John Fastabend | UPSTREAM: bpf, xdp: Update devmap comments to reflect napi/rcu usage |

### 6.2 W2 全量（61 个）
| 源序 | 完整 hash | 组 | 状态 | 作者 | 主题 |
| --- | --- | --- | --- | --- | --- |
| 32 | `9fa2de5f75b0318726a3515c64819536e370c0e8` | AF_XDP core | CAND#19 | Björn Töpel | UPSTREAM: xsk: Store struct xdp_sock as a flexible array member of the XSKMAP |
| 33 | `5b6d652db3214263547708d341e2966011f82a1a` | AF_XDP core | CAND#20 | Maciej Fijalkowski | UPSTREAM: bpf: Implement map_gen_lookup() callback for XSKMAP |
| 34 | `c672e3f74f81692ef49fcae78f36b59ad0af7c60` | AF_XDP core | CAND#21 | Björn Töpel | BACKPORT: xsk: Restructure/inline XSKMAP lookup/redirect/flush |
| 112 | `93ce2310c883b6dca47846605bb4ee9b280b4bc5` | XDP 驱动 | NEW | Toshiaki Makita | UPSTREAM: virtio_net: Don't process redirected XDP frames when XDP is disabled |
| 145 | `3226e69d2b480d15b0de739212159bae4cd5c2c3` | XDP core API | CAND#77 | Björn Töpel | UPSTREAM: bpf, xdp: Start using the BPF dispatcher for XDP |
| 154 | `2e6da61e9579aecc9337b4c3b7bc214847ad54d4` | XDP core API | CAND#86 | Björn Töpel | UPSTREAM: xdp: Simplify cpumap cleanup |
| 155 | `8f72ba434cbc583d6a984c868f36b64cc57e2647` | XDP core API | CAND#87 | Björn Töpel | UPSTREAM: xdp: Fix graze->grace type-o in cpumap comments |
| 156 | `02b61fecb367584a698d47c9f2cbaf84488e5892` | AF_XDP core | CAND#88 | Björn Töpel | UPSTREAM: xsk: Make xskmap flush_list common for all map instances |
| 157 | `4b187897835a4af353706c09a2e7765ca5d7d9c0` | XDP core API | CAND#89 | Björn Töpel | UPSTREAM: xdp: Make devmap flush_list common for all map instances |
| 158 | `e8e89c8c3520aa695c0b7f11b4470da2a9012e70` | XDP core API | CAND#90 | Björn Töpel | UPSTREAM: xdp: Make cpumap flush_list common for all map instances |
| 159 | `21189c57dcaabab911e9db0edf20ed93e0850808` | XDP core API | CAND#91 | Björn Töpel | UPSTREAM: xdp: Remove map_to_flush and map swap detection |
| 160 | `c3bf0b130a7d077ddeed38f8b86cc3cb63afb150` | XDP core API | CAND#92 | Björn Töpel | UPSTREAM: xdp: Simplify __bpf_tx_xdp_map() |
| 186 | `58179434045cfe8247f6e867012b0663dfbf923d` | XDP core API | CAND#114 | Toke Høiland-Jørgensen | UPSTREAM: xdp: Move devmap bulk queue into struct net_device |
| 187 | `9d49308f07958929367a3c5870dab6757553333a` | XDP core API | CAND#115 | Toke Høiland-Jørgensen | BACKPORT: xdp: Use bulking for non-map XDP_REDIRECT and consolidate code paths |
| 188 | `8af6c39ae658225e8653e0a7fa5547eda3837697` | XDP core API | CAND#116 | Jesper Dangaard Brouer | BACKPORT: devmap: Adjust tracepoint for map-less queue flush |
| 198 | `567030d925946b65fc45390e376c12dc24d712b8` | XDP core API | CAND#126 | John Fastabend | BACKPORT: bpf, xdp: Remove no longer required rcu_read_{un}lock() |
| 213 | `81d0737efcb4ab3250ac3569ab2055f80343f91f` | XDP core API | CAND#139 | David Ahern | UPSTREAM: net: Remove unneeded export of a couple of xdp generic functions |
| 255 | `d9d3c3d225e0e1246d8cdad6d2efc2af7cb253c2` | XDP core API | CAND#177 | Eelco Chaudron | UPSTREAM: bpf: Add bpf_xdp_output() helper |
| 274 | `7d016979ae411827f19e907cce44511dd1db7c4b` | XDP core API | CAND#196 | YueHaibing | UPSTREAM: bpf: Remove unused vairable 'bpf_xdp_link_lops' |
| 323 | `fe851f605c38e280a3a0a9d58ce1cf7c7def6a72` | XDP core API | CAND#222 | Ioana Ciornei | UPSTREAM: xdp: export the DEV_MAP_BULK_SIZE macro |
| 382 | `f1d1c731356f65b2c64d4277c753ddcedbd22244` | XDP core API | NEW | Jesper Dangaard Brouer | UPSTREAM: xdp: Xdp_frame add member frame_sz and handle in convert_to_xdp_frame |
| 383 | `4c7ef1cd39aa0bd816fe4ba36a655198deea759f` | XDP core API | CAND#276 | Jesper Dangaard Brouer | UPSTREAM: xdp: Cpumap redirect use frame_sz and increase skb_tailroom |
| 384 | `7199e35dbc69e55ad99a42f2d1d1998c0bd81e80` | XDP core API | CAND#277 | Jesper Dangaard Brouer | UPSTREAM: xdp: Allow bpf_xdp_adjust_tail() to grow packet size |
| 385 | `16f109786434b2d25b1d0e897e8fc0c2a9738da5` | XDP core API | CAND#278 | Jesper Dangaard Brouer | UPSTREAM: xdp: Clear grow memory in bpf_xdp_adjust_tail() |
| 386 | `15738627c6a6f0c06f009f5eb55ed3e64198d295` | XDP core API | NEW | Jesper Dangaard Brouer | UPSTREAM: xdp: Add frame size to xdp_buff |
| 387 | `a45b091cef2b0c7bb9e3f7ff0f0088d985bb3840` | XDP core API | CAND#279 | Jesper Dangaard Brouer | UPSTREAM: bpf: Add xdp.frame_sz in bpf_prog_test_run_xdp(). |
| 396 | `a8c0aefbcec5a0f9971e03fd6c56191d7bf0e97d` | AF_XDP core | NEW | Björn Töpel | UPSTREAM: xsk: add sock_diag interface for AF_XDP |
| 397 | `c4f231ea23f5949beb56a6e7ba9d2419329aadb9` | AF_XDP core | CAND#287 | Björn Töpel | UPSTREAM: xsk: Move xskmap.c to net/xdp/ |
| 410 | `6a1c4bb8a6b3633f26570d917045e94d6ef05ccc` | XDP core API | CAND#298 | David Ahern | UPSTREAM: devmap: Formalize map value as a named struct |
| 413 | `a16a7e3b6996bb3fc9b0f5503581047772968ba0` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: net: xdp: don't allow device-bound programs in driver mode |
| 414 | `7398564e2ac70b70e29afc3e7f78864a522c625f` | XDP core API | CAND#299 | David Ahern | BACKPORT: bpf: Add support to attach bpf program to a devmap entry |
| 415 | `d77431d3e45e1b5de678a2a2ad2394cf992bda4e` | XDP core API | CAND#300 | David Ahern | UPSTREAM: xdp: Add xdp_txq_info to xdp_buff |
| 425 | `6fd39b09bdc510e09ed8937d100062f803494e5d` | XDP core API | CAND#303 | Lorenzo Bianconi | BACKPORT: xdp: Rename convert_to_xdp_frame in xdp_convert_buff_to_frame |
| 458 | `cc0e2a5f5c3cbd1a7080b786c9d6ef25cd7cd109` | XDP core API | CAND#318 | David Ahern | UPSTREAM: bpf: Reset data_meta before running programs attached to devmap entry |
| 460 | `2380a27cbae1b1b0db0c5afd6ca057cbea141d59` | XDP core API | CAND#320 | Jesper Dangaard Brouer | UPSTREAM: bpf: Devmap adjust uapi for attach bpf program |
| 504 | `a84b09f233e2c90c40f38ae18b0e5d9011c0f0fd` | XDP core API | CAND#359 | Jesper Dangaard Brouer | UPSTREAM: cpumap: Use non-locked version __ptr_ring_consume_batched |
| 505 | `189f2f4698acb0021e63bd6b7ef02dab1391741f` | XDP core API | CAND#360 | Lorenzo Bianconi | UPSTREAM: cpumap: Formalize map value as a named struct |
| 506 | `3cdde4ca31e30eee7700badd7b226ab55429e929` | XDP core API | NEW | Lorenzo Bianconi | BACKPORT: xdp: Introduce xdp_convert_frame_to_buff utility routine |
| 507 | `5b5296273bce64f8fa195d1766faf89df91d3cd9` | XDP core API | NEW | David Ahern | BACKPORT: net: Refactor xdp_convert_buff_to_frame |
| 508 | `005a2d599f0e2a48fb74e0fad271a090e8253740` | XDP core API | CAND#361 | Lorenzo Bianconi | UPSTREAM: bpf: cpumap: Add the possibility to attach an eBPF program to cpumap |
| 513 | `47509e0182894b93da5b755d66f9e4936cb0e146` | XDP core API | CAND#366 | Lorenzo Bianconi | UPSTREAM: bpf: cpumap: Fix possible rcpu kthread hung |
| 544 | `f1d5f514b14360d2dfc76c704aa0e2a9c16be02d` | XDP core API | NEW | Maciej Fijalkowski | UPSTREAM: xdp: Provide extack messages when prog attachment failed |
| 545 | `67382d52941c27a0520b706d1e1916c4c5245bad` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: net: xdp: allow generic and driver XDP on one interface |
| 546 | `1867543a0820d18d5b4512e91388738cf40fddb1` | XDP core API | NEW | Maxim Mikityanskiy | UPSTREAM: net: Don't call XDP_SETUP_PROG when nothing is changed |
| 548 | `229a9fabec8288a9357b1919f2a761326152df18` | XDP core API | NEW | Toke Høiland-Jørgensen | BACKPORT: xdp: Support specifying expected existing program when attaching XDP |
| 549 | `48cf9734f33b32c76042b0cc4e775cb3a2c24c21` | XDP core API | NEW | David Ahern | UPSTREAM: xdp: Reset prog in dev_change_xdp_fd when fd is negative |
| 550 | `08f1de027544e01ecdcad50f2ae7972cd20caea9` | XDP core API | CAND#389 | Andrii Nakryiko | BACKPORT: bpf, xdp: Maintain info on attached XDP BPF programs in net_device |
| 551 | `cfffabe2f6d8c7abaf3071b6ed6ee870e720811d` | XDP core API | NEW | Jakub Kicinski | UPSTREAM: net: fix installing orphaned programs |
| 552 | `55daf22ddbcda53d73b61710d941dfb197e87de2` | XDP core API | CAND#390 | Andrii Nakryiko | UPSTREAM: bpf, xdp: Extract common XDP program attachment logic |
| 553 | `6006ad01063cf07e63a1ef4007cbb4ed558ae7fa` | XDP core API | CAND#391 | Andrii Nakryiko | UPSTREAM: bpf, xdp: Add bpf_link-based XDP attachment API |
| 554 | `ed97a724126f26197134f79f4a990a9d7645f812` | XDP core API | CAND#392 | Andrii Nakryiko | UPSTREAM: bpf, xdp: Implement LINK_UPDATE for BPF XDP link |
| 555 | `75c9009c2be49ef58e43e37afc90f2a68c0b48fc` | XDP core API | CAND#393 | Andrii Nakryiko | UPSTREAM: bpf: Implement BPF XDP link-specific introspection APIs |
| 557 | `f768822f03b1fa9a6a3267bc0fa9239a638ff446` | XDP core API | CAND#395 | Andrii Nakryiko | UPSTREAM: bpf: Fix build without CONFIG_NET when using BPF XDP link |
| 685 | `24c7609010d669fad43f3396c283c0519a8e1b44` | XDP core API | CAND#457 | Björn Töpel | UPSTREAM: bpf: {cpu,dev}map: Change various functions return type from int to void |
| 735 | `1e5ddb69ffeed200b3604aea092915bbe87f548c` | XDP core API | CAND#499 | Lorenzo Bianconi | UPSTREAM: bpf, cpumap: Remove rcpu pointer from cpu_map_build_skb signature |
| 803 | `d4e4cbfb78380f3d6c107a029c2d88a3149d2064` | XDP 驱动 | NEW | Jesper Dangaard Brouer | BACKPORT: ixgbe: remove ndo_xdp_flush call ixgbe_xdp_flush |
| 804 | `f380f523c99a67d59174e82ce20266e978720812` | XDP core API | NEW | Jesper Dangaard Brouer | UPSTREAM: net: remove net_device operation ndo_xdp_flush |
| 805 | `3b28ce0839b0c7180e43c6ad6b366b96f75cdfec` | AF_XDP core | NEW | Magnus Karlsson | BACKPORT: xsk: replace ndo_xsk_async_xmit with ndo_xsk_wakeup |
| 838 | `59bcc766cddea7dee39120aab471363559c04b5a` | XDP core API | CAND#564 | Jun'ichi Nomura | UPSTREAM: bpf, devmap: Use GFP_KERNEL for xdp bulk queue allocation |
| 871 | `fa1fa417cf48d3c6c7ce3ccad231c4a86ecf3e1f` | XDP core API | CAND#596 | Lorenz Bauer | UPSTREAM: bpf: Fix OOB read when printing XDP link fdinfo |
| 947 | `301d20575e2bce64d5d5bed7010886961958006d` | XDP core API | CAND#670 | Toke Høiland-Jørgensen | UPSTREAM: cpumap: Zero-initialise xdp_rxq_info struct before running XDP program |

## 7. 风险与冲突

1. **b011465d 必须乱序回填（高风险）**：源序 192，但已应用批次已越过 #151–#230；现在应用会与后续已应用的 `net/core/dev.c`、`include/linux/netdevice.h` 变更产生上下文冲突。它是原候选 CAND#233 `60e85ad8` 与 CAND#235 `5175d8b7` 的必需前置（`netif_get_rxqueue()`/`netdev_rx_queue.xdp_rxq`）；若在 #231 前不补，最迟 #233 会失败。五个 net/xdp 核心提交本身不依赖它。
2. **CONFIG_XDP_SOCKETS 编译门（最重要）**：W1 源树无 `ndo_xsk_async_xmit` 定义，W1 的 `net/xdp` 代码引用它；在 W2 `3b28ce08` 之前启用 `CONFIG_XDP_SOCKETS=y` 会编译失败。另 `PF_XDP`/`AF_XDP`/`SOL_XDP` 到 `d10ee6a0` 才定义。必须按 3.3/4.2 的顺序处理，或明确提前乱序引入 `3b28ce08`。
3. **229a9fab 的 netlink 布局变更**：`include/net/netlink.h` 的 `struct nla_policy` 扩展当前 `lib/nlattr.c` 不支持；建议按 3.2 拆分丢弃。保留原样虽不一定编译失败，但会引入无实际校验效果的字段、改变 `nla_policy` 布局，并增加与其它 netlink/LSM 回移的冲突。
4. **SELinux 冲突**：`d10ee6a0` 在 `security/selinux/hooks.c`/`include/classmap.h` 增加 `xdp_socket` 类并把 `PF_MAX` 检查从 44 改为 45。W2 有大量 SELinux/LSM/BPF_LSM 候选（如 cred/file/inode blob、classmap 调整）会触碰同一文件；必须保留 xdp_socket 类和 PF_MAX 检查，避免类表错位。
5. **共享 XDP 核心文件冲突**：本次新增大量 `include/net/xdp.h`、`net/core/xdp.c`、`net/core/dev.c`、`include/linux/netdevice.h`、`net/core/filter.c`、`kernel/bpf/{devmap,cpumap,xskmap,verifier,syscall}.c` 的改动；它们与 W1/W2 的 BPF 核心候选（map-in-map、bpf_link、BPF dispatcher、BTF、trampoline 等）共享文件，按源序应用时仍可能逐 hunk 冲突，需要保留 XDP 语义。
6. **xskmap 依赖的 BPF 核心候选**：`c5fb75ee` 使用旧 `bpf_map_precharge_memlock` API；W1 源序 1150 左右的 map memory 记账提交（CAND#733–736）会把 xskmap 改为 `bpf_map_charge_init`，必须按原候选流应用，不要跳过；W2 的 `16b5eaff`（bpf_map refcnt）和 `f205a285`（map_meta_equal）同样是 xskmap 候选的后续依赖。
7. **XDP 驱动提交的编译覆盖**：phoenix_defconfig 只启用 `TUN`、`VETH`，未启用 ixgbe/nfp/qede/bnxt/mlx/virtio_net；`15fa1c4a`/`68e25294`/`54b7782e`/`d4e4cbfb`/`93ce2310` 的驱动改动在默认配置下不会编译验证。若要验证这些驱动，需要额外配置或扩大编译范围；`5982012c`（qede）已作为编译闭环前置应用，但同样取决于配置。
8. **page_pool/9e1d4588**：`9e1d4588` + `338adf1f` 是可选的额外非 XDP 通用前置（本范围必需的通用前置是 `9127d94e`），但 `page_pool_get_dma_addr` 本树无调用者；如不要求 page_pool API 完整性，可跳过这对，避免无谓改动 `include/linux/mm_types.h`。若纳入，必须成对。且 `9e1d4588` 的 context 依赖 W1 源序 1238–1262 的 mm `struct page` 重排系列（非本范围/非候选），当前 4.14 `struct page` 布局不同，直接 cherry-pick 预计冲突，需手工适配或额外引入 mm 前置；不建议为了一个无调用者的 helper 引入这些前置。
9. **源分支自带不一致**：`15fa1c4a` 的 nfp 查询处理使用 `xdp->flags`，而 `struct netdev_bpf` 查询成员新增的是 `prog_flags`；`xdp->flags` 是 union 首字段（offset 0），与 `prog_attached`/`prog_id` 重叠。在 `54b7782e` 把查询结构改为 `{prog_id, prog_flags}` 后，nfp 的 `xdp->flags` 赋值会覆盖 `prog_id`，且 `prog_flags` 未被赋值。该问题来自源分支回移本身，不是本地适配；只影响 nfp 的 XDP flags 查询，不影响编译。不要在本阶段擅自改源语义，除非单独记录。
10. **纯 SPDX/treewide 候选**：`1690e74b`（CAND#266，xsk SPDX 清理）、`d61555eab37e`（CAND#746，SPDX rule 451）、`1cecdb565289`（CAND#738，treewide SPDX）、`543ff330a58f`（CAND#737，treewide SPDX）以及 CAND#318–321/#325 的 kmalloc/kvzalloc/atomics treewide 机械转换按范围排除；跳过 `1690e74b` 不会影响后续 xsk 功能补丁（仅许可证头变化），但应用流会在 CAND#266 处遇到它，需按范围跳过。`1cecdb`/`543ff330` 是 1169–1194 块之前的候选、`d61555eab37e` 是 1263–1264 块之前的候选，跳过不影响 AF_XDP 功能；本报告的插入位置已按跳过它们计算（见各表后缀）。
11. **W2 `803/804` 的 ndo_xdp_flush 清理**：只有先应用 W2 CAND#115 `9d49308f`（清理 `net/core/filter.c` 使用）和 803（ixgbe 驱动），804 才能删除 `ndo_xdp_flush`；顺序错误会编译失败。
12. **samples/Documentation 候选**：`eaa94bcf` 仅文档/示例，不影响内核编译；若追求最小构建 diff 可跳过。W1/W2 的 tools/selftests 提交（如 W2 的 `6ef2686a`、`109ef556`、`a06b8972`、`2487db13` 等）不属于本 AF_XDP/XDP 聚焦范围，未纳入本清单，应由 BPF tools/selftests 范围单独处理。
13. **相邻 BPF/XDP helper 前置 `0d323b`**：若导入 W1 CAND#908 `f6afe072`（bpf_tcp_gen_syncookie，XDP 可用），必须先补 `0d323b382dd2`；当前 HEAD 缺少 `tcp_v4_get_syncookie`/`tcp_v6_get_syncookie`。该提交源序 8，现补属乱序回填，且修改 TCP 代码，可能与 Pzqqt/LA.UM 的 TCP 改动冲突，需要单独审查。若该 helper 不属于本次导入范围，可忽略。

## 8. 作者检查

- 在 W1（`66beaaa3..1adbb9f8`）和 W2（`f86aafff..9be6616473e5`）的 first-parent 非 merge 范围内，作者为 `kmzs123` 的提交数为 **0**。
- 本次新增候选 95 个的作者均为上游/社区作者，无 `kmzs123`；作者分布（按英文名）如下：
- Björn Töpel：31
- Magnus Karlsson：22
- Jakub Kicinski：14
- Jesper Dangaard Brouer：7
- Ilya Maximets：3
- David Ahern：2
- Toshiaki Makita：2
- Davidlohr Bueso：1
- Eric Dumazet：1
- Geert Uytterhoeven：1
- Ilias Apalodimas：1
- Ivan Khoronzhuk：1
- Li RongQing：1
- Lorenzo Bianconi：1
- Luc Van Oostenryck：1
- Maciej Fijalkowski：1
- Maxim Mikityanskiy：1
- Nathan Chancellor：1
- Prashant Bhole：1
- Toke Høiland-Jørgensen：1
- Yan Zhai：1


## 9. 输出文件

- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-report.md`（本报告）
- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-w1.txt`（W1 新增 79 个，源序）
- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-w2.txt`（W2 新增 16 个，源序）
- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-w1-all.txt`（W1 全量 176 个，源序）
- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-w2-all.txt`（W2 全量 61 个，源序）
- `/home/kmzs/DSH/.stage3-bpf/optional-af-xdp-w1-adjacent.txt`（相邻 BPF/XDP 候选的额外前置 1 个：`0d323b382dd2`）
- 辅助分析文件：`analysis-w1.tsv`、`analysis-w2.tsv`、`analysis-applied.txt`、`analysis-new-w1.txt`、`analysis-new-w2.txt`、`analysis-all-w1.txt`、`analysis-all-w2.txt`、`analysis-w1-gxdp.txt`、`analysis-w2-gxdp.txt`、`analysis-xdpmaps.txt`。

> 工作树确认：分析过程未修改内核仓库源码；结束前已核对 `git status --short` 与 HEAD（应仍为 `eb99854408e8`，工作树干净）。
