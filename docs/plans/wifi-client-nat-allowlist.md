# 计划：Wi-Fi 客户端、NAT 上网与域名白名单

状态：计划（部分实施）

- 阶段 1 已完成：纯函数层 `wifi_client_pure.h` 与宿主机测试 `tests/test_wifi_client_pure.cpp`（SSID/密码校验、退避、STA 状态机、域名规范化、白名单整表校验与匹配）。覆盖 §7.1 全部项目，并通过 g++/clang++ `-Werror` 与 ASan/UBSan。
- 阶段 2 部分完成：启动时加入热点并在失败时回退 AP（`wifi_boot_sta.h`，固件提交 `4efb965`）。本轮修复：断线或连接失败后每 30 s 定向重试加入保存的 SSID（状态机来自 `wifi_client_pure.h`），断开 30 s 后开启 AP 回退，AP 启动后保持开启，`/api/wifi/status` 增加 STA 字段。宿主机测试 `tests/test_wifi_boot_sta_host.cpp` 覆盖上述场景。
- 未完成：NAPT、DNS 白名单服务、Wi-Fi 客户端网页接口。C6 协处理器的启动告警需要在串口或 P4 日志中确认。
- 待实机验证：AP+STA 模式切换、断线回退、热点与 AP 同信道时的客户端掉线。
适用固件：P4-CAN Universal v3.35.3 之后
目标板：Waveshare ESP32-P4-WIFI6-M（ESP32-P4 rev v3.2，ESP32-C6 通过 ESP-Hosted over SDIO 提供 Wi-Fi/BLE）

> 本文档不包含任何热点账号或密码。热点 SSID 与密码在设备网页中运行时输入，并保存在 NVS 中，不写入代码或仓库。

## 1. 目标

1. 在网页中扫描周围 SSID，选择并连接手机热点（STA 模式）。
2. 连接成功后，设备原有的 AP（`192.168.4.1`）客户端通过 STA 上网（NAT/NAPT 转发）。
3. 白名单（选项 3：域名白名单）：只允许 AP 客户端访问白名单内的域名，用于拦截车机连接特斯拉 OTA 服务器。

## 2. 非目标

- 不做按客户端 MAC 的上网授权（选项 1 不在本次范围内）。
- 不做按客户端单独的流量控制（选项 2 不在本次范围内）。
- 不修改 CAN 收发、研究抓包、预热等现有功能。
- 不在本次计划内修改 BLE 行为，但必须验证 AP+STA+BLE 共存不会导致崩溃或断连。

## 3. 前置条件（实施前必须满足）

| 项目 | 说明 | 状态 |
| --- | --- | --- |
| USB 串口连接 | 用于读取启动日志、必要时整片烧录 | 未满足（实施 agent 所在笔记本需连接） |
| C6 协处理器响应 | 启动日志中 `rpc_core: Response not received for Req_GetCoprocessorFwVersion` 必须消失，否则无法做 STA 与扫描 | 未解决，见 §9 |
| 车机网络路径确认 | 车机是否只通过本热点上网（关闭车机蜂窝数据或移除 SIM）。否则拦截 OTA 无效 | 待用户确认 |
| 白名单域名列表 | 车机需要的域名，或从抓包确认的 OTA 域名 | 待用户提供 |

## 4. 设计概要

### 4.1 Wi-Fi 模式

- 当前：`p4NetworkBeginWifi()` 调用 `WiFi.mode(WIFI_AP)`（`p4_network.h`）。
- 改为：`WIFI_AP_STA`。AP 始终保留（`192.168.4.1`，作为网页入口和备用通道），STA 用于连接外部热点。
- 启动时若 NVS 中有保存的 STA 凭据，则后台自动连接；连接失败或断线后每 30 s 对保存的 SSID 发起一次定向加入尝试；不额外执行全频段主动扫描。
- STA 不可用时，AP 仍必须正常工作（不能因为 STA 失败而影响网页访问）。

### 4.2 NAT 转发

- 连接成功后调用 `WiFi.AP.enableNAPT(true)`（Arduino-ESP32 3.3.12 提供，内部调用 `esp_netif_napt_enable`）。
- STA 断开时关闭 NAPT 或保持开启（待实测决定，见 §8）。
- 启用 NAPT 前必须确认 AP 已启动（API 要求）。

### 4.3 域名白名单（选项 3）

分两层实现，先做第一层：

1. **DNS 层（第一阶段）**：在设备上运行一个 DNS 服务（UDP 53，监听 AP 网关 `192.168.4.1`）。
   - 白名单内的域名：转发到上游 DNS（取 STA 的 DNS），返回真实结果，并把解析得到的 IP 记入“允许 IP 集合”。
   - 白名单外的域名：返回 NXDOMAIN。
   - 需要确认 AP 下发给客户端的 DNS 服务器地址就是 `192.168.4.1`（softAP 默认行为，需实测）。
2. **IP 层（第二阶段，可选，难度较高）**：NAPT 转发前，丢弃目标 IP 不在“允许 IP 集合”内的包；同时丢弃发往 53 端口的非本机 DNS 包，防止车机绕过。
   - 实现位置待调研：可能需要 lwIP 的 netif 输入/输出钩子，或 ESP-IDF 的 NAPT 扩展。
   - 若 IP 层无法可靠实现，明确告知用户：DNS 白名单可被直接用 IP 或私有 DNS 绕过。

## 5. 固件改动清单（预计）

| 文件 | 改动 |
| --- | --- |
| `p4_network.h` | `WIFI_AP` → `WIFI_AP_STA`；STA 状态机；保留 AP 启动逻辑与错误阶段 |
| `web_api.h` | 新增接口（见 §6）；NVS 读写；白名单管理 |
| 新增 `wifi_client_pure.h` | SSID 校验（1–32 字节、无控制字符）、退避计算、状态枚举、白名单域名匹配（纯函数，便于宿主机测试） |
| 新增 `dns_allowlist.h` | DNS 服务（仅解析白名单域名） |
| `P4-CAN-Universal-v3.36.1.ino` | 启动时调用 STA 自动连接、DNS 服务启动 |
| `dashboard_source.html` 与 `zh-CN/...` | 设置中新增“Wi-Fi 客户端”与“上网白名单”面板 |
| `index_html.h` | 运行 `tools/build_dashboard.py` 重新生成 |
| `tests/` | 新增宿主机测试：SSID 校验、域名匹配、退避时间、状态机 |
| `CHANGELOG.md` / `README.md` | 功能说明、使用方法、已知限制 |

NVS 命名空间：`wificlient`
- `ssid`（字符串，≤32 字节）
- `pass`（字符串，≤63 字节，明文，与现有 AP 密码一致，需在文档中说明）
- `auto`（bool，是否自动连接）
- `allow`（白名单域名列表，建议以换行分隔的字符串存储，设上限如 64 条、每条 ≤253 字节）

## 6. 接口（草案）

| 方法 | 路径 | 说明 |
| --- | --- | --- |
| GET | `/api/wifi/scan` | 启动扫描或返回最近一次结果（SSID、RSSI、加密方式） |
| POST | `/api/wifi/sta/connect` | 参数：`ssid`、`password`；返回连接状态 |
| POST | `/api/wifi/sta/forget` | 清除 STA 凭据 |
| GET | `/api/wifi/sta/status` | 状态（未连接/连接中/已连接/失败）、SSID、IP、网关、RSSI、NAPT 是否开启 |
| GET | `/api/wifi/allowlist` | 读取白名单 |
| POST | `/api/wifi/allowlist` | 替换白名单（整表提交） |
| POST | `/api/wifi/allowlist/enable` | 开关白名单（默认关闭，避免误伤） |

所有 POST 接口仅接受 AP 网段（`192.168.4.0/24`）和已连接的 STA 网段请求，并保留现有的 Origin/Host 校验。

## 7. 验证计划

### 7.1 宿主机（不需要硬件）

- SSID 校验边界：0 字节、1 字节、32 字节、33 字节、含控制字符。
- 域名匹配：精确匹配、子域名匹配（`a.example.com` 匹配 `example.com`，但 `badexample.com` 不匹配）、大小写、末尾点号。
- 退避：序列与上限。
- 状态机：连接成功、连接失败、断线重连、凭据删除。

### 7.2 编译

- arduino-cli，core `esp32:esp32` 必须为 `3.3.12`。
- FQBN：`esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio`
- 中文版使用 `tools/prepare_chinese_build.py` 生成隔离副本后再编译。
- 编译结果无 error；记录 flash/RAM 占用。

### 7.3 实机（需要 USB 与热点）

按顺序逐项验证，每项通过后再进行下一项：

1. 启动日志中 C6 不再报 `Response not received`。
2. 网页扫描能列出附近 SSID（包括手机热点）。
3. 连接热点成功，`/api/wifi/sta/status` 显示 IP。
4. 手机连接板子的 AP，访问 `http://192.168.4.1` 正常；在 AP 客户端上 `ping`/访问公网 IP 通过 NAPT。
5. 断开 STA 热点后，AP 仍可访问网页；重新连接后自动恢复 NAPT。
6. 白名单开启后：白名单域名解析成功；非白名单域名返回 NXDOMAIN。
7. 与 BLE 同时开启：运行 30 分钟，无崩溃、无断连，`BEAT` 日志无异常。
8. 与 CAN 功能共存：CAN RX 计数正常增长，研究抓包可以正常启动和下载。

每一步的命令、现象和结果都要记录到 `docs/plans/` 下的验证日志中。

## 8. 待决策项

1. NAPT 在 STA 断开后是否保持开启（建议关闭，避免无上游时的异常路由）。
2. DNS 服务是否需要支持 DoH/DoT（建议首版不支持，车机若使用硬编码 DoH 则 DNS 白名单无效，需要 IP 层拦截）。
3. 白名单默认关闭还是默认开启（建议默认关闭，用户主动开启后生效）。
4. 白名单域名列表：由用户提供（见 §10）。

## 9. 已知风险

- **C6 协处理器未响应**：当前启动日志中存在 `Req_GetCoprocessorFwVersion` 超时。若不解决，STA 与扫描无法工作。实施前必须先排查（可能需要 C6 的 USB-TTL 烧录口，见 Waveshare FAQ：IO9 接 GND、上电前按住 BOOT）。
- **蜂窝网络绕过**：车机若有自己的蜂窝网络，拦截无效。
- **DNS 绕过**：直接用 IP、硬编码 DNS 或 DoH 可以绕过 DNS 白名单。
- **单射频共享信道**：AP 与 STA 必须同信道，热点信道变化会导致 AP 客户端掉线。
- **明文密码**：热点密码以明文保存在 NVS，与现有 AP 密码方式相同，需要在文档中说明。
- **功能副作用**：白名单会影响车机所有依赖网络的功能，不止 OTA。
- **行车安全**：所有测试在车辆静止或未上车的状态下进行。网络相关改动不影响 CAN 收发，但仍需停车验证。

## 10. 需要用户提供

1. 白名单域名列表（方案 A 白名单：车机需要的域名；或方案 B 黑名单：抓包确认的 OTA 域名）。
2. 车机网络路径：是否关闭蜂窝数据、是否只使用本热点上网。
3. 手机热点的 SSID 和密码，仅在实机测试时运行时输入，不要写入任何文件。

## 11. 交接说明（给实施 agent）

- 当前工作区中有未提交的修复：`can_research_capture.h`、`web_api.h`、`dashboard_source.html`、`zh-CN/dashboard_source.zh-CN.html`、`index_html.h`（CSV 的 `CONTINUOUS` phase，以及 RAW 模式的“已见 ID”计数）。这些改动已编译通过（0 error），但尚未提交。实施前先确认是否提交。
- 不要提交 `CAN_Research_Capture.csv`、`CAN_Research_Capture.csv.zip`、`.DS_Store`。
- 不生成 OTA 包，除非用户明确要求。
- 编译、烧录、测试的步骤参见 §7。
- 每个阶段结束后更新本文档的“状态”一节，并提交。

## 12. 实机测试记录

日期：2026-11-27 至 2026-11-28（热修复版 `3cc025a` 及之后）

| 项目 | 结果 | 说明 |
| --- | --- | --- |
| AP 热点 | 有问题 | 两次掉线，原因怀疑与蓝牙（S3XY BLE）共用 C6 射频有关。关闭蓝牙后明显稳定。 |
| 车机获取 IP | 有问题 → 已修 | 每次 AP 启动都停止并重配 DHCP 导致。热修复中已去掉该改动，车机恢复连接。 |
| DNS 白名单 | 通过 | 手动把 DNS 设为 `192.168.4.1` 后，`tesla.cn` 可以解析，车机可以访问。 |
| 连通性测试域名 | 通过 | 点 **Add connectivity test domains** 后，车机能正常联网。 |
| 网页按钮 | 有问题（待确认） | 点击无反应，但接口 `POST /api/dns/allowlist/connectivity` 返回 200，规则已生效。怀疑是网页缓存或前端问题。 |
| 拦截记录 | 正常 | 被拦截的域名包括车机云服务（`api-prd`、`hermes-prd`、`hermes-stream-prd`、`telemetry-prd` 的 `vn.cloud.tesla.cn` 子域名）和手机应用（`openapi.music.163.com`、`api.music.apple.com`、`gw.tai.qq.com`、`www.baidu.cn`）。列表中未出现 OTA 相关域名。 |

### 后续事项

1. **蓝牙与 Wi-Fi 共存**：默认关闭 S3XY BLE，或者在网页上加一个可以关闭的开关，并在文档中说明。需要验证开启 BLE 时的稳定性。
2. **车机云服务是否放行**：需要逐个测试 `api-prd`、`hermes-prd`、`hermes-stream-prd`、`telemetry-prd` 对远程控制、状态同步、语音等功能的影响，再决定哪些加入白名单。
3. **OTA 拦截验证**：确认车机 OTA 的实际域名，并验证拦截后 OTA 失败。IP 直连和 DoH 的绕过问题仍未解决。
4. **网页按钮无反应**：排查前端问题（先清缓存，再查控制台错误）。
5. **DHCP 下发 DNS**：目前需要手动设置 DNS。以后要自动下发，需要在不影响 AP 稳定性的前提下另行设计和测试。
