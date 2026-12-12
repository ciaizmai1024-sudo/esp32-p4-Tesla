# 网络诊断（AP 地址迁移后）

## 安全与观测范围

- 仅记录到达 P4-CAN AP DNS responder（UDP/53）的、可解析 question 的 DNS 请求；这是固定容量 64 条 RAM 环形日志，v3.36.1 起由 PSRAM 承载以避免挤占内部 DRAM。日志满后覆盖最旧记录，并报告覆盖数；PSRAM 分配失败时禁用日志，不应阻断网络启动。
- 不拦截/重定向外部 DNS，不观察 DoH、客户端缓存命中、直连 IP 或未发往 AP DNS 的请求。日志不持久化；清空、重启或断电会丢失。
- 不自动访问 Apple 服务。`login`、`browse`、`play` 阶段由用户手动标记；事件时间为设备 uptime 毫秒，不是墙上时钟。
- 当前管理 HTTP 没有认证；任何能连入 AP 的客户端都可能读取诊断 API。日志包含客户端 IP 与域名，勿在不可信网络或涉及他人隐私的环境中采集。
- TCP/UDP 443 流量观测为 `unsupported`。当前 ESP-Hosted NAPT 没有逐流 API；不启用 C6 promiscuous/sniffer，避免干扰共享射频。
- 当前默认 AP IP/网关为 `100.64.66.1/24`；地址、网关、掩码和 DHCP lease 起止范围由 AP `esp_netif`/固定配置快照显示。AP 提供的 DNS responder 地址显示为 AP IP:53。固件没有配置 AP DHCP DNS，因此 UI 明确显示 `manual/unknown`。STA DNS 地址和网关来自 STA `esp_netif`，STA 未连接时可能为空/0.0.0.0。
- AP 与已连接 STA 子网重叠时，诊断显示 `AP_STA_SUBNET_OVERLAP_NAPT_DISABLED`；AP、STA 保持运行，NAPT 暂停，不以重启解决路由冲突。STA 子网不重叠后网络管理任务恢复 NAPT。

## 诊断步骤

1. 仅在台架或车辆控制输出可靠禁止的停车维护环境中连接 P4-CAN AP；本功能不会发送 CAN 控制报文。
2. 打开 Settings > Network Diagnostics，检查 AP/STA 地址、网关、DNS。若要观测手机/客户端查询，客户端必须把 DNS 指向界面显示的 AP DNS service。
3. 清空日志，手动选择 `Apple Music login` 并标记；用户自行完成登录，再依次标记 `Browse playlists`、`Play a song`，每阶段只执行对应的手动操作。完成后刷新，查看 DNS 请求的阶段、结果、上游 RCODE/耗时、重试计数及 CNAME 链。
4. 复制当前显示记录或导出 CSV。CSV包含 uptime、客户端地址、阶段、查询名/类型、结果、RCODE、上游耗时、重试数和 CNAME 链。当前 DNS 转发器不重试，因此正常日志的 retry count 为 0；超时上游返回 SERVFAIL。
5. 查询可能因客户端缓存、外部 DNS/DoH、应用连接复用而缺失；DNS 阶段关联不能证明 TCP/UDP 443 会话或 Apple 服务端请求已发生。

## HTTP API

- `GET /api/network/diag/status`：接口地址、DHCP 状态、当前阶段、环形日志覆盖情况及 443 可观测性声明；`logAvailable=false` 表示 PSRAM 日志缓冲不可用。
- `GET /api/network/diag/events?since=N`：最多 24 条事件；首次省略 `since` 时返回最新记录，之后可用 `nextSince` 轮询。
- `POST /api/network/diag/phase`，表单 `phase=idle|login|browse|play`：切换手动阶段并写入阶段标记。
- `POST /api/network/diag/clear`：只清网络诊断日志；不改变 DNS policy、缓存、无线状态或车辆控制状态。
- `GET /api/network/diag.csv`：导出当前仍保留的环形日志。

CNAME 解析支持 DNS 名称压缩并最多跟踪 8 跳；日志字段有界，若链超过字段容量会以 `...` 标明截断。响应码按 DNS RCODE 数值记录（例如 0=NOERROR、2=SERVFAIL、3=NXDOMAIN）。

## 验证状态

- `HOST_TESTS = PASS`：日志环形覆盖/清空、阶段、事务关联、压缩 CNAME 解析/截断及 Dashboard 行为。
- `FIRMWARE_BUILD = PASS`：v3.36.1 中文 REV3.X 与 REV1.X OTA 实际编译；编译期内部 RAM 占用 57%（约 139 KB 留给运行时），DNS 环形日志改由 PSRAM 承载。
- `HARDWARE_VALIDATION = NOT_RUN`：无实体板卡；未执行 OTA、台架网络或恢复流程验证。
