# v3.37.0 STA 热点自动重试（历史行为）

v3.38.9 起的 DHCP 分离和有限快速重试见 [手机热点掉线与恢复](STA_HOTSPOT_3389.md)。

- Wireless 页面原有 SSID/密码输入、启用开关和 NVS 保存机制不变。启用后设备启动时尝试连接保存的热点。
- 连接失败（20 s 超时）或已连接后断线时，以固定 30 s 周期再次调用 `WiFi.begin(savedSsid, savedPassword)`。尝试时间以本次关联开始为锚点；服务循环迟到时等待一个完整周期，避免连续重试。
- 这是对已保存 SSID 的定向关联尝试，由 Wi-Fi 驱动执行加入网络所需的发现；固件不另起 `WiFi.scanNetworks()` 全频段扫描，以减少对 C6 单射频 AP 的干扰。
- AP 始终优先保留；STA 启用时 BLE 继续受单射频互斥门控，只有 STA 实际连接后才启用 NAPT。STA 失败不会关闭 AP 或改变 CAN 控制行为。
- `/api/wifi/status` 增加 `staRetryIntervalMs=30000`。

验证边界：Host STA 状态机与网络启动测试可证明重试调度策略；未在真实 AP/手机热点上运行硬件验证。`HARDWARE_VALIDATION = NOT_RUN`。
