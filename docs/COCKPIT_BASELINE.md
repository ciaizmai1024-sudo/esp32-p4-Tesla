# Cockpit 开发基线

- 分支 `main`，HEAD `8ee261b`（v3.38.3）；工作树已有本地 v3.38.5，含 v3.38.4 AP 迁移。地址、掩码和租约配置已在 `ap_network_config_pure.h` 集中定义（`100.64.66.1/24`），本任务不修改网络配置。
- `.ino` 集成 `can_core`、`can_runtime`、`vehicle_logic`、`web_api`。三路 CAN 已有 RX 与 profile 路由；本任务不接入 TX，不变更现有状态机或 safety gates。
- `httpSnapshot()` 的 `home-fast` / `slow=1` 包含管理和辅助功能状态，字段不适合作为最小座舱协议。沿用其状态快照思路，不复用整个 JSON。`httpBatteryMonitorStatus()` 返回含采集、健康参考和全部砖组等的大快照，不用于 5 Hz。只读复用 `batteryMonitorState`、对应互斥锁和现有挡位数据读取函数。
- `/api/network/status`、`/api/wifi/status` 留给后台；座舱不请求管理接口。原 `/`、DNS、NAPT、OTA 启动门控、现有 gzip 页面与分区均保留。
- v3.38.5 中文 REV3.X 编译基线：程序 1,626,286 / 3,145,728 字节，静态变量 190,032 / 327,680 字节；动态 Heap、PSRAM、HTTP 延迟、CAN RX/无线基线均无台架测量。基准数据来自上次构建日志，不是运行时指标。
- 变更范围：座舱静态资源、只读 HTTP handler、Host/浏览器测试及文档。实车坐标系、GPS 失效规则、高德 Key 与网络权限独立验收，不推测。

## 参考项目审计

经 GitHub REST 仓库元数据核对（下列为仓库 `pushed_at` 日期；不代表仍有维护承诺）。未直接复制外部项目代码。参考层面：实时状态与展示分离、位置动画与采样解耦、仅把模拟器用于兼容性预筛。

| 仓库 | 公开描述 | 许可证（API） | 最后 push |
|---|---|---|---|
| onyx-m2/onyx-m2-dashboard | Model 3 实时 CAN 仪表 | 未识别 | 2024-04-03 |
| onyx-m2/onyx-m2-server | CAN → Tesla 浏览器的中继 | 未识别 | 2023-03-04 |
| joshwardell/model3dbc | Model 3 CAN DBC，信号以本地固定版核对 | MIT | 2023-10-24 |
| hakob17/teslanav | iPhone 热点提供车机导航 | 未识别 | 2026-10-01 |
| R44VC0RP/teslanav.com | Tesla 车机交通提醒 | NOASSERTION | 2026-08-21 |
| harrishudson/osm-gps-html | 单文件浏览器 GPS 导航 | BSD-2-Clause | 2026-03-18 |
| mildchef/tesla-emulator | 非官方车机浏览器/触屏模拟器 | MIT | 2026-10-12 |

除固定 DBC 外，未运行外部项目，未将描述当作实际兼容性证据。高德官方入口及正式集成阻塞见 [AMap 配置](COCKPIT_AMAP_SETUP.md)。
