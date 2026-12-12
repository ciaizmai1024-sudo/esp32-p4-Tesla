# v3.38.5 AP / STA / DNS 稳定性审计

## 已确认的问题

- Arduino-ESP32 3.3.12 `NetworkUDP::parsePacket()` 在 `rx_buffer` 未清空时返回 0。AP DNS 循环收到大于 512 字节的查询后原来直接跳过，后续查询可能一直无法处理。现在清除该数据报并累加 `oversizedQueries`。这是 DNS 停摆路径，不是 Wi-Fi 去关联证据。仍不支持超过当前 512 字节处理上限的 DNS 报文。
- DNS 转发表在随机事务 ID 冲突时会分配新 ID，原发送路径却仍写入原始 ID，导致回包无法正确匹配。现在发送转发表分配的 ID。共享上游 socket 不再因单条查询超时或发送失败、且仍有其他请求等待时被关闭。
- DNS 绑定/缓存/事务原先未与 AP 重建和 STA 断开世代对齐。现在 AP 启动成功后重绑；STA 断开、解析器或策略变化时废弃旧上游上下文。废弃的未完成查询在诊断中记为 `context-changed`，不会转送旧回包，需由客户端重新查询。DNS 循环每八次迭代让出一个 RTOS tick。
- HTTP 任务和网络任务共享配置命令队列，旧代码无跨核同步，且命令可能先于响应宽限期被消费。现在队列和宽限期一起更新；锁内只操作有界队列，不执行 Wi-Fi RPC、NVS 或等待。AP-only 恢复不再开启 STA 模式。NAPT 状态以 AP 可用和子网不重叠为前提。

## 本次数据不能证明的事

现有 CSV 的 64 条均为本地白名单拒绝，不能证明是 Apple Music 依赖、HTTPS/QUIC 断流或无线去关联。C6 单射频下 STA 换信道或失联仍可能影响 AP；电源、复位、射频干扰和热点稳定性需现场证据。保留原有 STA 重试节奏、DNS 规则、NVS、OTA 回滚及 AP 默认地址 `100.64.66.1`；没有启用抓包、自动放行或调整车辆/CAN 逻辑。

## 验证与构建

- 通过 12 项 C++ Host 套件（含 UBSan）和 7 项 Python/Node 回归脚本；覆盖事务 ID 冲突、配置命令延时、NAPT 生命周期、DNS 缓存/白名单、AP 启动/OTA 门控及 Dashboard 轮询。UDP 接收缓冲行为来自所用 Arduino 核心的源码审计，不是硬件实测。
- 中文 REV3.X OTA：`p4live/out/P4-CAN-Universal-v3.38.5.zh-CN.OTA.REV3.X.bin`。SHA-256：`540f2b1d56d0ff744e6aaf26cb967292a149ac05e186a65f4a194e301866dbcf`。本次只编译默认目标。

## 隔离台架复测（NOT_TESTED）

- 若再次出现问题，按失败时的设备 uptime 对齐 `/api/network/events`、`/api/network/status`、`/api/dns/diag` 和 DNS CSV。`CLIENT_LEAVE.arg0` 为驱动报告的断开原因（可能为 0/未知）。`STA_DOWN`、`NAPT_OFF` 而无 `AP_DOWN` 侧重上行故障；`AP_DOWN` 或客户端离开侧重 AP/无线侧。如果 uptime 归零，优先看串口复位原因和电源，而非将其归因为 DNS。
- AP/DHCP 续租、STA 断开重连、DNS 长报文后的小报文恢复和音频播放均未在硬件验证。仅在车辆 CAN 物理隔离的台架验证网络；不要用行驶或换挡复现。
