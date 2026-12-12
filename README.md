# P4-CAN Universal Unlock v3.38.22

[![Build OTA Firmware](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml/badge.svg)](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml)

基于 ESP32-P4/C6 开发板与 3 × SN65HVD230 CAN 收发器的通用功能解锁固件。

**注意：2026.20 更新之前的车辆版本无法正常工作。**

## 版本更新

**3.38.22（高德资源）**
- 地图隔离框精确允许 `vdata.amap.com` 的脚本，不放宽设备 DNS 白名单。

**3.38.21（高德加载分阶段诊断）**
- 区分 SDK 下载、地图创建和 Driving 插件加载；超时时显示停滞阶段及有限的失败资源主机，不记录完整 URL 或凭据。

**3.38.20（导航自动填写当前城市）**
- 城市栏留空时，根据有效车辆定位自动填写；手动输入优先，无定位可直接手填。

**3.38.19（全屏地图与 CAN 定位预览）**
- 加入全屏地图、车辆跟随、浏览器平滑标记。CAN 坐标系默认假设 WGS‑84，可切 GCJ‑02；有效位置作为默认起点。见 [定位与全屏说明](docs/COCKPIT_GPS_FULLSCREEN.md)。

**3.38.18（高德默认栅格底图与转向步骤）**
- 使用已验证的栅格底图；高德路线提供文字转向步骤，有本机中文语音时可手动试听。不提供实车跟车或自动播报。

**3.38.17（高德底图瓦片）**
- 地图隔离页精确允许四个 `webrd` 主机的图片，不授予脚本或 Fetch 权限，也不修改设备 DNS 白名单。

**3.38.16（高德插件资源）**
- 隔离页精确允许 `jsapi-service.amap.com`。网页拦截提示最多列出四个高德主机，不修改设备 DNS 白名单。

**3.38.15（高德凭据简化）**
- 主后台「导航设置」明文保存高德凭据，导航页自动读取，不再要求口令。只在可信设备 AP 上使用；旧版密文须重新录入。

**3.38.14（高德资源与加密凭据）**
- 高德隔离页精确允许 `jsapi.amap.com`；设置支持加密保存凭据，座舱用口令解锁。高德路线预览不依赖 CAN 或停车信号，不改变车机自身限制。见 [配置说明](docs/COCKPIT_AMAP_SETUP.md)。

**3.38.13（高德地图不再因停车信号丢失关闭）**
- 已配置的地图和已规划路线不依赖停车信号；编辑起终点和提交新规划仍要求确认停车。

**3.38.12（管理后台新增「导航设置」）**
- 主「设置 → 导航设置」与「CAN GPIO」同级。确认停车后将高德凭据一次性交给座舱，不改变 CAN 设置。见 [配置说明](docs/COCKPIT_AMAP_SETUP.md)。

**3.38.11（高德凭据移入座舱设置）**
- 停车时在「设置」输入并保存本次会话的高德凭据，再点「前往导航」。凭据仅存在当前页面内存，不写入固件或浏览器持久存储。

**3.38.10（高德表单稳定性）**
- 停车状态短时过期时不再重建表单，保留当前页面内的输入和焦点。无法确认停车时仍禁止编辑和地图请求。

**3.38.9（手机热点断线恢复）**
- 分开处理 STA 无线断开与 DHCP 等待，稳定链路丢失后有限快速重试，其余维持原节奏。见[诊断与验证](docs/network/STA_HOTSPOT_3389.md)。

**3.38.8（Cockpit 高德停车路线预览）**
- 在 `/cockpit/navigation` 使用个人高德 Web Key 和安全密钥，手动输入城市与起终点。SDK 隔离运行；暂不使用实车 GPS。见 [高德配置与限制](docs/COCKPIT_AMAP_SETUP.md)。

**3.38.7（Cockpit 三路 CAN 只读车速）**
- 正式仪表在三路已有 RX 路径被动读取 `0x257`，显示车速来源、无有效帧原因和各路计数。Demo 仍只用模拟数据。见 [升级与排查](docs/COCKPIT_CAN_RX.md)。

**3.38.6（Cockpit 预览）**
- `/cockpit` 提供独立只读仪表、停车电池页面和浏览器能力检测；`/cockpit/demo` 提供无网络合成导航回放。
- 实车 GPS、高德和持久行程未启用。见 [使用说明](docs/COCKPIT_ARCHITECTURE.md)和[验证报告](docs/COCKPIT_VALIDATION.md)。

**3.38.5（AP / DNS 稳定性）**
- 修复超长 DNS 报文使接收队列停摆、事务 ID 冲突以及共享上游套接字过早关闭的问题。
- AP 重建后重绑 DNS；修复配置命令的跨任务同步，并记录 AP 客户端断开原因。详见 [稳定性审计](docs/network/AP_STABILITY_3385.md)。

**3.38.4（AP 管理地址迁移）**
- 默认 SoftAP 地址/网关迁移到 `100.64.66.1/24`，DHCP 租约从 `100.64.66.2` 开始；管理页默认入口为 `http://100.64.66.1`。
- DNS 服务绑定实时 AP 地址；AP+STA 子网冲突会显示诊断并关闭 NAPT，不重启 AP/MCU。
- 保留 SSID、密码、STA 热点和 DNS 白名单 NVS 配置；不擦除 NVS。升级后客户端如仍拿到旧租约，请断开并重新连接 Wi-Fi/续租。硬件验证仍未运行。

**3.38.3（充电抓包验证与计数器完整性）**
- 按已交叉验证的 DBC 解码 `0x3F2` mux 4–11 四个模块的放电/充电及 AC/DC 充电累计计数；状态 API 与电池 CSV 增加模块计数输出。
- 对 `0x292` BOL-like 字段增加范围/稳定性校验；本次抓包中该字段从 0.1 跳到 25.7 kWh，因此显示 N/A，不将其当作 SOH。
- 专用充电抓包支持本次样本中负电流为充电方向，且模块 AC 计数之和与系统 AC 计数吻合；不外推为所有车型/版本。
- 电池 CSV 导出改为 4 KiB 缓冲分块发送，并延迟生成空列，避免整环导出时产生大量小 HTTP 写入。DCR、容量会话、SOH、持久历史、六标签 UI及硬件验证尚未完成，详见 `docs/BATTERY_HEALTH_CENTER_VALIDATION.md`。

**3.37.0（手机热点 STA 定时重试）**
- Wireless 面板已有热点 SSID/密码输入与 NVS 保存；新增未连接时每 30 秒自动尝试加入已保存热点。
- 采用定向连接尝试，不启动额外全频段扫描；保留 AP 优先、STA/BLE 射频互斥及 NAPT 仅在 STA 已连接后开启。

**3.36.3（P0 网络启动竞态修复）**
- WebServer 监听等待网络管理器发出 AP/lwIP 就绪事件，避免初始化期间创建 TCP socket。
- 网络任务或 Web task 分配失败时降级，不因网络服务启动失败主动重启。
- OTA 待验证状态延迟到 AP 与 HTTP 就绪后确认；启动健康检查超时可回滚到前一 OTA 槽。
- 仅完成 Host/编译验证；硬件重启与连接压力测试尚未执行。

**3.36.2（FULLFLASH 恢复镜像）**
- 按请求生成 REV1.X 与 REV3.X FULLFLASH 整片镜像；刷写前必须核对硬件版本。
- FULLFLASH 会覆盖整片闪存，可能清除 NVS 中的 Wi-Fi、车辆配置等数据；优先使用 OTA，除非确需恢复整片闪存。

**3.36.1（网络启动内存修复）**
- 将 DNS 诊断环形日志移入 PSRAM，避免占用内部 RAM 影响网络/任务启动。
- PSRAM 不可用时仅关闭诊断日志，不阻止 AP/STA 网络启动。

**3.36.0（网络诊断）**
- 新增 AP/STA 网络诊断：显示接口 IP、STA 上游 DNS 和 DHCP 网关。
- 新增有界 RAM DNS 请求日志，记录允许/拦截结果、上游 RCODE、耗时、超时、重试数和 CNAME 链；支持阶段标记、清空、复制和 CSV 导出。
- Apple Music 登录、浏览歌单、播放歌曲由用户手动标记；固件不会自动访问 Apple 服务。
- TCP/UDP 443 流量当前不可观测；DNS 日志不覆盖外部 DNS、DoH 或客户端缓存查询。

**3.35.4（网络稳定性重构）**
- 将 AP/STA/NAPT 网络操作移入独立 NetworkManagerTask；WebServer 读取线程安全状态快照，避免 Hosted RPC 阻塞 HTTP 管理服务。
- OTA 上传增加 SHA-256 完整性检查并发布校验文件（非数字签名）。
- 改进 Dashboard 慢响应、断线状态与自适应轮询。

**3.35.3**
- 新增灯光选项（实验性）。
- 修复 AP 断开后重新连接时 R79 注入错误的问题。

**3.35.2**
- 新增 GPIO 设置。
- 新增电池预热（Beta）。
- 新增实验性 SmartShift 功能。
- 新增 FSD 可视化设置（启用后会阻止 AP，并可能导致自动泊车错误）。
- 新增 S3XY 动作：FSD 可视化。
- 新增服务模式入口。
- 设置页面重新分组，更易查看。
- 新增 S3XY 动作：AP 变道。
- 新增 zh-CN 中文版本。
- 其他改进请查看更新日志。

## 主要功能

- 取消提醒（Nag-killer）
- 高级 EAP（在 NOA 中自动开启转向灯）
- 欧盟解锁（绕过 R79 欧盟限制）
- 召唤解锁（±85 m）— ESP32-P4 稳定性修复
- 在地区不可用时激活 TLSSC
- 持续 AP（实验性）
- ISA 提示音抑制
- 国家 / 地图区域伪装
- 视觉车速控制设置
- 踏板映射设置
- S3XY 按钮蓝牙支持（仍需部分修复）
- 恢复“确认自由变道”设置（欧盟不可用，可使用自动转向灯）
- 可选关闭驾驶员监控

部分功能需要有效的 EAP/FSD 订阅。

支持 Model 3/Y/YL 的五种车辆配置及多种运行模式。

## 接线

| 物理总线 | 控制器 | TX | RX |
| --- | --- | --- | --- |
| CAN 1 车身 BODY | TWAI 0 | GPIO20 | GPIO21 |
| CAN 2 底盘 CHASSIS | TWAI 1 | GPIO22 | GPIO23 |
| CAN 3 PARTY | TWAI 2 | GPIO26 | GPIO27 |

<p align="left">
  <img width="300" alt="ESP32-P4 接线示意图" src="https://github.com/user-attachments/assets/7cbf03c8-ebb4-41c9-b624-cad1b8879684">
</p>

### 推荐硬件配置

为获得最佳性能和稳定性，建议：

- ESP32-P4 + 3 × SN65HVD230
- 移除 120 Ω 终端电阻
- 启用高速模式

<p align="left">
  <img width="165" alt="SN65HVD230 高速模式配置" src="https://github.com/user-attachments/assets/de1fab24-3905-4dbf-b603-205c5784e361">
  <img width="200" alt="ESP32-P4 开发板" src="https://github.com/user-attachments/assets/b2f7f3c3-9c50-4bff-a29d-fbed4a528866">
</p>

硬件购买链接：

- [Amazon 链接 1](https://link.amazon/B05fkkBto)
- [Amazon 链接 2](https://link.amazon/B0eL8me5V)

## 编译

本地增量编译：

```bash
python3 tools/build_p4.py ota
```

OTA 命令默认只生成中文版 REV3.X OTA；添加 `--variant prev3` 显式生成 REV1.X。`Compile-P4-Variants.ps1` 默认也只编译并发布 REV3.X 中文 OTA；`-IncludeRev1`、`-IncludeEnglish` 和 `-IncludeFullflash` 才会显式增加对应目标。FULLFLASH 是整片镜像，刷写可能擦除 NVS/配置；必须核对板卡版本并先备份。脚本会将草图放置在 `p4live/src/`，将可复用的 Arduino 编译缓存保存在 `p4live/build/`，并将生成的 OTA 输出到 `p4live/out/`。`p4live/src/` 与 `p4live/build/` 已被 Git 忽略；本地提交保护可防止误提交可见的 `p4live/out/` 产物。仅在必须完整重编译时使用 `--clean`。

版本规则：每次固件构建任务开始前递增补丁号；同一任务中的 REV1.X/REV3.X 和中英文目标共用版本。全部目标成功后提交源代码与版本变更；失败时不提交、不重复递增。详见 [`docs/BUILD_POLICY.md`](docs/BUILD_POLICY.md)。

GitHub Actions 会在推送到 `main` 或向 `main` 提交 Pull Request 时，默认只生成中文版 `REV3.X` OTA。REV1.X 可通过本地 `--variant prev3` 或 PowerShell `-IncludeRev1` 显式构建。可在工作流运行页面的 **Artifacts** 中下载默认固件及 SHA-256 校验文件。

请使用 Arduino-ESP32 3.3.12，并设置如下参数：

- 开发板：`ESP32P4 Dev Module`
- 芯片版本：**请先确认芯片版本**
- Flash 大小：32 MB
- 分区方案：`app3M_fat9M_16MB`
- PSRAM：启用
- USB 模式：Hardware CDC/JTAG
- CDC on boot：启用

postv3（V3.X）：
```text
esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio
```

prev3（V1.X）：
```text
esp32:esp32:esp32p4:ChipVariant=prev3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio
```

### 芯片版本

请确认 ESP32-P4 芯片版本，并选择正确的编译目标：**V1.X 或 V3.X**。

<p align="left">
  <img width="150" alt="ESP32-P4 芯片版本参考" src="https://github.com/user-attachments/assets/31ea6408-9702-4741-8c8c-eb6e9a7402b7">
  <img width="150" alt="ESP32-P4 版本截图" src="https://github.com/user-attachments/assets/fd9561af-b6ea-43ff-9279-cd1bedd10084">
</p>

## 固件更新与 CAN 研究抓包

- **OTA 升级：** 在仪表板中打开“设置 > 固件更新”，上传 `*.OTA.*.bin` 文件。成功刷写后设备会自动重启。OTA 仅重写应用分区，NVS 设置会保留；引导程序、分区表和 C6 协处理器固件不会被修改。请仅在车辆停放时上传。
- **连续 CAN 抓包（仅接收）：** 在“设置 > CAN 研究抓包”中，将抓包模式选择为 “CONTINUOUS”，选择时长（10–120 秒，默认 60 秒），然后点击 Start continuous。运行结束后下载 CSV。如需使用 A–D 标记，请将模式切换回 RAW TRANSITION。

## 许可证

GNU GPL v3 或更高版本。
