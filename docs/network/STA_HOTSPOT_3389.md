# v3.38.9 手机热点掉线与恢复

## 查到的固件问题

Arduino ESP32 core 3.3.12 在 STA 关联成功但尚无 IPv4 或丢失 IPv4 后会报告 `WL_IDLE_STATUS`。旧版只看 `WL_CONNECTED`，混淆无线断开与等待 DHCP；用从 `WiFi.begin()` 起算的同一超时覆盖关联与 DHCP。若关联晚完成，DHCP 来不及取地址就可能被取消。如果已关联但暂时无 IP，后续 `WiFi.begin(ssid, pass)` 自身也会先断开已关联的 STA，放大短暂的网络中断。真正掉线后旧版统一等 30 秒，热点已迅速恢复也要等。

## 本版处理

- 分开读取 STA 关联与 IPv4 就绪；NAPT 和 DNS 转发只在 STA 有 IPv4 后使用。AP、AP DHCP 独立；不主动重启 AP/Hosted/MCU，也不另起全频扫描。
- 关联未完成可等待 20 秒；**关联仍在但没有 IPv4** 时单独进入 `WAIT_IP`，给 DHCP 最多 20 秒。若期间取到 IP，则沿用该关联。长时间无租约才异步请求 STA-only 断开，随后限速重试。DNS 在丢 IP 时标记并清理旧上游状态。
- 已连续获 IP 至少 60 秒后真正断开：Manager 默认约 2 秒后试一次原热点。短时间反复掉线或尝试失败回到原 **30 秒定向重试节奏**。AP 客户端仍可能受 C6 单射频换信道影响，不保证无线零中断。
- `/api/network/events`：`STA_DOWN.arg0` 为驱动原因码；`STA_IP_LOST` 表示丢 IP 事件，须与同时间 `STA_DOWN` 联合解释；`STA_WAIT_IP` 表示仍关联；`STA_IP_TIMEOUT.arg0=1` 表示已提交 STA 断开请求，不等于驱动已执行；`STA_RETRY_SCHEDULED.arg0` 是毫秒延时。AP/STA 子网重叠仍只禁用 NAPT、保留 AP/STA。

## 台架排查

当前没有用户掉线时的原因码，不能断定手机自动关热点、2.4 GHz 可见性、信号/干扰、鉴权、省电、手机蜂窝断网或设备复位中的哪一项。停车维护或与车辆 CAN 物理隔离的台架上，保留 ESP32 AP，收集掉线前后 `/api/network/events` 与 `/api/network/status`；注明手机型号、热点是否仍开启。`STA_DOWN.arg0=200` 表示驱动报告 Beacon 超时，`201` 表示未找到热点，`202` 表示认证失败；这些是驱动观测，不是物理原因定论。没有 STA 断开但导航或音乐中断时，还需分查 DNS、NAPT 与手机蜂窝。若设备 uptime 归零，优先收集串口复位日志。

可先确认手机热点可提供 **2.4 GHz**，暂时关闭手机的自动关闭热点选项（若存在），近距离做一次短关/开热点对照；不要在行驶中排查。未更改 NVS、Wi-Fi 省电参数、CAN、BLE 的安全互斥或 OTA。真机 `NOT_TESTED`。
