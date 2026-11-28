# v3.36.x 硬件验证计划

**HARDWARE_VALIDATION = NOT_RUN**

当前没有可用实体板卡。本文件是未来的台架计划，不代表已做 OTA、无线、恢复或车辆验证。不得在真实车辆运行时测试；未经单独授权不得烧录/OTA、部署或连接真实车辆。

## 安全前置条件

- 使用与固件匹配的 P4-CAN REV1.X 或 REV3.X 台架板卡、限流电源和隔离网络。车辆线束/车辆 CAN 网络必须物理断开；CAN 控制输出不得连接到任何车辆或可执行车辆动作的 ECU。
- 只做网络观测，不发送 CAN 测试/控制报文，不跑压力测试。确认供电、USB、Wi-Fi 台架环境稳定，并能立即断电。
- 使用专用测试 SSID/客户端；诊断日志包含客户端 IP 和查询域名。当前管理 HTTP 无认证，连接到 AP 的客户端可访问诊断接口；不要在不可信网络或含个人隐私域名的环境中采集。
- 保存现有配置和当前固件版本。使用本地 sidecar 校验 OTA 文件；SHA-256 只验证文件完整性，不认证固件来源。
- Apple Music 测试仅限用户手动操作并已获授权的账号/设备。固件不自动访问 Apple，也不记录账号或内容；若不需要此对比，跳过该项。

## 检查表

### A. 固件与接口地址

- [ ] 核对板卡标识和目标 OTA 文件：REV1.X 使用 `...OTA.REV1.X.bin`，REV3.X 使用 `...OTA.REV3.X.bin`；核对对应 `.sha256`。
- [ ] 若获得明确授权，仅在车辆 CAN 物理断开的台架板卡上刷写/OTA。启动后确认 Dashboard 可访问；记录启动版本及内存状态。
- [ ] AP-only（STA 关闭）时，核对诊断面板的 AP IP、AP DHCP 网关、DNS service (`AP IP:53`) 和 DHCP 状态。客户端 DNS 需按界面说明手动指向 AP DNS service；AP DHCP DNS 是 manual/unknown，不预期固件自动下发。
- [ ] STA 接入隔离台架路由器后，核对 STA IP、STA 网关和 `esp_netif` 上游 DNS；确认 AP 地址和 AP DNS service 不因 STA 接入而改变。
- [ ] 断开 STA 上游，确认 AP/Dashboard 仍可访问，状态字段随网络任务快照更新；恢复台架上游后观察恢复，不重复快速开关或压力测试。

### B. DNS 日志与策略

- [ ] 优先使用本地可控的台架 DNS 上游和保留测试域名（如 `example.test`），不要依赖或自动访问 Apple 服务。把必要测试域名临时加入 allowlist，测试完成后恢复原配置。
- [ ] 对发往 AP DNS service 的允许查询、allowlist 拒绝查询分别做少量手动查询，核对客户端地址、qname/qtype、阶段、结果和 RCODE（允许成功为 0；拒绝为 NXDOMAIN/3）。
- [ ] 在本地测试上游提供 NXDOMAIN/SERVFAIL 响应，验证上游 RCODE、耗时和结果分类；提供两跳 CNAME 验证链顺序。配置一次可控的上游无响应，验证超时记录和 SERVFAIL。当前转发器不重试，重试数预期为 0。
- [ ] 验证手动阶段标记 `idle/login/browse/play` 会写入阶段事件；清空后旧记录消失，后续记录仍可写入；最多保留 64 条，覆盖数按预期增加。
- [ ] 导出 CSV 并校验字段/转义/记录数；复制功能应复制完整当前保留 CSV。不得把日志上传到不可信位置。
- [ ] 如经授权进行 Apple Music 手动对比：清空日志，分别在登录、浏览歌单、播放歌曲前标记阶段；仅比较可见 DNS 查询。记录缺失并不代表失败，因为客户端缓存、外部 DNS/DoH 和连接复用都可能绕过可见路径。

### C. 边界与恢复

- [ ] 确认界面将 TCP/UDP 443 标记为 unsupported；不启用 promiscuous/sniffer，不把 DNS 解析误称为 443 会话观测。
- [ ] 在低频、少量查询下检查界面刷新、清空、复制/导出及 STA 断开/恢复；观察无网络诊断导致的 AP/Dashboard 卡死或非预期重启。
- [ ] 记录板卡版本、固件文件名和 SHA-256、测试客户端/隔离路由器、手动步骤、预期/实际结果、异常和是否恢复原 allowlist。不要记录 Wi-Fi 密码。

## P0 Boot Crash 回归矩阵

以下项目针对 v3.36.3 启动竞态修复，当前全部 `NOT_RUN`：

- [ ] 30 次冷启动；每次记录复位原因、串口阶段日志、AP/lwIP 与 HTTP 就绪结果。
- [ ] 30 次软件重启；确认没有 `tcpip_send_msg_wait_sem (Invalid mbox)`、断言或启动循环。
- [ ] 100 次 AP 客户端连接/断开；记录成功/失败、断开原因、堆内存与 task high-water mark。
- [ ] 2 小时持续运行；周期性检查 heap/min heap、任务状态和串口日志，无泄漏/重复初始化。
- [ ] 验证 AP、HTTP、DNS、STA 可选连接与 OTA；验证 OTA pending image 在服务健康后确认、启动失败时回滚。

每项分别在 REV1.X/REV3.X 记录，保留完整 UART 日志。必须在 CAN 物理隔离的台架上执行；不以 Host 测试或编译替代。

## 完成判定

只有台架步骤执行并记录结果后，才可把状态从 `HARDWARE_VALIDATION = NOT_RUN` 更新为具体的 `PASS`/`FAIL`；REV1.X 与 REV3.X 分别记录。Host 测试和实际编译不等于硬件通过。真实车辆验证、推送/合并及部署仍需另行明确授权。
