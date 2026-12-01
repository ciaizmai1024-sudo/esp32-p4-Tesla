# P4-CAN Universal Unlock v3.38.3

[![Build OTA Firmware](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml/badge.svg)](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml)

基于 ESP32-P4/C6 开发板与 3 × SN65HVD230 CAN 收发器的通用功能解锁固件。

**注意：2026.20 更新之前的车辆版本无法正常工作。**

## 版本更新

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
